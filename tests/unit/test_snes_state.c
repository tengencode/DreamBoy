#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 15: the save file, save states, rewind, and the European TV system end to end. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

static snes_t *machine(snes_map_t map, snes_tv_t tv, uint8_t chip, uint8_t ram, uint8_t mark) {
    size_t size;
    uint8_t *rom = snestu_rom(map, 512, chip, ram, &size);
    rom[0x1234] = mark; /* another ROM: another CRC */
    snes_t *s = snes_create();
    snes_set_tv(s, tv);
    if (snes_load_rom(s, rom, size) != SNES_OK) snes_destroy(s), s = NULL;
    free(rom);
    return s;
}

/* A machine that is never still: the CPU (code in WRAM) starts DMA on channels 0-6 (65,536 bytes each, about ten
 * frames of it) again and again into VRAM, HDMA on channel 7 writes BG1HOFS every line, BG1 is shown, and voice 0 of
 * the S-DSP plays noise. */
static snes_t *busy(snes_map_t map, snes_tv_t tv, uint8_t mark) {
    snes_t *s = machine(map, tv, 0x02, 0x01, mark);
    for (unsigned i = 0; i < 0x10000; i++) s->wram[0x4000 + i] = (uint8_t)(i * 7 + (i >> 9));
    uint8_t *t = s->wram + 0x2000; /* the HDMA table: 200 entries of one line, then the end */
    for (int i = 0; i < 200; i++) t[i * 3] = 1, t[i * 3 + 1] = (uint8_t)(i * 3), t[i * 3 + 2] = 0;
    t[600] = 0;
    for (unsigned n = 0; n < 7; n++) {
        w(s, 0x4300 + n * 16, 0x01), w(s, 0x4301 + n * 16, 0x18);
        w(s, 0x4302 + n * 16, (uint8_t)(n * 0x20)), w(s, 0x4303 + n * 16, 0x40), w(s, 0x4304 + n * 16, 0x7E);
        w(s, 0x4305 + n * 16, 0), w(s, 0x4306 + n * 16, 0);
    }
    w(s, 0x4370, 0x02), w(s, 0x4371, 0x0D), w(s, 0x4372, 0x00), w(s, 0x4373, 0x20), w(s, 0x4374, 0x7E);
    w(s, 0x420C, 0x80);
    w(s, 0x2100, 0x0F), w(s, 0x2105, 0x01), w(s, 0x2107, 0x70), w(s, 0x212C, 0x01), w(s, 0x2115, 0x80);
    static const uint8_t code[] = {
        0xA9, 0x7F, 0x8D, 0x0B, 0x42, /* LDA #$7F; STA $420B */
        0xE6, 0x10,                   /* INC $10 */
        0x80, 0xF7,                   /* BRA to the start */
    };
    snestu_code(s, 0x7E0100, code, sizeof code);
    /* The S-DSP: voice 0 plays noise at full volume (a looping silent BRR block at $0200). */
    uint8_t *ram = s->apu.aram;
    ram[0x300] = 0x00, ram[0x301] = 0x02, ram[0x302] = 0x00, ram[0x303] = 0x02, ram[0x200] = 0x03;
    snes_dsp_write(s, 0x5D, 0x03), snes_dsp_write(s, 0x3D, 0x01), snes_dsp_write(s, 0x6C, 0x20 | 0x18);
    snes_dsp_write(s, 0x00, 0x40), snes_dsp_write(s, 0x01, 0x40), snes_dsp_write(s, 0x07, 0x7F);
    snes_dsp_write(s, 0x0C, 0x40), snes_dsp_write(s, 0x1C, 0x40), snes_dsp_write(s, 0x4C, 0x01);
    return s;
}

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001B3ull;
    return h;
}

