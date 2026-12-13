/* Save states and rewind: the whole machine, one chunk per component holding that component's struct as bytes (the
 * scheme of core_gb/src/state.c).
 *
 * Layout (little-endian hosts): header "NESS", format version, ROM CRC-32, the TV system, chunk count; then per chunk
 * a 4-letter tag, a version and a length, followed by the bytes. A state loads only into the same ROM running on the
 * same TV system (spec §5.6), and only when every chunk's tag, version and length match this build: everything is
 * checked first, so a refused state leaves the machine untouched. Bump a chunk's version by hand when the meaning of
 * its struct changes without its size changing. PRG-RAM and CHR-RAM are chunks sized from the cartridge (0 bytes when
 * it has none); a four-screen cartridge's extra nametable RAM is in the picture chip's ciram (PPU chunk).
 *
 * A state may come from a file someone else made, so the values that pick a place in memory, shift by a count or keep
 * a loop going are checked (values_ok), and what can be worked out again - where the cartridge's banks are and the
 * mirroring - is (nes_mapper_update). The ROM, the held keys, cheats and the rewind history are never in a state. */
#include <stddef.h>
#include <string.h>

#include "nes_internal.h"
#include "rewind_ring.h"

#define STATE_FORMAT 1u
#define HEADER_SIZE 20u
#define CHUNK_HEAD 12u

/* The machine's own fields, in a fixed layout without padding. */
typedef struct {
    uint64_t cycles;
    uint8_t dma_pending, dma_page, open_bus, pad_shift, pad_strobe, reserved[3];
} misc_t;

typedef struct {
    char tag[4];
    uint32_t version;
    size_t offset; /* in struct nes */
    size_t size;   /* 0: sized from the cartridge (PRG-RAM, CHR-RAM), or misc_t */
} chunk_t;

enum { C_CPU, C_PPU, C_APU, C_MAPPER, C_RAM, C_PRG_RAM, C_CHR_RAM, C_PICTURE, C_MISC, CHUNK_MAX };

static const chunk_t chunks[CHUNK_MAX] = {
    [C_CPU] = {{'C', 'P', 'U', ' '}, 1, offsetof(struct nes, cpu), sizeof(nes_cpu_t)},
    [C_PPU] = {{'P', 'P', 'U', ' '}, 1, offsetof(struct nes, ppu), sizeof(nes_ppu_t)},
    [C_APU] = {{'A', 'P', 'U', ' '}, 1, offsetof(struct nes, apu), sizeof(nes_apu_t)},
    [C_MAPPER] = {{'M', 'A', 'P', 'R'}, 1, offsetof(struct nes, mapper), sizeof(nes_mapper_t)},
    [C_RAM] = {{'W', 'R', 'A', 'M'}, 1, offsetof(struct nes, ram), NES_RAM_SIZE},
    [C_PRG_RAM] = {{'P', 'R', 'A', 'M'}, 1, 0, 0},
    [C_CHR_RAM] = {{'C', 'R', 'A', 'M'}, 1, 0, 0},
    [C_PICTURE] = {{'P', 'I', 'C', 'T'}, 1, offsetof(struct nes, frame), sizeof(uint16_t) * NES_WIDTH * NES_HEIGHT},
    [C_MISC] = {{'M', 'I', 'S', 'C'}, 1, 0, sizeof(misc_t)},
};

_Static_assert(sizeof(bool) == 1, "the bool checks read one byte");

static size_t chunk_size(const nes_t *n, int i) {
    return i == C_PRG_RAM ? n->prg_ram_len : i == C_CHR_RAM ? n->info.chr_ram_size : chunks[i].size;
}

/* Where a chunk's bytes live in the machine (not for C_MISC). */
static uint8_t *chunk_mem(const nes_t *n, int i) {
    return i == C_PRG_RAM ? n->prg_ram : i == C_CHR_RAM ? n->chr_ram : (uint8_t *)n + chunks[i].offset;
}

static void put32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, 4);
}

static uint32_t get32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* A field of a chunk's struct, read from the state's bytes (little-endian hosts, like the layout). */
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
    static const size_t bools[] = {offsetof(nes_cpu_t, nmi_line), offsetof(nes_cpu_t, nmi_seen),
                                   offsetof(nes_cpu_t, nmi_edge), offsetof(nes_cpu_t, poll),
                                   offsetof(nes_cpu_t, take_int), offsetof(nes_cpu_t, jammed)};
    return BOOLS_OK(c, bools) && FIELD(c, nes_cpu_t, irq) <= (NES_IRQ_FRAME | NES_IRQ_DMC | NES_IRQ_MAPPER);
}

