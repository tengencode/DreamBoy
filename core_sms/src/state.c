/* Save states and rewind: the whole machine, one chunk per component holding that component's struct as bytes (the
 * scheme of core_nes/src/state.c).
 *
 * Layout (little-endian hosts): header "SMSS", format version, the console, ROM CRC-32, the TV system, the region,
 * chunk count; then per chunk a 4-letter tag, a version and a length, followed by the bytes. A state loads only into
 * the same console of this core running the same ROM on the same TV system and region (spec §5.6), and only when every
 * chunk's tag, version and length match this build: everything is checked first, so a refused state leaves the
 * machine untouched. Bump a chunk's version by hand when the meaning of its struct changes without its size changing.
 *
 * A state may come from a file someone else made, so the values that pick a place in memory, index a table or keep a
 * loop going are checked (values_ok), and where the cartridge's banks are is worked out again (sms_map). The ROM, the
 * held keys, cheats and the rewind history are never in a state; the sound not yet read is (a rewind snapshot is taken
 * as a frame ends, before its sound is read, as in the other cores). */
#include <stddef.h>
#include <string.h>

#include "rewind_ring.h"
#include "sms_internal.h"

#define STATE_FORMAT 1u
#define HEADER_SIZE 28u
#define CHUNK_HEAD 12u

/* The machine's own fields, in a fixed layout without padding. */
typedef struct {
    uint64_t cycles;
    uint32_t save_used;
    uint8_t io_ctrl, gg_stereo, save_dirty, reserved[5];
} misc_t;

typedef struct {
    char tag[4];
    uint32_t version;
    size_t offset; /* in struct sms */
    size_t size;   /* misc_t for C_MISC */
} chunk_t;

enum { C_CPU, C_VDP, C_PSG, C_MAPPER, C_RAM, C_CART_RAM, C_PICTURE, C_SOUND, C_MISC, CHUNK_MAX };

static const chunk_t chunks[CHUNK_MAX] = {
    [C_CPU] = {{'Z', '8', '0', ' '}, 1, offsetof(struct sms, z80), sizeof(sms_z80_t)},
    [C_VDP] = {{'V', 'D', 'P', ' '}, 1, offsetof(struct sms, vdp), sizeof(sms_vdp_t)},
    [C_PSG] = {{'P', 'S', 'G', ' '}, 1, offsetof(struct sms, psg), sizeof(sms_psg_t)},
    [C_MAPPER] = {{'M', 'A', 'P', 'R'}, 1, offsetof(struct sms, mapper), sizeof(sms_mapper_t)},
    [C_RAM] = {{'W', 'R', 'A', 'M'}, 1, offsetof(struct sms, ram), SMS_RAM_SIZE},
    [C_CART_RAM] = {{'C', 'R', 'A', 'M'}, 1, offsetof(struct sms, cart_ram), SMS_CART_RAM},
    [C_PICTURE] = {{'P', 'I', 'C', 'T'}, 1, offsetof(struct sms, frame), sizeof(uint16_t) * 256 * 192},
    [C_SOUND] = {{'S', 'N', 'D', ' '}, 1, offsetof(struct sms, audio), sizeof(sms_audio_t)},
    [C_MISC] = {{'M', 'I', 'S', 'C'}, 1, 0, sizeof(misc_t)},
};

_Static_assert(sizeof(bool) == 1, "the bool checks read one byte");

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
    static const size_t bools[] = {offsetof(sms_z80_t, iff1),     offsetof(sms_z80_t, iff2),
                                   offsetof(sms_z80_t, halted),   offsetof(sms_z80_t, ei_delay),
                                   offsetof(sms_z80_t, prefixed), offsetof(sms_z80_t, irq),
                                   offsetof(sms_z80_t, nmi)};
    return BOOLS_OK(c, bools) && FIELD(c, sms_z80_t, im) <= 2;
}