/* Runs n frames: a hash of every picture and all the sound. */
static uint64_t run(snes_t *s, int n) {
    uint64_t h = 0xCBF29CE484222325ull;
    int16_t buf[4096 * 2];
    for (int f = 0; f < n; f++) {
        snes_run_frame(s);
        h = fnv(h, snes_framebuffer(s), SNES_WIDTH * SNES_HEIGHT * 2);
        size_t k = snes_audio_read(s, buf, 4096);
        h = fnv(h, buf, k * 4);
    }
    return h;
}

static uint8_t *state(const snes_t *s, size_t *size) {
    *size = snes_state_size(s);
    uint8_t *b = malloc(*size);
    CHECK_EQ(snes_state_save(s, b, *size), *size);
    return b;
}

TEST(snes_save_rules) {
    snes_t *s = machine(SNES_MAP_LOROM, SNES_NTSC, 0x00, 0x00, 0);
    CHECK_EQ(snes_save_size(s), 0);
    snes_destroy(s);
    s = machine(SNES_MAP_LOROM, SNES_NTSC, 0x01, 0x03, 0); /* RAM without a battery: no save file */
    CHECK_EQ(snes_save_size(s), 0);
    snes_destroy(s);
    static const uint8_t ram[4] = {1, 3, 5, 7};
    for (int k = 0; k < 4; k++) {
        s = machine(SNES_MAP_LOROM, SNES_NTSC, 0x02, ram[k], 0);
        CHECK_EQ(snes_save_size(s), 1024u << ram[k]);
        snes_destroy(s);
    }
    /* Forgiving: what fits, the rest $FF. */
    static const size_t lens[] = {0, 1, 2047, 777, 256 * 1024 + 1};
    uint8_t *in = malloc(256 * 1024 + 1), out[2048];
    for (size_t i = 0; i < 256 * 1024 + 1; i++) in[i] = (uint8_t)(i * 13 + 1);
    for (size_t k = 0; k < sizeof lens / sizeof lens[0]; k++) {
        s = machine(SNES_MAP_LOROM, SNES_NTSC, 0x02, 0x01, 0);
        snes_save_read(s, in, lens[k]);
        CHECK_EQ(snes_save_write(s, out, sizeof out), 2048);
        for (size_t i = 0; i < 2048; i++) CHECK_EQ(out[i], i < lens[k] ? in[i] : 0xFF);
        CHECK_EQ(snes_save_write(s, out, 2047), 0); /* too small a buffer */
        snes_destroy(s);
    }
    free(in);
    /* Dirty once per burst of writes, and only for the cartridge RAM. */
    s = machine(SNES_MAP_LOROM, SNES_NTSC, 0x02, 0x01, 0);
    CHECK_EQ(snes_save_dirty(s), 0);
    w(s, 0x7E0000, 1);
    CHECK_EQ(snes_save_dirty(s), 0);
    w(s, 0x700010, 0x42), w(s, 0x700011, 0x43);
    CHECK_EQ(snes_save_dirty(s), 1);
    CHECK_EQ(snes_save_dirty(s), 0);
    CHECK_EQ(snes_save_write(s, out, sizeof out), 2048);
    CHECK_EQ(out[0x10], 0x42);
    snes_destroy(s);
}

TEST(snes_save_survives_reset) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_HIROM, 512, 0x02, 0x03, &size);
    snes_t *s = snes_create();
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    w(s, 0x306000, 0x99); /* HiROM's RAM at $20-$3F:$6000 */
    snes_reset(s);
    CHECK_EQ(snes_debug_peek(s, 0x306000), 0x99);
    rom[0x1234] ^= 1;
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK); /* another ROM: its own RAM, all $FF */
    CHECK_EQ(snes_debug_peek(s, 0x306000), 0xFF);
    free(rom);
    snes_destroy(s);
}

