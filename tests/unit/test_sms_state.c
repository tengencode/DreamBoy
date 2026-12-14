/* Master System, Game Gear and SG-1000 save states, rewind and the save file (spec §5.5-§5.7; Review Focus 3 of the
 * 20a plan). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

enum { SEGA, CODEMASTERS, KOREAN, PLAIN };

/* A program that keeps the whole machine busy: the frame and line interrupts, the scroll, VRAM and CRAM writes, every
 * sound channel, the system RAM, the cartridge RAM (Sega) or the SG-1000's work RAM, and bank switches through the
 * cartridge's mapper. It runs from $0100 (slot 0, which no mapper here moves). */
static uint8_t *busy_rom(int mapper, size_t *len) {
    uint8_t *rom = smstu_rom(mapper == PLAIN ? 32 : 64, len);
    static const uint8_t start[] = {0xF3, 0xED, 0x56, 0x31, 0xF0, 0xDF, 0xC3, 0x00, 0x01}; /* DI; IM 1; LD SP; JP */
    memcpy(rom, start, sizeof start);
    static const uint8_t irq[] = {0xF5, 0xDB, 0xBF, 0xF1, 0xFB, 0xED, 0x4D}; /* PUSH AF; IN A,($BF); POP AF; EI; RETI */
    memcpy(rom + 0x38, irq, sizeof irq);
    rom[0x66] = 0xED, rom[0x67] = 0x45; /* RETN */
    uint8_t *p = rom + 0x100;
#define OUT(port, v) (*p++ = 0x3E, *p++ = (v), *p++ = 0xD3, *p++ = (port))
    OUT(0xBF, 0x14), OUT(0xBF, 0x80); /* mode 4, the line interrupt */
    OUT(0xBF, 0x60), OUT(0xBF, 0x81); /* the display, the frame interrupt */
    OUT(0xBF, 20), OUT(0xBF, 0x8A);   /* every 21 lines */
    OUT(0xBF, 0xFF), OUT(0xBF, 0x82);
    OUT(0x7F, 0x90), OUT(0x7F, 0xB4), OUT(0x7F, 0xD8), OUT(0x7F, 0xF2), OUT(0x7F, 0xE5);
    if (mapper == SEGA) *p++ = 0x3E, *p++ = 0x08, *p++ = 0x32, *p++ = 0xFC, *p++ = 0xFF; /* the cartridge RAM on */
    if (mapper == KOREAN) *p++ = 0xAF, *p++ = 0x32, *p++ = 0x00, *p++ = 0xA0;            /* XOR A; LD ($A000),A */
    *p++ = 0xFB; /* EI */
    uint8_t *loop = p;
    *p++ = 0x04, *p++ = 0x78;                         /* INC B; LD A,B */
    *p++ = 0xD3, *p++ = 0xBF, *p++ = 0x3E, *p++ = 0x88, *p++ = 0xD3, *p++ = 0xBF; /* the scroll */
    *p++ = 0x78, *p++ = 0xD3, *p++ = 0xBF, *p++ = 0x3E, *p++ = 0x7A, *p++ = 0xD3, *p++ = 0xBF; /* VRAM $3Axx */
    *p++ = 0x78, *p++ = 0xD3, *p++ = 0xBE;
    *p++ = 0x78, *p++ = 0xE6, *p++ = 0x1F, *p++ = 0xD3, *p++ = 0xBF, *p++ = 0x3E, *p++ = 0xC0, *p++ = 0xD3, *p++ = 0xBF;
    *p++ = 0x78, *p++ = 0xD3, *p++ = 0xBE;            /* CRAM */
    *p++ = 0x78, *p++ = 0xE6, *p++ = 0x0F, *p++ = 0xF6, *p++ = 0x80, *p++ = 0xD3, *p++ = 0x7F; /* tone 0's period */
    *p++ = 0x78, *p++ = 0xE6, *p++ = 0x3F, *p++ = 0xD3, *p++ = 0x7F;
    *p++ = 0x78, *p++ = 0x32, *p++ = 0x00, *p++ = 0xC2; /* LD ($C200),A */
    if (mapper != CODEMASTERS && mapper != KOREAN) *p++ = 0x78, *p++ = 0x32, *p++ = 0x00, *p++ = 0x80; /* ($8000) */
    *p++ = 0x78, *p++ = 0xE6, *p++ = 0x03;            /* the bank: B & 3 */
    if (mapper == SEGA) *p++ = 0x32, *p++ = 0xFE, *p++ = 0xFF;        /* slot 1 */
    if (mapper == CODEMASTERS) *p++ = 0x32, *p++ = 0x00, *p++ = 0x40; /* slot 1 */
    if (mapper == KOREAN) *p++ = 0x32, *p++ = 0x00, *p++ = 0xA0;      /* slot 2 */
    *p++ = 0x3A, *p++ = 0x00, *p++ = 0x60;            /* LD A,($6000): slot 1's bank number */
    *p++ = 0x32, *p++ = 0x01, *p++ = 0xC2;
    *p++ = 0x18, *p = (uint8_t)(loop - (p + 1));      /* JR loop */
#undef OUT
    if (mapper == CODEMASTERS) { /* the Codemasters header */
        rom[0x7FE6] = 0x34, rom[0x7FE7] = 0x12, rom[0x7FE8] = 0xCC, rom[0x7FE9] = 0xED;
    }
    return rom;
}

