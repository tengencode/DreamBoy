/* Save states and rewind: the whole machine, one tagged chunk per component (the scheme of core_sms/src/state.c).
 *
 * Layout (little-endian hosts): header "SNES", format version, ROM CRC-32, the TV system, chunk count; then per chunk
 * a 4-letter tag, a version and a length, followed by the bytes. A state loads only into this core running the same ROM
 * on the same TV system, and only when every chunk's tag, version and length match this build: everything is checked
 * first, so a refused state leaves the machine untouched. Bump a chunk's version by hand when the meaning of its struct
 * changes without its size changing. Chunks for the cartridge are present only when it has them (SRAM, DSP1, GSU, SA1),
 * so adding a chip never changes a plain game's states.
 *
 * A state may come from a file someone else made, so the values that pick a place in memory, index a table or keep a
 * loop going are checked (values_ok), and the memory map is built again (snes_bus_map). The ROM, the held keys, cheats
 * and the rewind history are never in a state; the sound not yet read is (a rewind snapshot is taken as a frame ends,
 * before its sound is read, as in the other cores). */
#include <stddef.h>
#include <string.h>

#include "rewind_ring.h"
#include "snes_internal.h"

#define STATE_FORMAT 1u
#define HEADER_SIZE 20u
#define CHUNK_HEAD 12u

/* The machine's own fields, in a fixed layout without padding. */
typedef struct {
    uint64_t clock, cyc;
    uint32_t wmadd;
    uint8_t mdr, memsel, save_dirty, reserved;
} misc_t;

typedef struct {
    char tag[4];
    uint32_t version;
    size_t offset; /* in struct snes */
    size_t size;
} chunk_t;

enum { C_CPU, C_TIME, C_DMA, C_PPU, C_VRAM, C_CGRM, C_OAM, C_WRAM, C_SMP, C_ARAM, C_DSP, C_PICT, C_SND, C_MISC,
       C_SRAM, C_DSP1, C_GSU, C_SA1, CHUNK_MAX };

#define PPU_REGS offsetof(snes_ppu_t, inidisp) /* the registers after VRAM, CGRAM and OAM */
#define SMP_REGS offsetof(snes_apu_t, r)       /* the SMP's fields after its RAM */

static const chunk_t chunks[CHUNK_MAX] = {
    [C_CPU] = {{'C', 'P', 'U', ' '}, 1, offsetof(struct snes, cpu), sizeof(w65816_regs_t)},
    [C_TIME] = {{'T', 'I', 'M', 'E'}, 2, offsetof(struct snes, io), sizeof(snes_io_t)},
    [C_DMA] = {{'D', 'M', 'A', ' '}, 1, offsetof(struct snes, dma), sizeof(snes_dma_t)},
    [C_PPU] = {{'P', 'P', 'U', ' '}, 1, offsetof(struct snes, ppu) + PPU_REGS, sizeof(snes_ppu_t) - PPU_REGS},
    [C_VRAM] = {{'V', 'R', 'A', 'M'}, 1, offsetof(struct snes, ppu.vram), sizeof(((snes_ppu_t *)0)->vram)},
    [C_CGRM] = {{'C', 'G', 'R', 'M'}, 1, offsetof(struct snes, ppu.cgram), sizeof(((snes_ppu_t *)0)->cgram)},
    [C_OAM] = {{'O', 'A', 'M', ' '}, 1, offsetof(struct snes, ppu.oam), sizeof(((snes_ppu_t *)0)->oam)},
    [C_WRAM] = {{'W', 'R', 'A', 'M'}, 1, offsetof(struct snes, wram), sizeof(((struct snes *)0)->wram)},
    [C_SMP] = {{'S', 'M', 'P', ' '}, 1, offsetof(struct snes, apu) + SMP_REGS, sizeof(snes_apu_t) - SMP_REGS},
    [C_ARAM] = {{'A', 'R', 'A', 'M'}, 1, offsetof(struct snes, apu.aram), sizeof(((snes_apu_t *)0)->aram)},
    [C_DSP] = {{'D', 'S', 'P', ' '}, 1, offsetof(struct snes, dsp), sizeof(snes_dsp_t)},
    [C_PICT] = {{'P', 'I', 'C', 'T'}, 1, offsetof(struct snes, fb), sizeof(((struct snes *)0)->fb)},
    [C_SND] = {{'S', 'N', 'D', ' '}, 1, offsetof(struct snes, audio), sizeof(snes_audio_t)},
    [C_MISC] = {{'M', 'I', 'S', 'C'}, 1, 0, sizeof(misc_t)},
    [C_SRAM] = {{'S', 'R', 'A', 'M'}, 1, 0, 0}, /* the cartridge RAM's size */
    [C_DSP1] = {{'D', 'S', 'P', '1'}, 1, offsetof(struct snes, dsp1), sizeof(snes_dsp1_t)},
    [C_GSU] = {{'G', 'S', 'U', ' '}, 1, offsetof(struct snes, gsu), sizeof(snes_gsu_t)},
    [C_SA1] = {{'S', 'A', '1', ' '}, 1, offsetof(struct snes, sa1), sizeof(snes_sa1_t)},
};