static bool vdp_ok(const sms_t *s, const uint8_t *v, uint64_t cycles) {
    static const size_t bools[] = {offsetof(sms_vdp_t, latch), offsetof(sms_vdp_t, line_pending),
                                   offsetof(sms_vdp_t, frame_ready)};
    uint64_t start = FIELD(v, sms_vdp_t, line_start);
    return BOOLS_OK(v, bools) && FIELD(v, sms_vdp_t, addr) <= 0x3FFF && FIELD(v, sms_vdp_t, code) <= 3 &&
           FIELD(v, sms_vdp_t, line) < sms_timings[s->run_tv].lines && start <= cycles && cycles - start < 228 * 2;
}

static bool psg_ok(const uint8_t *p, uint64_t cycles) {
    for (int i = 0; i < 4; i++) {
        if (p[offsetof(sms_psg_t, vol) + i] > 15 || p[offsetof(sms_psg_t, out) + i] > 1) return false;
        uint16_t count;
        memcpy(&count, p + offsetof(sms_psg_t, count) + i * 2, 2);
        if (count > 0x400) return false;
        if (i < 3) {
            uint16_t period;
            memcpy(&period, p + offsetof(sms_psg_t, period) + i * 2, 2);
            if (period > 0x3FF) return false;
        }
    }
    int32_t sum[2], hp_x[2], hp_y[2];
    memcpy(&sum[0], p + offsetof(sms_psg_t, sum_l), 4);
    memcpy(&sum[1], p + offsetof(sms_psg_t, sum_r), 4);
    memcpy(hp_x, p + offsetof(sms_psg_t, hp_x), sizeof hp_x);
    memcpy(hp_y, p + offsetof(sms_psg_t, hp_y), sizeof hp_y);
    for (int i = 0; i < 2; i++) /* a sample's sum is at most 64 clocks of four channels at full volume */
        if (sum[i] < 0 || sum[i] > 64 * 32764 || hp_x[i] < 0 || hp_x[i] > 32764 || hp_y[i] < -(1 << 24) ||
            hp_y[i] > (1 << 24))
            return false;
    uint64_t at = FIELD(p, sms_psg_t, at);
    return FIELD(p, sms_psg_t, noise) <= 7 && FIELD(p, sms_psg_t, latch) <= 7 && FIELD(p, sms_psg_t, toggle) <= 1 &&
           FIELD(p, sms_psg_t, lfsr) != 0 && at <= cycles && cycles - at < 16 * 4096 &&
           FIELD(p, sms_psg_t, acc) < SMS_PAL_CPU_HZ + SMS_NTSC_CPU_HZ && FIELD(p, sms_psg_t, n) < 64;
}

static bool mapper_ok(const uint8_t *m) {
    static const size_t bools[] = {offsetof(sms_mapper_t, decided)};
    return BOOLS_OK(m, bools) && FIELD(m, sms_mapper_t, type) <= SMS_MAPPER_KOREAN; /* banks wrap in sms_map */
}

static bool values_ok(const sms_t *s, const uint8_t *const data[]) {
    misc_t misc;
    memcpy(&misc, data[C_MISC], sizeof misc);
    return cpu_ok(data[C_CPU]) && vdp_ok(s, data[C_VDP], misc.cycles) && psg_ok(data[C_PSG], misc.cycles) &&
           mapper_ok(data[C_MAPPER]) && misc.save_used <= SMS_CART_RAM && misc.save_dirty <= 1 &&
           FIELD(data[C_SOUND], sms_audio_t, head) < SMS_AUDIO_BUF &&
           FIELD(data[C_SOUND], sms_audio_t, count) <= SMS_AUDIO_BUF;
}

size_t sms_state_size(const sms_t *s) {
    size_t size = HEADER_SIZE;
    for (int i = 0; i < CHUNK_MAX; i++) size += CHUNK_HEAD + chunks[i].size;
    return s->rom ? size : 0;
}