TEST(snes_state_round_trip) {
    for (int k = 0; k < 4; k++) {
        snes_map_t map = k & 1 ? SNES_MAP_HIROM : SNES_MAP_LOROM;
        snes_tv_t tv = k & 2 ? SNES_PAL : SNES_NTSC;
        snes_t *s = busy(map, tv, 0), *t = busy(map, tv, 0);
        run(s, 37);
        for (int i = 0; i < 777; i++) snes_debug_step(s); /* somewhere inside a frame */
        CHECK(s->dma.active != 0);                         /* in the middle of a DMA */
        CHECK(s->dma.hdmaen != 0);
        size_t n, m;
        uint8_t *a = state(s, &n);
        CHECK_EQ(snes_state_load(t, a, n), SNES_OK);
        uint8_t *b = state(t, &m);
        CHECK_EQ(m, n);
        CHECK(!memcmp(a, b, n));
        CHECK_EQ(run(t, 30), run(s, 30));
        free(a), free(b);
        snes_destroy(s), snes_destroy(t);
    }
}

/* The chunk with tag `tag` in a state: its data and length. */
static uint8_t *chunk(uint8_t *st, size_t size, const char *tag, uint32_t *len) {
    for (size_t at = 20; at + 12 <= size;) {
        uint32_t l;
        memcpy(&l, st + at + 8, 4);
        if (!memcmp(st + at, tag, 4)) {
            if (len) *len = l;
            return st + at + 12;
        }
        at += 12 + l;
    }
    return NULL;
}

TEST(snes_state_refuses) {
    snes_t *s = busy(SNES_MAP_LOROM, SNES_NTSC, 0), *twin = busy(SNES_MAP_LOROM, SNES_NTSC, 0);
    run(s, 5), run(twin, 5);
    size_t n;
    uint8_t *good = state(s, &n), *bad = malloc(n + 1);
    /* Wrong magic; a Sega state's; another ROM's; the other TV system's. */
    memcpy(bad, good, n), memcpy(bad, "SNEX", 4);
    CHECK_EQ(snes_state_load(s, bad, n), SNES_ERR_STATE);
    memcpy(bad, good, n), memcpy(bad, "SMSS", 4);
    CHECK_EQ(snes_state_load(s, bad, n), SNES_ERR_STATE);
    snes_t *other = busy(SNES_MAP_LOROM, SNES_NTSC, 1), *pal = busy(SNES_MAP_LOROM, SNES_PAL, 0);
    size_t on;
    uint8_t *os = state(other, &on);
    CHECK_EQ(on, n);
    CHECK_EQ(snes_state_load(s, os, on), SNES_ERR_STATE);
    free(os);
    os = state(pal, &on);
    CHECK_EQ(snes_state_load(s, os, on), SNES_ERR_STATE);
    free(os);
    snes_destroy(other), snes_destroy(pal);
    /* Truncated at every chunk boundary, one byte short, one byte long. */
    for (size_t at = 20; at < n;) {
        CHECK_EQ(snes_state_load(s, good, at), SNES_ERR_STATE);
        uint32_t l;
        memcpy(&l, good + at + 8, 4);
        at += 12 + l;
    }
    CHECK_EQ(snes_state_load(s, good, n - 1), SNES_ERR_STATE);
    memcpy(bad, good, n), bad[n] = 0;
    CHECK_EQ(snes_state_load(s, bad, n + 1), SNES_ERR_STATE);
    /* A chunk's length changed (the total kept): the next chunk's tag no longer lines up. */
    memcpy(bad, good, n);
    uint32_t len;
    uint8_t *ppu = chunk(bad, n, "PPU ", &len);
    len -= 4;
    memcpy(ppu - 4, &len, 4);
    CHECK_EQ(snes_state_load(s, bad, n), SNES_ERR_STATE);
    /* None of that changed the machine. */
    CHECK_EQ(run(s, 3), run(twin, 3));
    free(good), free(bad);
    snes_destroy(s), snes_destroy(twin);
}

typedef struct {
    const char *tag;
    size_t at, width; /* in the chunk's data */
} field_t;

