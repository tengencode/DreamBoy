/* NES save states and rewind (spec §5.6's timing rule, §5.7; Review Focus 3 of the 19a plan). */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

/* A program that keeps the whole machine busy: all five sound channels, the picture chip with an NMI and a sprite DMA
 * every frame, the scroll and the PRG-RAM changing all the time, and for MMC1 / MMC3 bank switches (and MMC3's line
 * counter with its IRQ). It sits in the last 8 KiB ($E000), which every one of these boards keeps fixed there. */
static const uint8_t SETUP[] = {
    0x78, 0xA2, 0x00,             /* SEI; LDX #0 */
    0xA9, 0x4F, 0x8D, 0x10, 0x40, /* DMC: looping, the fastest rate */
    0xA9, 0x00, 0x8D, 0x12, 0x40, /* from $C000 */
    0xA9, 0x04, 0x8D, 0x13, 0x40, /* 65 bytes */
    0xA9, 0xBF, 0x8D, 0x00, 0x40, /* pulse 1: duty 2, constant volume 15 */
    0xA9, 0x81, 0x8D, 0x08, 0x40, /* triangle */
    0xA9, 0x3F, 0x8D, 0x0C, 0x40, /* noise */
    0xA9, 0x05, 0x8D, 0x0E, 0x40,
    0xA9, 0x1F, 0x8D, 0x15, 0x40, /* every channel on */
    0xA9, 0x08, 0x8D, 0x03, 0x40, 0x8D, 0x0B, 0x40, 0x8D, 0x0F, 0x40, /* the lengths */
    0xA9, 0x88, 0x8D, 0x00, 0x20, /* NMI on; sprites from $1000 */
    0xA9, 0x1E, 0x8D, 0x01, 0x20, /* background and sprites on */
};
static const uint8_t MMC3_SETUP[] = {0xA9, 0x10, 0x8D, 0x00, 0xC0, 0x8D, 0x01, 0xC0, 0x8D, 0x01, 0xE0, 0x58}; /* IRQ; CLI */
static const uint8_t LOOP[] = {
    0xE8,                         /* loop: INX */
    0x8E, 0x05, 0x20, 0x8E, 0x05, 0x20, /* the scroll */
    0x8E, 0x00, 0x60, 0xEE, 0x01, 0x60, /* PRG-RAM */
    0x8E, 0x02, 0x40, 0x8E, 0x0A, 0x40, /* pitches */
    0x8A, 0x9D, 0x00, 0x02,       /* TXA; STA $0200,X: the sprites */
};
static const uint8_t MMC1_LOOP[] = {0x8E, 0x00, 0xE0};                               /* STX $E000: the PRG register */
static const uint8_t MMC3_LOOP[] = {0x8E, 0x00, 0x80, 0x8E, 0x01, 0x80, 0x8E, 0x00, 0xA0}; /* banks, mirroring */
static const uint8_t NMI[] = {0xEE, 0x00, 0x03, 0xA9, 0x02, 0x8D, 0x14, 0x40, 0x40};    /* INC $0300; OAM DMA; RTI */
static const uint8_t IRQ[] = {0x8D, 0x00, 0xE0, 0x8D, 0x01, 0xE0, 0x40};               /* acknowledge; RTI */

static uint8_t *busy_rom(int mapper, size_t *len) {
    size_t prg_kib = mapper ? 128 : 32;
    uint8_t *rom = nestu_rom(prg_kib, mapper ? 128 : 0, mapper, 0x02, len); /* battery; NROM with CHR-RAM */
    uint8_t *last = rom + 16 + prg_kib * 1024 - 0x2000; /* $E000 */
    size_t k = 0;
#define PUT(a) (memcpy(last + k, a, sizeof a), k += sizeof a)
    PUT(SETUP);
    if (mapper == 4) PUT(MMC3_SETUP);
    size_t loop = k;
    PUT(LOOP);
    if (mapper == 1) PUT(MMC1_LOOP);
    if (mapper == 4) PUT(MMC3_LOOP);
#undef PUT
    last[k] = 0x4C, last[k + 1] = (uint8_t)loop, last[k + 2] = 0xE0; /* JMP loop */
    memcpy(last + 0x1000, NMI, sizeof NMI);                         /* $F000 */
    memcpy(last + 0x1100, IRQ, sizeof IRQ);                         /* $F100 */
    last[0x1FFA] = 0x00, last[0x1FFB] = 0xF0;
    last[0x1FFC] = 0x00, last[0x1FFD] = 0xE0;
    last[0x1FFE] = 0x00, last[0x1FFF] = 0xF1;
    return rom;
}