static sms_t *busy(sms_console_t c, int mapper, sms_tv_t tv) {
    size_t len;
    uint8_t *rom = busy_rom(mapper, &len);
    sms_t *s = sms_create(c);
    sms_set_tv(s, tv);
    CHECK_EQ(sms_load_rom(s, rom, len), SMS_OK);
    free(rom);
    return s;
}

static uint64_t hash(uint64_t h, const void *data, size_t n) {
    const uint8_t *p = data;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

/* Runs n frames; a fingerprint of every picture and every sample. */
static uint64_t run(sms_t *s, int n) {
    uint64_t h = 0xCBF29CE484222325ull;
    int16_t sound[1024 * 2];
    for (int f = 0; f < n; f++) {
        sms_run_frame(s);
        h = hash(h, sms_framebuffer(s), (size_t)sms_width(s) * sms_height(s) * 2);
        size_t got;
        while ((got = sms_audio_read(s, sound, 1024)) > 0) h = hash(h, sound, got * 4);
    }
    return h;
}

static const struct {
    sms_console_t console;
    int mapper;
    sms_tv_t tv;
} kinds[] = {{SMS_CONSOLE_SMS, SEGA, SMS_NTSC},        {SMS_CONSOLE_SMS, SEGA, SMS_PAL},
             {SMS_CONSOLE_SMS, CODEMASTERS, SMS_NTSC}, {SMS_CONSOLE_SMS, KOREAN, SMS_NTSC},
             {SMS_CONSOLE_GG, SEGA, SMS_NTSC},         {SMS_CONSOLE_SG, PLAIN, SMS_NTSC}};
#define KINDS (sizeof kinds / sizeof kinds[0])

TEST(sms_state_round_trip) {
    for (size_t k = 0; k < KINDS; k++) {
        sms_t *a = busy(kinds[k].console, kinds[k].mapper, kinds[k].tv);
        sms_t *b = busy(kinds[k].console, kinds[k].mapper, kinds[k].tv);
        run(a, 37);
        CHECK(sms_debug_peek(a, 0xC200) != 0); /* the loop ran */
        if (kinds[k].mapper == CODEMASTERS) CHECK_EQ(sms_debug_mapper(a), SMS_MAPPER_CODEMASTERS);
        if (kinds[k].mapper == KOREAN) CHECK_EQ(sms_debug_mapper(a), SMS_MAPPER_KOREAN);
        size_t size = sms_state_size(a);
        CHECK(size > 0x4000 && size == sms_state_size(b));
        uint8_t *state = malloc(size), *again = malloc(size);
        CHECK_EQ(sms_state_save(a, state, size - 1), 0);
        CHECK_EQ(sms_state_save(a, state, size), size);
        CHECK_EQ(sms_state_load(b, state, size), SMS_OK); /* into a machine that ran only its power-on */
        CHECK_EQ(sms_state_save(b, again, size), size);
        CHECK(!memcmp(state, again, size));
        CHECK_EQ(run(a, 30), run(b, 30)); /* and both go on exactly alike */
        CHECK_EQ(sms_debug_cycles(a), sms_debug_cycles(b));
        CHECK_EQ(sms_debug_peek(a, 0x6000), sms_debug_peek(b, 0x6000)); /* the same banks */
        CHECK_EQ(sms_debug_peek(a, 0xA000), sms_debug_peek(b, 0xA000));
        free(state);
        free(again);
        sms_destroy(a);
        sms_destroy(b);
    }
}

/* Review Focus 3: anything that is not this build's state of this console, ROM, TV system and region is refused and
 * changes nothing. */
TEST(sms_state_refuses) {
    sms_t *a = busy(SMS_CONSOLE_SMS, SEGA, SMS_NTSC), *twin = busy(SMS_CONSOLE_SMS, SEGA, SMS_NTSC);
    run(a, 20);
    run(twin, 20);
    size_t size = sms_state_size(a);
    uint8_t *state = malloc(size), *bad = malloc(size + 16);
    sms_state_save(a, state, size);
    run(a, 5);
    run(twin, 5);

    /* magic, version, console, CRC, TV system, region, count, the first tag, its length */
    static const size_t flips[] = {0, 4, 8, 12, 16, 20, 24, 28, 36};
    for (size_t i = 0; i < sizeof flips / sizeof flips[0]; i++) {
        memcpy(bad, state, size);
        bad[flips[i]] ^= 1;
        CHECK_EQ(sms_state_load(a, bad, size), SMS_ERR_STATE);
    }
    memcpy(bad, state, size);
    memcpy(bad, "NESS", 4); /* an NES state's magic */
    CHECK_EQ(sms_state_load(a, bad, size), SMS_ERR_STATE);
    CHECK_EQ(sms_state_load(a, state, size - 1), SMS_ERR_STATE);
    CHECK_EQ(sms_state_load(a, bad, size + 16), SMS_ERR_STATE);
    CHECK_EQ(sms_state_load(a, state, 0), SMS_ERR_STATE);
    CHECK_EQ(sms_state_load(a, NULL, size), SMS_ERR_STATE);
    size_t at = 28; /* truncated at every chunk boundary, and every chunk's length one more */
    int chunks = 0;
    while (at < size) {
        CHECK_EQ(sms_state_load(a, state, at), SMS_ERR_STATE);
        uint32_t len;
        memcpy(&len, state + at + 8, 4);
        memcpy(bad, state, size);
        uint32_t more = len + 1;
        memcpy(bad + at + 8, &more, 4);
        CHECK_EQ(sms_state_load(a, bad, size), SMS_ERR_STATE);
        at += 12 + len;
        chunks++;
    }
    CHECK_EQ(at, size);
    CHECK(chunks >= 7);
    CHECK_EQ(run(a, 10), run(twin, 10)); /* untouched by all of that */

    sms_t *other = busy(SMS_CONSOLE_SMS, CODEMASTERS, SMS_NTSC); /* another ROM */
    CHECK_EQ(sms_state_load(other, state, size), SMS_ERR_STATE);
    sms_destroy(other);
    sms_t *gg = busy(SMS_CONSOLE_GG, SEGA, SMS_NTSC); /* the same ROM on another console of this core */
    CHECK_EQ(sms_state_size(gg), size);
    CHECK_EQ(sms_state_load(gg, state, size), SMS_ERR_STATE);
    sms_destroy(gg);
    sms_t *japan = sms_create(SMS_CONSOLE_SMS); /* the same ROM on a Japanese console */
    sms_set_region(japan, SMS_REGION_JAPAN);
    size_t len;
    uint8_t *rom = busy_rom(SEGA, &len);
    sms_load_rom(japan, rom, len);
    free(rom);
    CHECK_EQ(sms_state_load(japan, state, size), SMS_ERR_STATE);
    sms_destroy(japan);
    sms_t *pal = busy(SMS_CONSOLE_SMS, SEGA, SMS_PAL), *pal_twin = busy(SMS_CONSOLE_SMS, SEGA, SMS_PAL);
    run(pal, 3); /* the same ROM on the other TV system */
    run(pal_twin, 3);
    CHECK_EQ(sms_state_load(pal, state, size), SMS_ERR_STATE);
    sms_state_save(pal, bad, size);
    CHECK_EQ(sms_state_load(twin, bad, size), SMS_ERR_STATE);
    CHECK_EQ(run(pal, 2), run(pal_twin, 2));
    CHECK_EQ(run(a, 2), run(twin, 2));
    sms_destroy(pal);
    sms_destroy(pal_twin);
    free(state);
    free(bad);
    sms_destroy(a);
    sms_destroy(twin);
}

static size_t chunk_at(const uint8_t *state, size_t size, const char *tag) {
    size_t at = 28;
    while (at < size) {
        uint32_t len;
        memcpy(&len, state + at + 8, 4);
        if (!memcmp(state + at, tag, 4)) return at + 12;
        at += 12 + len;
    }
    return 0;
}

/* Loads `bad`; if it loads, 10 frames must run clean (the sanitizer watches) and end in about 10 frames' cycles. Then
 * the good state goes back. */
static int try_load(sms_t *s, const uint8_t *bad, const uint8_t *good, size_t size) {
    int loaded = sms_state_load(s, bad, size) == SMS_OK;
    if (loaded) {
        uint64_t c = sms_debug_cycles(s);
        run(s, 10);
        CHECK(sms_debug_cycles(s) - c <= 11u * 71364);
    }
    CHECK_EQ(sms_state_load(s, good, size), SMS_OK);
    return loaded;
}

/* A state file may come from anywhere: every chunk filled with 0x00 and 0xFF, and the values that index memory or keep
 * a loop going set to their largest - refused, or masked and run safely. */
TEST(sms_state_bad_values_safe) {
    for (size_t k = 0; k < KINDS; k++) {
        sms_t *s = busy(kinds[k].console, kinds[k].mapper, kinds[k].tv);
        run(s, 20);
        size_t size = sms_state_size(s);
        uint8_t *state = malloc(size), *bad = malloc(size);
        sms_state_save(s, state, size);
        int loaded = 0;
        for (size_t at = 28; at < size;) {
            uint32_t len;
            memcpy(&len, state + at + 8, 4);
            for (int fill = 0; fill < 2; fill++) {
                memcpy(bad, state, size);
                memset(bad + at + 12, fill ? 0xFF : 0x00, len);
                loaded += try_load(s, bad, state, size);
            }
            at += 12 + len;
        }
        CHECK(loaded > 0);
        size_t cpu = chunk_at(state, size, "Z80 "), vdp = chunk_at(state, size, "VDP "),
               psg = chunk_at(state, size, "PSG "), mapr = chunk_at(state, size, "MAPR"),
               misc = chunk_at(state, size, "MISC"), snd = chunk_at(state, size, "SND ");
        CHECK(cpu && vdp && psg && mapr && misc && snd);
        const struct {
            size_t at, size;
            int loads;
        } fields[] = {
            {vdp + offsetof(sms_vdp_t, addr), 2, 0},       {vdp + offsetof(sms_vdp_t, code), 1, 0},
            {vdp + offsetof(sms_vdp_t, line), 2, 0},       {vdp + offsetof(sms_vdp_t, line_start), 8, 0},
            {vdp + offsetof(sms_vdp_t, latch), 1, 0},      {vdp + offsetof(sms_vdp_t, cram_latch), 1, 1},
            {vdp + offsetof(sms_vdp_t, counter), 1, 1},    {vdp + offsetof(sms_vdp_t, reg), 16, 1},
            {vdp + offsetof(sms_vdp_t, status), 1, 1},     {vdp + offsetof(sms_vdp_t, prio), 256, 1},
            {psg + offsetof(sms_psg_t, period), 6, 0},     {psg + offsetof(sms_psg_t, count), 8, 0},
            {psg + offsetof(sms_psg_t, vol), 4, 0},        {psg + offsetof(sms_psg_t, noise), 1, 0},
            {psg + offsetof(sms_psg_t, latch), 1, 0},      {psg + offsetof(sms_psg_t, lfsr), 2, 1},
            {psg + offsetof(sms_psg_t, acc), 4, 0},        {psg + offsetof(sms_psg_t, n), 4, 0},
            {psg + offsetof(sms_psg_t, at), 8, 0},         {psg + offsetof(sms_psg_t, sum_l), 4, 0},
            {mapr + offsetof(sms_mapper_t, type), 4, 0},   {mapr + offsetof(sms_mapper_t, bank), 3, 1},
            {mapr + offsetof(sms_mapper_t, ctrl), 1, 1},   {cpu + offsetof(sms_z80_t, im), 1, 0},
            {cpu + offsetof(sms_z80_t, halted), 1, 0},     {cpu + offsetof(sms_z80_t, sp), 2, 1},
            {cpu + offsetof(sms_z80_t, pc), 2, 1},         {misc + 8, 4, 0} /* save_used */,
            {snd + offsetof(sms_audio_t, head), 4, 0},     {snd + offsetof(sms_audio_t, count), 4, 0},
        };
        for (size_t f = 0; f < sizeof fields / sizeof fields[0]; f++) {
            memcpy(bad, state, size);
            memset(bad + fields[f].at, 0xFF, fields[f].size);
            if (try_load(s, bad, state, size) != fields[f].loads) {
                fprintf(stderr, "  kind %zu, field %zu: %s\n", k, f, fields[f].loads ? "refused" : "loaded");
                test_fail();
            }
        }
        run(s, 2);
        free(state);
        free(bad);
        sms_destroy(s);
    }
}

TEST(sms_rewind_steps_back) {
    sms_t *s = busy(SMS_CONSOLE_SMS, SEGA, SMS_NTSC), *twin = busy(SMS_CONSOLE_SMS, SEGA, SMS_NTSC);
    CHECK_EQ(sms_rewind_step_back(s), 0); /* off */
    CHECK_EQ(sms_rewind_configure(s, 4u * 1024 * 1024, 4), SMS_OK);
    run(s, 8);
    run(twin, 7);
    sms_run_frame(twin); /* a snapshot is taken as a frame ends, its sound not read yet: so is this state */
    size_t size = sms_state_size(twin);
    uint8_t *want = malloc(size), *got = malloc(size);
    sms_state_save(twin, want, size); /* the machine after 8 frames */
    uint64_t at8 = run(twin, 6);
    run(s, 10); /* snapshots after 4, 8, 12, 16; 2 more frames on top */
    CHECK_EQ(sms_rewind_step_back(s), 1); /* to 16 */
    CHECK_EQ(sms_rewind_step_back(s), 1); /* 12 */
    CHECK_EQ(sms_rewind_step_back(s), 1); /* 8 */
    sms_state_save(s, got, size);
    CHECK(!memcmp(want, got, size));
    CHECK_EQ(run(s, 6), at8); /* and on from there exactly as the first time */
    sms_rewind_configure(s, 4u * 1024 * 1024, 4);
    CHECK_EQ(sms_rewind_step_back(s), 0); /* configuring again forgets the history */
    run(s, 9);
    sms_reset(s); /* so does a reset */
    CHECK_EQ(sms_rewind_step_back(s), 0);
    run(s, 9);
    sms_state_load(s, want, size); /* and a loaded state */
    CHECK_EQ(sms_rewind_step_back(s), 0);
    CHECK_EQ(sms_rewind_configure(s, 0, 4), SMS_OK); /* off again */
    run(s, 9);
    CHECK_EQ(sms_rewind_step_back(s), 0);
    free(want);
    free(got);
    sms_destroy(s);
    sms_destroy(twin);
}

/* The cartridge RAM is the save: a reset keeps it, another ROM clears it. */
TEST(sms_save_survives_reset) {
    sms_t *s = busy(SMS_CONSOLE_SMS, SEGA, SMS_NTSC);
    run(s, 5);
    CHECK_EQ(sms_save_size(s), 0x2000);
    uint8_t before[0x2000], after[0x2000];
    CHECK_EQ(sms_save_write(s, before, sizeof before), 0x2000);
    sms_reset(s);
    CHECK_EQ(sms_save_size(s), 0x2000);
    CHECK_EQ(sms_save_write(s, after, sizeof after), 0x2000);
    CHECK(!memcmp(before, after, sizeof before));
    size_t len;
    uint8_t *rom = busy_rom(CODEMASTERS, &len);
    CHECK_EQ(sms_load_rom(s, rom, len), SMS_OK);
    free(rom);
    CHECK_EQ(sms_save_size(s), 0);
    sms_destroy(s);
}

/* Rewind switched on before a game is loaded takes the state size of the game when it loads (final review,
 * 2026-12-14: the ring was made for a 0-byte state and the first snapshot overran it). */
TEST(sms_rewind_before_load) {
    sms_t *s = sms_create(SMS_CONSOLE_SMS);
    CHECK_EQ(sms_rewind_configure(s, 4u * 1024 * 1024, 4), SMS_OK);
    size_t len;
    uint8_t *rom = busy_rom(SEGA, &len);
    CHECK_EQ(sms_load_rom(s, rom, len), SMS_OK);
    free(rom);
    run(s, 9);
    CHECK_EQ(sms_rewind_step_back(s), 1);
    CHECK_EQ(sms_rewind_step_back(s), 1);
    sms_destroy(s);
}

/* The PSG's sample-sum fields from a state file are bounded too: a huge sum would overflow on the next clock. */
TEST(sms_state_psg_sums_bounded) {
    sms_t *s = busy(SMS_CONSOLE_SMS, SEGA, SMS_NTSC);
    run(s, 5);
    size_t size = sms_state_size(s);
    uint8_t *state = malloc(size), *bad = malloc(size);
    sms_state_save(s, state, size);
    size_t psg = chunk_at(state, size, "PSG ");
    static const int32_t sums[] = {0x7FFFFFF0, -0x7FFFFFF0};
    for (int i = 0; i < 2; i++) {
        for (size_t f = 0; f < 2; f++) {
            memcpy(bad, state, size);
            memcpy(bad + psg + (f ? offsetof(sms_psg_t, sum_r) : offsetof(sms_psg_t, sum_l)), &sums[i], 4);
            CHECK_EQ(sms_state_load(s, bad, size), SMS_ERR_STATE);
        }
    }
    free(state);
    free(bad);
    sms_destroy(s);
}