_Static_assert(sizeof(bool) == 1, "the bool checks read one byte");
_Static_assert(offsetof(snes_ppu_t, vram) < PPU_REGS && offsetof(snes_ppu_t, oam) < PPU_REGS, "PPU layout");
_Static_assert(offsetof(snes_apu_t, aram) == 0, "SMP layout");

static size_t chunk_size(const snes_t *s, int i) {
    return i == C_SRAM ? s->sram_mask + 1u : chunks[i].size;
}

/* The cartridge's chunks only when it has the part. */
static bool present(const snes_t *s, int i) {
    return i == C_SRAM   ? s->sram != NULL
           : i == C_DSP1 ? s->cart.chip == SNES_CHIP_DSP1
           : i == C_GSU  ? s->coproc == SNES_COPROC_GSU
           : i == C_SA1  ? s->coproc == SNES_COPROC_SA1
                         : true;
}

static int chunk_count(const snes_t *s) {
    int n = 0;
    for (int i = 0; i < CHUNK_MAX; i++) n += present(s, i);
    return n;
}

static uint8_t *chunk_ptr(snes_t *s, int i) {
    return i == C_SRAM ? s->sram : (uint8_t *)s + chunks[i].offset;
}

static void put32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, 4);
}

static uint32_t get32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static uint64_t field_at(const uint8_t *data, size_t at, size_t n) {
    uint64_t v = 0;
    memcpy(&v, data + at, n);
    return v;
}
#define FIELD(data, type, member) field_at(data, offsetof(type, member), sizeof(((type *)0)->member))

/* A bool holding anything but 0 or 1 is undefined behaviour in C: every bool of every chunk is checked. */
static bool bools_ok(const uint8_t *data, const size_t *at, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (data[at[i]] > 1) return false;
    return true;
}
#define BOOLS_OK(data, list) bools_ok(data, list, sizeof list / sizeof list[0])

static bool cpu_ok(const uint8_t *c) {
    static const size_t bools[] = {offsetof(w65816_regs_t, e),        offsetof(w65816_regs_t, wai),
                                   offsetof(w65816_regs_t, stp),      offsetof(w65816_regs_t, nmi_edge),
                                   offsetof(w65816_regs_t, irq_line), offsetof(w65816_regs_t, irq_delayed)};
    if (!BOOLS_OK(c, bools)) return false;
    uint8_t p = (uint8_t)FIELD(c, w65816_regs_t, p);
    /* The states the chip can hold: emulation mode keeps S in page 1 and M, X set; X set keeps the index high bytes 0. */
    if (c[offsetof(w65816_regs_t, e)] && ((FIELD(c, w65816_regs_t, s) >> 8) != 1 || (p & 0x30) != 0x30)) return false;
    return !(p & 0x10) || !((FIELD(c, w65816_regs_t, x) | FIELD(c, w65816_regs_t, y)) >> 8);
}