static nes_t *busy(int mapper, nes_timing_t timing) {
    size_t len;
    uint8_t *rom = busy_rom(mapper, &len);
    nes_t *n = nes_create();
    nes_set_timing(n, timing);
    CHECK_EQ(nes_load_rom(n, rom, len), NES_OK);
    free(rom);
    return n;
}

static uint64_t hash(uint64_t h, const void *data, size_t n) {
    const uint8_t *p = data;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

/* Runs n frames; a fingerprint of every picture and every sample. */
static uint64_t run(nes_t *m, int n) {
    uint64_t h = 0xCBF29CE484222325ull;
    int16_t sound[1024 * 2];
    for (int f = 0; f < n; f++) {
        nes_run_frame(m);
        h = hash(h, nes_framebuffer(m), NES_WIDTH * NES_HEIGHT * 2);
        size_t got;
        while ((got = nes_audio_read(m, sound, 1024)) > 0) h = hash(h, sound, got * 4);
    }
    return h;
}

static const int mappers[] = {0, 1, 4};

TEST(nes_state_round_trip) {
    for (int t = 0; t < 2; t++) {
        for (size_t k = 0; k < 3; k++) {
            nes_t *a = busy(mappers[k], (nes_timing_t)t), *b = busy(mappers[k], (nes_timing_t)t);
            run(a, 37);
            CHECK(nes_debug_peek(a, 0x0300) > 30); /* the NMI ran */
            size_t size = nes_state_size(a);
            CHECK(size > 0x2000 && size == nes_state_size(b));
            uint8_t *state = malloc(size), *again = malloc(size);
            CHECK_EQ(nes_state_save(a, state, size - 1), 0);
            CHECK_EQ(nes_state_save(a, state, size), size);
            CHECK_EQ(nes_state_load(b, state, size), NES_OK); /* into a machine that never ran */
            CHECK_EQ(nes_state_save(b, again, size), size);
            CHECK(!memcmp(state, again, size));
            CHECK_EQ(run(a, 30), run(b, 30)); /* and both go on exactly alike */
            CHECK_EQ(nes_debug_cycles(a), nes_debug_cycles(b));
            CHECK_EQ(nes_debug_peek(a, 0x8000), nes_debug_peek(b, 0x8000)); /* the same banks */
            free(state);
            free(again);
            nes_destroy(a);
            nes_destroy(b);
        }
    }
}

/* Review Focus 3: anything that is not this build's state of this ROM and TV system is refused and changes nothing. */
TEST(nes_state_refuses) {
    nes_t *a = busy(4, NES_NTSC), *twin = busy(4, NES_NTSC);
    run(a, 20);
    run(twin, 20);
    size_t size = nes_state_size(a);
    uint8_t *state = malloc(size), *bad = malloc(size + 16);
    nes_state_save(a, state, size);
    run(a, 5);
    run(twin, 5);

    static const size_t flips[] = {0, 4, 8, 12, 16, 20, 28}; /* magic, version, CRC, timing, count, 1st tag, length */
    for (size_t i = 0; i < sizeof flips / sizeof flips[0]; i++) {
        memcpy(bad, state, size);
        bad[flips[i]] ^= 1;
        CHECK_EQ(nes_state_load(a, bad, size), NES_ERR_STATE);
    }
    memcpy(bad, state, size);
    memcpy(bad, "GBCS", 4); /* a Game Boy state's magic */
    CHECK_EQ(nes_state_load(a, bad, size), NES_ERR_STATE);
    CHECK_EQ(nes_state_load(a, state, size - 1), NES_ERR_STATE);
    CHECK_EQ(nes_state_load(a, bad, size + 16), NES_ERR_STATE);
    CHECK_EQ(nes_state_load(a, state, 0), NES_ERR_STATE);
    CHECK_EQ(nes_state_load(a, NULL, size), NES_ERR_STATE);
    size_t at = 20; /* truncated at every chunk boundary, and every chunk's length one more */
    int chunks = 0;
    while (at < size) {
        CHECK_EQ(nes_state_load(a, state, at), NES_ERR_STATE);
        uint32_t len;
        memcpy(&len, state + at + 8, 4);
        memcpy(bad, state, size);
        uint32_t more = len + 1;
        memcpy(bad + at + 8, &more, 4);
        CHECK_EQ(nes_state_load(a, bad, size), NES_ERR_STATE);
        CHECK_EQ(nes_state_load(a, bad, size + 1), NES_ERR_STATE);
        at += 12 + len;
        chunks++;
    }
    CHECK_EQ(at, size);
    CHECK(chunks >= 8);
    CHECK_EQ(run(a, 10), run(twin, 10)); /* untouched by all of that */

    nes_t *other = busy(1, NES_NTSC); /* another ROM */
    CHECK_EQ(nes_state_load(other, state, size), NES_ERR_STATE);
    nes_destroy(other);
    nes_t *pal = busy(4, NES_PAL), *pal_twin = busy(4, NES_PAL); /* the same ROM on the other TV system */
    run(pal, 3);
    run(pal_twin, 3);
    CHECK_EQ(nes_state_size(pal), size);
    CHECK_EQ(nes_state_load(pal, state, size), NES_ERR_STATE);
    nes_state_save(pal, bad, size);
    CHECK_EQ(nes_state_load(twin, bad, size), NES_ERR_STATE);
    CHECK_EQ(run(pal, 2), run(pal_twin, 2));
    CHECK_EQ(run(a, 2), run(twin, 2));
    nes_destroy(pal);
    nes_destroy(pal_twin);
    free(state);
    free(bad);
    nes_destroy(a);
    nes_destroy(twin);
}

/* Finds a chunk by its tag; returns the offset of its bytes. */
static size_t chunk_at(const uint8_t *state, size_t size, const char *tag) {
    size_t at = 20;
    while (at < size) {
        uint32_t len;
        memcpy(&len, state + at + 8, 4);
        if (!memcmp(state + at, tag, 4)) return at + 12;
        at += 12 + len;
    }
    return 0;
}

/* Loads `bad`; if it loads, 10 frames must run clean (the sanitizer watches) and end in about 10 frames' cycles.
 * Then the good state goes back. */
static int try_load(nes_t *n, const uint8_t *bad, const uint8_t *good, size_t size) {
    int loaded = nes_state_load(n, bad, size) == NES_OK;
    if (loaded) {
        uint64_t c = nes_debug_cycles(n);
        run(n, 10);
        CHECK(nes_debug_cycles(n) - c <= 11u * 33248);
    }
    CHECK_EQ(nes_state_load(n, good, size), NES_OK);
    return loaded;
}

/* A state file may come from anywhere: every chunk filled with 0x00 and 0xFF, and the values that index memory, shift
 * by a count or keep a loop going set to their largest - refused, or masked and run safely. */
TEST(nes_state_bad_values_safe) {
    for (size_t k = 0; k < 3; k++) {
        nes_t *n = busy(mappers[k], NES_NTSC);
        run(n, 20);
        size_t size = nes_state_size(n);
        uint8_t *state = malloc(size), *bad = malloc(size);
        nes_state_save(n, state, size);
        int loaded = 0;
        for (size_t at = 20; at < size;) {
            uint32_t len;
            memcpy(&len, state + at + 8, 4);
            for (int fill = 0; fill < 2; fill++) {
                memcpy(bad, state, size);
                memset(bad + at + 12, fill ? 0xFF : 0x00, len);
                loaded += try_load(n, bad, state, size);
            }
            at += 12 + len;
        }
        CHECK(loaded > 0);
        size_t cpu = chunk_at(state, size, "CPU "), ppu = chunk_at(state, size, "PPU "),
               apu = chunk_at(state, size, "APU "), mapr = chunk_at(state, size, "MAPR");
        CHECK(cpu && ppu && apu && mapr);
        /* Each field alone at 0xFF...: refused (0), or it loads and runs clean (1) - a value that only moves an
         * address on (the DMC's, the chip's bus), wraps (the bank registers), or counts down. The sanitizer only
         * prints what it finds, so each field's outcome is pinned too. */
        const struct {
            size_t at, size;
            int loads;
        } fields[] = {
            {ppu + offsetof(nes_ppu_t, v), 2, 0}, {ppu + offsetof(nes_ppu_t, t), 2, 0},
            {ppu + offsetof(nes_ppu_t, x), 1, 0}, {ppu + offsetof(nes_ppu_t, line), 2, 0},
            {ppu + offsetof(nes_ppu_t, dot), 2, 0}, {ppu + offsetof(nes_ppu_t, oam2_i), 1, 0},
            {ppu + offsetof(nes_ppu_t, eval), 1, 0}, {ppu + offsetof(nes_ppu_t, copy), 1, 0},
            {ppu + offsetof(nes_ppu_t, spr_count), 1, 0}, {ppu + offsetof(nes_ppu_t, w), 1, 0},
            {ppu + offsetof(nes_ppu_t, oam_addr), 1, 1}, {ppu + offsetof(nes_ppu_t, bus), 2, 1},
            {apu + offsetof(nes_apu_t, read), 4, 0}, {apu + offsetof(nes_apu_t, count), 4, 0},
            {apu + offsetof(nes_apu_t, fc), 2, 0}, {apu + offsetof(nes_apu_t, fc_delay), 1, 0},
            {apu + offsetof(nes_apu_t, dmc_level), 1, 0}, {apu + offsetof(nes_apu_t, dmc_bits), 1, 0},
            {apu + offsetof(nes_apu_t, box_n), 4, 0}, {apu + offsetof(nes_apu_t, box_acc), 4, 0},
            {apu + offsetof(nes_apu_t, ch[0].step), 1, 0}, {apu + offsetof(nes_apu_t, ch[0].duty), 1, 0},
            {apu + offsetof(nes_apu_t, ch[2].step), 1, 0}, {apu + offsetof(nes_apu_t, ch[3].period), 2, 0},
            {apu + offsetof(nes_apu_t, ch[0].period), 2, 0}, {apu + offsetof(nes_apu_t, ch[1].env_vol), 1, 0},
            {apu + offsetof(nes_apu_t, ch[1].env_decay), 1, 0}, {apu + offsetof(nes_apu_t, dmc_full), 1, 0},
            {apu + offsetof(nes_apu_t, dmc_addr), 2, 1}, {apu + offsetof(nes_apu_t, dmc_left), 2, 1},
            {apu + offsetof(nes_apu_t, dmc_timer), 2, 1},
            {mapr + offsetof(nes_mapper_t, shift_n), 1, 0}, {mapr + offsetof(nes_mapper_t, reg), 4, 1},
            {mapr + offsetof(nes_mapper_t, bank), 8, 1}, {mapr + offsetof(nes_mapper_t, latch), 1, 1},
            {mapr + offsetof(nes_mapper_t, counter), 1, 1},
            {cpu + offsetof(nes_cpu_t, irq), 1, 0}, {cpu + offsetof(nes_cpu_t, jammed), 1, 0},
        };
        for (size_t f = 0; f < sizeof fields / sizeof fields[0]; f++) {
            memcpy(bad, state, size);
            memset(bad + fields[f].at, 0xFF, fields[f].size);
            if (try_load(n, bad, state, size) != fields[f].loads) {
                fprintf(stderr, "  mapper %d, field %zu: %s\n", mappers[k], f, fields[f].loads ? "refused" : "loaded");
                test_fail();
            }
        }
        /* The sprite evaluation's step, copy count and secondary-OAM index must agree, or the copy writes past
         * oam2 (inside struct nes: the address sanitizer cannot see it): legal one by one, refused together. */
        static const uint8_t evals[][3] = {{EVAL_COPY, 0, 1}, {EVAL_COPY, 3, 31}, {EVAL_COPY, 2, 31}, {EVAL_Y, 0, 30},
                                           {EVAL_Y, 0, 32}, {EVAL_FULL_COPY, 0, 32}};
        for (size_t e = 0; e < sizeof evals / sizeof evals[0]; e++) {
            memcpy(bad, state, size);
            bad[ppu + offsetof(nes_ppu_t, eval)] = evals[e][0];
            bad[ppu + offsetof(nes_ppu_t, copy)] = evals[e][1];
            bad[ppu + offsetof(nes_ppu_t, oam2_i)] = evals[e][2];
            CHECK_EQ(try_load(n, bad, state, size), 0);
        }
        static const uint8_t legal[][3] = {{EVAL_COPY, 3, 29}, {EVAL_COPY, 1, 31}, {EVAL_Y, 0, 28}, {EVAL_FULL, 0, 32},
                                           {EVAL_FULL_COPY, 3, 32}, {EVAL_DONE, 0, 32}};
        for (size_t e = 0; e < sizeof legal / sizeof legal[0]; e++) {
            memcpy(bad, state, size);
            bad[ppu + offsetof(nes_ppu_t, eval)] = legal[e][0];
            bad[ppu + offsetof(nes_ppu_t, copy)] = legal[e][1];
            bad[ppu + offsetof(nes_ppu_t, oam2_i)] = legal[e][2];
            CHECK_EQ(try_load(n, bad, state, size), 1);
        }
        /* The filters' floats: not a number, or far beyond what sound makes, are refused. */
        static const float floats[] = {NAN, INFINITY, -1e30f};
        for (size_t i = 0; i < 3; i++) {
            memcpy(bad, state, size);
            memcpy(bad + apu + offsetof(nes_apu_t, lp), &floats[i], 4);
            CHECK_EQ(try_load(n, bad, state, size), 0);
        }
        run(n, 2);
        free(state);
        free(bad);
        nes_destroy(n);
    }
}

TEST(nes_rewind_steps_back) {
    nes_t *n = busy(4, NES_NTSC), *twin = busy(4, NES_NTSC);
    CHECK_EQ(nes_rewind_step_back(n), 0); /* off */
    CHECK_EQ(nes_rewind_configure(n, 4u * 1024 * 1024, 4), NES_OK);
    run(n, 8);
    run(twin, 7);
    nes_run_frame(twin); /* a snapshot is taken as a frame ends, its sound not read yet: so is this state */
    size_t size = nes_state_size(twin);
    uint8_t *want = malloc(size), *got = malloc(size);
    nes_state_save(twin, want, size); /* the machine after 8 frames */
    uint64_t at8 = run(twin, 6);
    run(n, 10); /* snapshots after 4, 8, 12, 16; 2 more frames on top */
    CHECK_EQ(nes_rewind_step_back(n), 1); /* to 16 */
    CHECK_EQ(nes_rewind_step_back(n), 1); /* 12 */
    CHECK_EQ(nes_rewind_step_back(n), 1); /* 8 */
    nes_state_save(n, got, size);
    CHECK(!memcmp(want, got, size));
    CHECK_EQ(run(n, 6), at8); /* and on from there exactly as the first time */
    nes_rewind_configure(n, 4u * 1024 * 1024, 4);
    CHECK_EQ(nes_rewind_step_back(n), 0); /* configuring again forgets the history */
    run(n, 9);
    nes_reset(n); /* so does a reset */
    CHECK_EQ(nes_rewind_step_back(n), 0);
    run(n, 9);
    nes_state_load(n, want, size); /* and a loaded state */
    CHECK_EQ(nes_rewind_step_back(n), 0);
    CHECK_EQ(nes_rewind_configure(n, 0, 4), NES_OK); /* off again */
    run(n, 9);
    CHECK_EQ(nes_rewind_step_back(n), 0);
    free(want);
    free(got);
    nes_destroy(n);
    nes_destroy(twin);
}

/* Loading another ROM changes the state's size (its RAM): rewind keeps working with the new one. */
TEST(nes_rewind_survives_a_new_rom) {
    nes_t *n = busy(0, NES_NTSC); /* 8 KiB of CHR-RAM */
    nes_rewind_configure(n, 4u * 1024 * 1024, 2);
    run(n, 6);
    size_t len, before = nes_state_size(n);
    uint8_t *rom = busy_rom(4, &len); /* CHR-ROM: a smaller state */
    CHECK_EQ(nes_load_rom(n, rom, len), NES_OK);
    free(rom);
    CHECK(nes_state_size(n) < before);
    CHECK_EQ(nes_rewind_step_back(n), 0);
    run(n, 6);
    CHECK_EQ(nes_rewind_step_back(n), 1);
    nes_destroy(n);
}