static bool ppu_ok(const nes_t *n, const uint8_t *p) {
    static const size_t bools[] = {offsetof(nes_ppu_t, w),           offsetof(nes_ppu_t, odd),
                                   offsetof(nes_ppu_t, skip),        offsetof(nes_ppu_t, no_vbl),
                                   offsetof(nes_ppu_t, frame_ready), offsetof(nes_ppu_t, spr0_next)};
    uint64_t eval = FIELD(p, nes_ppu_t, eval), oam2_i = FIELD(p, nes_ppu_t, oam2_i), copy = FIELD(p, nes_ppu_t, copy);
    /* The evaluation's step, copy count and secondary-OAM index agree as the chip leaves them, or the copy would
     * write past oam2: a sprite's Y lands on a multiple of 4, and a copy always has bytes left that fit. */
    bool eval_ok = eval <= EVAL_DONE && copy <= 3 && oam2_i <= 32 &&
                   (eval != EVAL_Y || (oam2_i < 32 && oam2_i % 4 == 0)) &&
                   (eval != EVAL_COPY || (copy >= 1 && oam2_i + copy <= 32)) && (eval != EVAL_FULL_COPY || copy >= 1);
    return BOOLS_OK(p, bools) && FIELD(p, nes_ppu_t, v) <= 0x7FFF && FIELD(p, nes_ppu_t, t) <= 0x7FFF &&
           FIELD(p, nes_ppu_t, x) <= 7 && FIELD(p, nes_ppu_t, line) < nes_regions[n->run_timing].lines &&
           FIELD(p, nes_ppu_t, dot) <= 340 && eval_ok && FIELD(p, nes_ppu_t, spr_count) <= 8;
}

static bool mapper_ok(const uint8_t *m) {
    static const size_t bools[] = {offsetof(nes_mapper_t, reload), offsetof(nes_mapper_t, irq_on),
                                   offsetof(nes_mapper_t, a12)};
    return BOOLS_OK(m, bools) && FIELD(m, nes_mapper_t, shift_n) < 5; /* bank numbers wrap in nes_mapper_update */
}

static bool apu_bools_ok(const uint8_t *a) {
    static const size_t bools[] = {offsetof(nes_apu_t, dmc_silent), offsetof(nes_apu_t, dmc_full),
                                   offsetof(nes_apu_t, dmc_dma), offsetof(nes_apu_t, half_now)};
    static const size_t ch_bools[] = {offsetof(nes_apu_ch_t, on),          offsetof(nes_apu_ch_t, halt),
                                      offsetof(nes_apu_ch_t, halt_new),    offsetof(nes_apu_ch_t, env_const),
                                      offsetof(nes_apu_ch_t, env_start),   offsetof(nes_apu_ch_t, sweep_reload),
                                      offsetof(nes_apu_ch_t, lin_reload),  offsetof(nes_apu_ch_t, noise_mode)};
    for (size_t i = 0; i < 4; i++)
        if (!BOOLS_OK(a + offsetof(nes_apu_t, ch) + i * sizeof(nes_apu_ch_t), ch_bools)) return false;
    return BOOLS_OK(a, bools);
}

static bool values_ok(const nes_t *n, const uint8_t *const data[]) {
    misc_t misc;
    memcpy(&misc, data[C_MISC], sizeof misc);
    if (!cpu_ok(data[C_CPU]) || !ppu_ok(n, data[C_PPU]) || !mapper_ok(data[C_MAPPER]) || misc.dma_pending > 1 ||
        misc.pad_strobe > 1 || !apu_bools_ok(data[C_APU])) {
        return false;
    }
    nes_apu_t apu;
    memcpy(&apu, data[C_APU], sizeof apu);
    return nes_apu_values_ok(n, &apu); /* its numbers, beside the tables they index */
}

size_t nes_state_size(const nes_t *n) {
    size_t size = HEADER_SIZE;
    for (int i = 0; i < CHUNK_MAX; i++) size += CHUNK_HEAD + chunk_size(n, i);
    return size;
}