size_t sms_state_save(const sms_t *s, void *buf, size_t cap) {
    size_t total = sms_state_size(s);
    if (!total || !buf || cap < total) return 0;
    uint8_t *p = buf;
    memcpy(p, "SMSS", 4);
    put32(p + 4, STATE_FORMAT);
    put32(p + 8, (uint32_t)s->console);
    put32(p + 12, s->crc32);
    put32(p + 16, (uint32_t)s->run_tv);
    put32(p + 20, (uint32_t)s->run_region);
    put32(p + 24, CHUNK_MAX);
    p += HEADER_SIZE;
    for (int i = 0; i < CHUNK_MAX; i++) {
        size_t size = chunks[i].size;
        memcpy(p, chunks[i].tag, 4);
        put32(p + 4, chunks[i].version);
        put32(p + 8, (uint32_t)size);
        p += CHUNK_HEAD;
        if (i == C_MISC) {
            misc_t m = {s->cycles, s->save_used, s->io_ctrl, s->gg_stereo, s->save_dirty, {0}};
            memcpy(p, &m, sizeof m);
        } else {
            memcpy(p, (const uint8_t *)s + chunks[i].offset, size);
        }
        p += size;
    }
    return total;
}

/* sms_state_load without forgetting the rewind history (rewind loads its own snapshots with it). */
static sms_err_t state_load(sms_t *s, const void *buf, size_t len) {
    const uint8_t *p = buf;
    if (!buf || !s->rom || len != sms_state_size(s)) return SMS_ERR_STATE;
    if (memcmp(p, "SMSS", 4) != 0 || get32(p + 4) != STATE_FORMAT || get32(p + 8) != (uint32_t)s->console ||
        get32(p + 12) != s->crc32 || get32(p + 16) != (uint32_t)s->run_tv || get32(p + 20) != (uint32_t)s->run_region ||
        get32(p + 24) != CHUNK_MAX) {
        return SMS_ERR_STATE;
    }
    const uint8_t *q = p + HEADER_SIZE;
    const uint8_t *data[CHUNK_MAX];
    for (int i = 0; i < CHUNK_MAX; i++) { /* check everything before changing anything */
        if (memcmp(q, chunks[i].tag, 4) != 0 || get32(q + 4) != chunks[i].version || get32(q + 8) != chunks[i].size)
            return SMS_ERR_STATE;
        data[i] = q + CHUNK_HEAD;
        q += CHUNK_HEAD + chunks[i].size;
    }
    if (!values_ok(s, data)) return SMS_ERR_STATE;
    for (int i = 0; i < CHUNK_MAX; i++) {
        if (i == C_MISC) {
            misc_t m;
            memcpy(&m, data[i], sizeof m);
            s->cycles = m.cycles;
            s->save_used = m.save_used;
            s->io_ctrl = m.io_ctrl;
            s->gg_stereo = m.gg_stereo;
            s->save_dirty = m.save_dirty;
        } else {
            memcpy((uint8_t *)s + chunks[i].offset, data[i], chunks[i].size);
        }
    }
    sms_map(s); /* where the banks are is worked out from the registers, never taken from the file */
    return SMS_OK;
}

sms_err_t sms_state_load(sms_t *s, const void *buf, size_t len) {
    sms_err_t err = state_load(s, buf, len);
    if (err == SMS_OK) rewind_ring_clear(s->rewind);
    return err;
}

sms_err_t sms_rewind_configure(sms_t *s, size_t budget_bytes, int interval_frames) {
    rewind_ring_free(s->rewind);
    s->rewind = NULL;
    s->rewind_budget = budget_bytes;
    s->rewind_interval = interval_frames;
    if (budget_bytes == 0 || interval_frames < 1 || !s->rom) return SMS_OK; /* (no game: made when one loads) */
    s->rewind = rewind_ring_new(sms_state_size(s), budget_bytes, interval_frames);
    return s->rewind ? SMS_OK : SMS_ERR_NOMEM;
}

void sms_rewind_after_frame(sms_t *s) {
    uint8_t *snapshot = rewind_ring_begin(s->rewind);
    if (!snapshot) return;
    sms_state_save(s, snapshot, sms_state_size(s));
    rewind_ring_commit(s->rewind);
}

int sms_rewind_step_back(sms_t *s) {
    const uint8_t *snapshot = rewind_ring_back(s->rewind);
    if (!snapshot) return 0;
    if (state_load(s, snapshot, sms_state_size(s)) != SMS_OK) {
        rewind_ring_clear(s->rewind);
        return 0;
    }
    return 1;
}