TEST(snes_state_bad_values_safe) {
    const size_t ppu0 = offsetof(snes_ppu_t, inidisp), smp0 = offsetof(snes_apu_t, r);
    const field_t fields[] = {
        {"PPU ", offsetof(snes_ppu_t, vaddr) - ppu0, 2},           /* the VRAM address: masked in use */
        {"PPU ", offsetof(snes_ppu_t, oam_addr) - ppu0, 2},
        {"PPU ", offsetof(snes_ppu_t, mos_start) - ppu0, 4},
        {"DMA ", offsetof(snes_dma_t, ch) + offsetof(snes_dma_ch_t, das), 2},
        {"DMA ", offsetof(snes_dma_t, ch) + offsetof(snes_dma_ch_t, a2a), 2},
        {"DMA ", offsetof(snes_dma_t, ch) + offsetof(snes_dma_ch_t, ntrl), 1},
        {"DMA ", offsetof(snes_dma_t, pos), 4},
        {"SMP ", offsetof(snes_apu_t, target) - smp0, 1},
        {"SMP ", offsetof(snes_apu_t, counter) - smp0, 1},
        {"SMP ", offsetof(snes_apu_t, stage) - smp0, 1},
        {"SMP ", offsetof(snes_apu_t, acc) - smp0, 8},
        {"DSP ", offsetof(snes_dsp_t, v) + offsetof(snes_voice_t, brr), 2},
        {"DSP ", offsetof(snes_dsp_t, v) + offsetof(snes_voice_t, env), 2},
        {"DSP ", offsetof(snes_dsp_t, v) + offsetof(snes_voice_t, nib), 1},
        {"DSP ", offsetof(snes_dsp_t, v) + offsetof(snes_voice_t, cnt), 2},
        {"DSP ", offsetof(snes_dsp_t, echo_pos), 2},
        {"DSP ", offsetof(snes_dsp_t, echo_len), 2},
        {"DSP ", offsetof(snes_dsp_t, rs_phase), 1},
        {"DSP ", offsetof(snes_dsp_t, done), 8},
        {"TIME", offsetof(snes_io_t, v), 2},
        {"TIME", offsetof(snes_io_t, line_len), 2},
        {"TIME", offsetof(snes_io_t, done), 2},
        {"TIME", offsetof(snes_io_t, m_left), 1},
        {"SND ", offsetof(snes_audio_t, head), 4},
        {"SND ", offsetof(snes_audio_t, count), 4},
        {"CPU ", offsetof(w65816_regs_t, e), 1},
        {"MISC", 16, 4}, /* the WRAM port's address */
    };
    for (size_t k = 0; k < sizeof fields / sizeof fields[0]; k++) {
        snes_t *s = busy(SNES_MAP_LOROM, SNES_NTSC, 0);
        run(s, 3);
        size_t n;
        uint8_t *st = state(s, &n);
        uint8_t *d = chunk(st, n, fields[k].tag, NULL);
        CHECK(d != NULL);
        memset(d + fields[k].at, 0xFF, fields[k].width); /* the largest value */
        uint8_t *before = state(s, &n);
        if (snes_state_load(s, st, n) != SNES_OK) {
            uint8_t *after = state(s, &n);
            CHECK(!memcmp(before, after, n)); /* refused: unchanged */
            free(after);
        }
        run(s, 10); /* accepted or not: clean under the sanitizer */
        free(st), free(before);
        snes_destroy(s);
    }
}

/* Values in range for their type that would still wedge the machine (final review, 21a Task 18): a multiply with more
 * than 8 steps to go, and an interrupt or access clock in the future. Refused. */