size_t nes_state_save(const nes_t *n, void *buf, size_t cap) {
    size_t total = nes_state_size(n);
    if (!buf || cap < total) return 0;
    uint8_t *p = buf;
    memcpy(p, "NESS", 4);
    put32(p + 4, STATE_FORMAT);
    put32(p + 8, n->info.crc32);
    put32(p + 12, (uint32_t)n->run_timing);
    put32(p + 16, CHUNK_MAX);
    p += HEADER_SIZE;
    for (int i = 0; i < CHUNK_MAX; i++) {
        size_t size = chunk_size(n, i);
        memcpy(p, chunks[i].tag, 4);
        put32(p + 4, chunks[i].version);
        put32(p + 8, (uint32_t)size);
        p += CHUNK_HEAD;
        if (i == C_MISC) {
            misc_t m = {n->cycles, n->dma_pending, n->dma_page, n->open_bus, n->pad_shift, n->pad_strobe, {0}};
            memcpy(p, &m, sizeof m);
        } else if (i == C_APU) { /* its counters as they are now (nes_apu_sync) */
            nes_apu_t apu = n->apu;
            nes_apu_sync(n, &apu);
            memcpy(p, &apu, sizeof apu);
        } else if (size) {
            memcpy(p, chunk_mem(n, i), size);
        }
        p += size;
    }
    return total;
}

/* nes_state_load without forgetting the rewind history (rewind loads its own snapshots with it). */
static nes_err_t state_load(nes_t *n, const void *buf, size_t len) {
    const uint8_t *p = buf;
    if (!buf || len != nes_state_size(n)) return NES_ERR_STATE;
    if (memcmp(p, "NESS", 4) != 0 || get32(p + 4) != STATE_FORMAT || get32(p + 8) != n->info.crc32 ||
        get32(p + 12) != (uint32_t)n->run_timing || get32(p + 16) != CHUNK_MAX) {
        return NES_ERR_STATE;
    }
    const uint8_t *q = p + HEADER_SIZE;
    const uint8_t *data[CHUNK_MAX];
    for (int i = 0; i < CHUNK_MAX; i++) { /* check everything before changing anything */
        size_t size = chunk_size(n, i);
        if (memcmp(q, chunks[i].tag, 4) != 0 || get32(q + 4) != chunks[i].version || get32(q + 8) != size)
            return NES_ERR_STATE;
        data[i] = q + CHUNK_HEAD;
        q += CHUNK_HEAD + size;
    }
    if (!values_ok(n, data)) return NES_ERR_STATE;
    for (int i = 0; i < CHUNK_MAX; i++) {
        size_t size = chunk_size(n, i);
        if (i == C_MISC) {
            misc_t m;
            memcpy(&m, data[i], sizeof m);
            n->cycles = m.cycles;
            n->dma_pending = m.dma_pending;
            n->dma_page = m.dma_page;
            n->open_bus = m.open_bus;
            n->pad_shift = m.pad_shift;
            n->pad_strobe = m.pad_strobe;
        } else if (size) {
            memcpy(chunk_mem(n, i), data[i], size);
        }
    }
    nes_mapper_update(n); /* where the banks are is worked out from the registers, never taken from the file */
    nes_apu_changed(n);
    nes_sync_enter(n);
    return NES_OK;
}

nes_err_t nes_state_load(nes_t *n, const void *buf, size_t len) {
    nes_err_t err = state_load(n, buf, len);
    if (err == NES_OK) rewind_ring_clear(n->rewind);
    return err;
}

nes_err_t nes_rewind_configure(nes_t *n, size_t budget_bytes, int interval_frames) {
    rewind_ring_free(n->rewind);
    n->rewind = NULL;
    n->rewind_budget = budget_bytes;
    n->rewind_interval = interval_frames;
    if (budget_bytes == 0 || interval_frames < 1) return NES_OK;
    n->rewind = rewind_ring_new(nes_state_size(n), budget_bytes, interval_frames);
    return n->rewind ? NES_OK : NES_ERR_NOMEM;
}

void nes_rewind_after_frame(nes_t *n) {
    uint8_t *snapshot = rewind_ring_begin(n->rewind);
    if (!snapshot) return;
    nes_state_save(n, snapshot, nes_state_size(n));
    rewind_ring_commit(n->rewind);
}

int nes_rewind_step_back(nes_t *n) {
    const uint8_t *snapshot = rewind_ring_back(n->rewind);
    if (!snapshot) return 0;
    if (state_load(n, snapshot, nes_state_size(n)) != NES_OK) {
        rewind_ring_clear(n->rewind);
        return 0;
    }
    return 1;
}