static bool time_ok(const snes_t *s, const uint8_t *t, uint64_t clock) {
    static const size_t bools[] = {offsetof(snes_io_t, field),     offsetof(snes_io_t, frame_ready),
                                   offsetof(snes_io_t, interlace), offsetof(snes_io_t, overscan),
                                   offsetof(snes_io_t, rdnmi),     offsetof(snes_io_t, timeup),
                                   offsetof(snes_io_t, nmi_pending), offsetof(snes_io_t, strobe),
                                   offsetof(snes_io_t, m_div),     offsetof(snes_io_t, latched)};
    uint64_t start = FIELD(t, snes_io_t, line_start), next = FIELD(t, snes_io_t, next_event);
    uint64_t len = FIELD(t, snes_io_t, line_len);
    int16_t done;
    memcpy(&done, t + offsetof(snes_io_t, done), 2);
    return BOOLS_OK(t, bools) && FIELD(t, snes_io_t, v) < (s->tv == SNES_PAL ? 313u : 263u) &&
           (len == 1360 || len == 1364 || len == 1368) && done >= -1 && done < (int)len && start <= clock &&
           clock - start < 4 * len && next >= start && next <= start + len &&
           FIELD(t, snes_io_t, m_left) <= (t[offsetof(snes_io_t, m_div)] ? 16u : 8u) &&
           FIELD(t, snes_io_t, irq_at) <= clock && FIELD(t, snes_io_t, nmi_at) <= clock &&
           FIELD(t, snes_io_t, last_access) <= clock && /* clocks in the future would hold interrupts back */
           FIELD(t, snes_io_t, htime) <= 0x1FF && FIELD(t, snes_io_t, vtime) <= 0x1FF;
}

static bool dma_ok(const uint8_t *d) {
    static const size_t bools[] = {offsetof(snes_dma_t, begun), offsetof(snes_dma_t, ch_begun)};
    for (int n = 0; n < 8; n++) {
        size_t at = offsetof(snes_dma_t, ch) + (size_t)n * sizeof(snes_dma_ch_t);
        if (d[at + offsetof(snes_dma_ch_t, do_transfer)] > 1 || d[at + offsetof(snes_dma_ch_t, hdma_on)] > 1)
            return false;
    }
    return BOOLS_OK(d, bools); /* addresses and counts wrap in their own widths */
}

static bool ppu_ok(const uint8_t *p) {
#define PF(member) field_at(p, offsetof(snes_ppu_t, member) - PPU_REGS, sizeof(((snes_ppu_t *)0)->member))
    static const size_t bools[] = {offsetof(snes_ppu_t, oam_prio) - PPU_REGS,   offsetof(snes_ppu_t, cg_high) - PPU_REGS,
                                   offsetof(snes_ppu_t, hct_high) - PPU_REGS,   offsetof(snes_ppu_t, vct_high) - PPU_REGS,
                                   offsetof(snes_ppu_t, range_over) - PPU_REGS, offsetof(snes_ppu_t, time_over) - PPU_REGS};
    int32_t mos;
    memcpy(&mos, p + offsetof(snes_ppu_t, mos_start) - PPU_REGS, 4);
    return BOOLS_OK(p, bools) && PF(oam_addr) <= 0x3FF && PF(oam_reload) <= 0x3FF && mos >= 0 && mos <= 400;
#undef PF
}

static bool smp_ok(const snes_t *s, const uint8_t *a, uint64_t clock) {
#define AF(member) field_at(a, offsetof(snes_apu_t, member) - SMP_REGS, sizeof(((snes_apu_t *)0)->member))
    size_t r = offsetof(snes_apu_t, r) - SMP_REGS;
    if (a[r + offsetof(spc700_regs_t, sleep)] > 1 || a[r + offsetof(spc700_regs_t, stop)] > 1) return false;
    for (int i = 0; i < 3; i++)
        if (a[offsetof(snes_apu_t, counter) - SMP_REGS + i] > 15) return false;
    int64_t acc, hz = s->tv == SNES_PAL ? SNES_PAL_MASTER_HZ : SNES_NTSC_MASTER_HZ;
    memcpy(&acc, a + offsetof(snes_apu_t, acc) - SMP_REGS, 8);
    uint64_t last = AF(last);
    return last <= clock && clock - last < 2 * 425568 && acc > -16 * hz && acc < 2 * hz; /* the catch-up's debt, < 1 cycle */
#undef AF
}