TEST(snes_state_wedging_values_refused) {
    static const struct {
        size_t at, width;
        uint64_t value;
    } cases[] = {
        {offsetof(snes_io_t, m_left), 1, 12}, /* with m_div 0: a multiply has 8 steps */
        {offsetof(snes_io_t, irq_at), 8, ~0ull},
        {offsetof(snes_io_t, nmi_at), 8, ~0ull},
        {offsetof(snes_io_t, last_access), 8, ~0ull},
    };
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        snes_t *s = busy(SNES_MAP_LOROM, SNES_NTSC, 0);
        run(s, 3);
        size_t n;
        uint8_t *st = state(s, &n);
        uint8_t *d = chunk(st, n, "TIME", NULL);
        d[offsetof(snes_io_t, m_div)] = 0;
        memcpy(d + cases[k].at, &cases[k].value, cases[k].width);
        CHECK_EQ(snes_state_load(s, st, n), SNES_ERR_STATE);
        free(st);
        snes_destroy(s);
    }
}

TEST(snes_rewind_steps_back) {
    snes_t *s = busy(SNES_MAP_LOROM, SNES_NTSC, 0), *twin = busy(SNES_MAP_LOROM, SNES_NTSC, 0);
    CHECK_EQ(snes_rewind_step_back(s), 0); /* off */
    CHECK_EQ(snes_rewind_configure(s, 8u * 1024 * 1024, 4), SNES_OK);
    run(s, 8);
    run(twin, 7);
    snes_run_frame(twin); /* a snapshot is taken as a frame ends, its sound not read yet: so is this state */
    size_t size;
    uint8_t *want = state(twin, &size), *got = malloc(size);
    uint64_t at8 = run(twin, 6);
    run(s, 10); /* snapshots after 4, 8, 12, 16; 2 more frames on top */
    CHECK_EQ(snes_rewind_step_back(s), 1); /* to 16 */
    CHECK_EQ(snes_rewind_step_back(s), 1); /* 12 */
    CHECK_EQ(snes_rewind_step_back(s), 1); /* 8 */
    snes_state_save(s, got, size);
    CHECK(!memcmp(want, got, size));
    CHECK_EQ(run(s, 6), at8); /* and on from there exactly as the first time */
    snes_rewind_configure(s, 8u * 1024 * 1024, 4);
    CHECK_EQ(snes_rewind_step_back(s), 0); /* configuring again forgets the history */
    run(s, 9);
    snes_reset(s); /* so does a reset */
    CHECK_EQ(snes_rewind_step_back(s), 0);
    run(s, 9);
    CHECK_EQ(snes_state_load(s, want, size), SNES_OK); /* and a loaded state */
    CHECK_EQ(snes_rewind_step_back(s), 0);
    CHECK_EQ(snes_rewind_configure(s, 0, 4), SNES_OK); /* off again */
    run(s, 9);
    CHECK_EQ(snes_rewind_step_back(s), 0);
    free(want), free(got);
    snes_destroy(s), snes_destroy(twin);
}

TEST(snes_pal_end_to_end) {
    snes_t *s = machine(SNES_MAP_LOROM, SNES_PAL, 0x00, 0x00, 0);
    CHECK(snes_fps(s) > 50.0069 && snes_fps(s) < 50.0071);
    snes_run_frame(s);
    uint64_t c0 = snes_debug_clock(s);
    int maxv = 0;
    while (snes_debug_frames(s) < 2) {
        snes_debug_step(s);
        int v, h;
        snes_debug_pos(s, &v, &h);
        if (v > maxv) maxv = v;
    }
    CHECK_EQ(maxv, 311); /* 312 lines */
    snes_run_frame(s);
    snes_run_frame(s);
    CHECK_EQ(snes_debug_clock(s) - c0, 3 * 425568ull); /* from frame 0's VBlank to frame 3's: 312 x 1,364 each */
    CHECK_EQ(snes_debug_read(s, 0x213F) & 0x10, 0x10);
    int16_t buf[4096 * 2];
    while (snes_audio_read(s, buf, 4096)) {}
    size_t total = 0;
    for (int f = 0; f < 60; f++) {
        snes_run_frame(s);
        total += snes_audio_read(s, buf, 4096);
    }
    double want = 32768 / 50.0070 * 60;
    CHECK(total + 2 >= want && total <= want + 2);
    snes_destroy(s);
}