static bool dsp_ok(const uint8_t *d, uint64_t smp_cycles) {
    for (int x = 0; x < 8; x++) {
        const uint8_t *v = d + offsetof(snes_dsp_t, v) + (size_t)x * sizeof(snes_voice_t);
        if (FIELD(v, snes_voice_t, nib) > 16 || FIELD(v, snes_voice_t, mode) > 3 || FIELD(v, snes_voice_t, kon_delay) > 5 ||
            FIELD(v, snes_voice_t, env) > 0x7FF || FIELD(v, snes_voice_t, cnt) >= 0x1000)
            return false;
    }
    uint64_t len = FIELD(d, snes_dsp_t, echo_len), pos = FIELD(d, snes_dsp_t, echo_pos), done = FIELD(d, snes_dsp_t, done);
    bool len_ok = len == 4 || (len % 2048 == 0 && len <= 15 * 2048) || (len == 0 && pos == 0);
    return len_ok && (pos < len || pos == 0) && pos % 4 == 0 && FIELD(d, snes_dsp_t, echo_slot) <= 7 &&
           FIELD(d, snes_dsp_t, counter) <= 0x77FF && FIELD(d, snes_dsp_t, noise) <= 0x7FFF &&
           FIELD(d, snes_dsp_t, rs_phase) < 128 && done <= smp_cycles && smp_cycles - done < 32 * 4096;
}

static bool values_ok(const snes_t *s, const uint8_t *const data[]) {
    misc_t misc;
    memcpy(&misc, data[C_MISC], sizeof misc);
    uint64_t smp_cycles = field_at(data[C_SMP], offsetof(snes_apu_t, cycles) - SMP_REGS, 8);
    /* Every other clock is checked against the machine's; the machine's own must leave room above it (the clocks
     * add line and frame lengths, and the largest value means "never" to the SA-1's timer). */
    return misc.clock < (uint64_t)1 << 62 && cpu_ok(data[C_CPU]) && time_ok(s, data[C_TIME], misc.clock) && dma_ok(data[C_DMA]) && ppu_ok(data[C_PPU]) &&
           smp_ok(s, data[C_SMP], misc.clock) && dsp_ok(data[C_DSP], smp_cycles) &&
           FIELD(data[C_SND], snes_audio_t, head) < SNES_AUDIO_BUF &&
           FIELD(data[C_SND], snes_audio_t, count) <= SNES_AUDIO_BUF && misc.wmadd <= 0x1FFFF && misc.memsel <= 1 &&
           misc.save_dirty <= 1 && (!present(s, C_DSP1) || snes_dsp1_state_ok(data[C_DSP1])) &&
           (!present(s, C_GSU) || snes_gsu_state_ok(s, data[C_GSU], misc.clock)) &&
           /* the SA-1's 65816 is the chunk's first member */
           (!present(s, C_SA1) || (cpu_ok(data[C_SA1]) && snes_sa1_state_ok(s, data[C_SA1], misc.clock)));
}

size_t snes_state_size(const snes_t *s) {
    if (!s->rom) return 0;
    size_t size = HEADER_SIZE;
    for (int i = 0; i < CHUNK_MAX; i++)
        if (present(s, i)) size += CHUNK_HEAD + chunk_size(s, i);
    return size;
}

size_t snes_state_save(const snes_t *s, void *buf, size_t cap) {
    size_t total = snes_state_size(s);
    if (!total || !buf || cap < total) return 0;
    uint8_t *p = buf;
    memcpy(p, "SNES", 4);
    put32(p + 4, STATE_FORMAT);
    put32(p + 8, s->crc32);
    put32(p + 12, (uint32_t)s->tv);
    put32(p + 16, (uint32_t)chunk_count(s));
    p += HEADER_SIZE;
    for (int i = 0; i < CHUNK_MAX; i++) {
        if (!present(s, i)) continue;
        size_t size = chunk_size(s, i);
        memcpy(p, chunks[i].tag, 4);
        put32(p + 4, chunks[i].version);
        put32(p + 8, (uint32_t)size);
        p += CHUNK_HEAD;
        if (i == C_MISC) {
            misc_t m = {s->clock, s->cyc, s->wmadd, s->mdr, s->memsel, s->save_dirty, 0};
            memcpy(p, &m, sizeof m);
        } else {
            memcpy(p, chunk_ptr((snes_t *)s, i), size);
        }
        p += size;
    }
    return total;
}

/* snes_state_load without forgetting the rewind history (rewind loads its own snapshots with it). */
static snes_err_t state_load(snes_t *s, const void *buf, size_t len) {
    const uint8_t *p = buf;
    if (!buf || !s->rom || len != snes_state_size(s)) return SNES_ERR_STATE;
    if (memcmp(p, "SNES", 4) != 0 || get32(p + 4) != STATE_FORMAT || get32(p + 8) != s->crc32 ||
        get32(p + 12) != (uint32_t)s->tv || get32(p + 16) != (uint32_t)chunk_count(s))
        return SNES_ERR_STATE;
    const uint8_t *q = p + HEADER_SIZE;
    const uint8_t *data[CHUNK_MAX];
    for (int i = 0; i < CHUNK_MAX; i++) { /* check everything before changing anything */
        if (!present(s, i)) continue;
        if (memcmp(q, chunks[i].tag, 4) != 0 || get32(q + 4) != chunks[i].version || get32(q + 8) != chunk_size(s, i))
            return SNES_ERR_STATE;
        data[i] = q + CHUNK_HEAD;
        q += CHUNK_HEAD + chunk_size(s, i);
    }
    if (!values_ok(s, data)) return SNES_ERR_STATE;
    for (int i = 0; i < CHUNK_MAX; i++) {
        if (!present(s, i)) continue;
        if (i == C_MISC) {
            misc_t m;
            memcpy(&m, data[i], sizeof m);
            s->clock = m.clock, s->cyc = m.cyc, s->wmadd = m.wmadd, s->mdr = m.mdr;
            s->memsel = m.memsel, s->save_dirty = m.save_dirty;
        } else {
            memcpy(chunk_ptr(s, i), data[i], chunk_size(s, i));
        }
    }
    if (s->coproc == SNES_COPROC_SA1) snes_sa1_state_loaded(s);
    snes_bus_map(s); /* the memory map is built from the cartridge, never taken from the file */
    return SNES_OK;
}

snes_err_t snes_state_load(snes_t *s, const void *buf, size_t len) {
    snes_err_t err = state_load(s, buf, len);
    if (err == SNES_OK) rewind_ring_clear(s->rewind);
    return err;
}

snes_err_t snes_rewind_configure(snes_t *s, size_t budget_bytes, int interval_frames) {
    rewind_ring_free(s->rewind);
    s->rewind = NULL;
    s->rewind_budget = budget_bytes;
    s->rewind_interval = interval_frames;
    if (budget_bytes == 0 || interval_frames < 1 || !s->rom) return SNES_OK; /* (no game: made when one loads) */
    s->rewind = rewind_ring_new(snes_state_size(s), budget_bytes, interval_frames);
    return s->rewind ? SNES_OK : SNES_ERR_NOMEM;
}

void snes_rewind_after_frame(snes_t *s) {
    uint8_t *snapshot = rewind_ring_begin(s->rewind);
    if (!snapshot) return;
    snes_state_save(s, snapshot, snes_state_size(s));
    rewind_ring_commit(s->rewind);
}

int snes_rewind_step_back(snes_t *s) {
    const uint8_t *snapshot = rewind_ring_back(s->rewind);
    if (!snapshot) return 0;
    if (state_load(s, snapshot, snes_state_size(s)) != SNES_OK) {
        rewind_ring_clear(s->rewind);
        return 0;
    }
    return 1;
}
