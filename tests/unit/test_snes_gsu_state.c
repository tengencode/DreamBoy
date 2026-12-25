/* The Super FX in save states, rewind, the save file and cheats (the 21b plan's Task 6; Review Focus 3). */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

enum { GO = 0x20, RAN = 0x08, RON = 0x10 };

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define G(s) snes_debug_gsu(s)

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001B3ull;
    return h;
}

/* Runs n frames: a hash of every picture and all the sound. */
static uint64_t run(snes_t *s, int n) {
    uint64_t h = 0xCBF29CE484222325ull;
    int16_t buf[4096 * 2];
    for (int i = 0; i < n; i++) {
        snes_run_frame(s);
        h = fnv(h, snes_framebuffer(s), SNES_WIDTH * SNES_HEIGHT * 2);
        size_t k = snes_audio_read(s, buf, 4096);
        h = fnv(h, buf, k * 4);
    }
    return fnv(h, s->sram, s->sram_mask + 1);
}

static uint8_t *state(const snes_t *s, size_t *size) {
    *size = snes_state_size(s);
    uint8_t *buf = malloc(*size);
    CHECK_EQ(snes_state_save(s, buf, *size), *size);
    return buf;
}

/* The start of the chunk's bytes in a state, its length in *len; NULL when the state has no such chunk. */
static uint8_t *chunk(uint8_t *st, size_t size, const char *tag, uint32_t *len) {
    size_t at = 20;
    while (at + 12 <= size) {
        uint32_t n;
        memcpy(&n, st + at + 8, 4);
        if (memcmp(st + at, tag, 4) == 0) {
            *len = n;
            return st + at + 12;
        }
        at += 12 + n;
    }
    return NULL;
}

/* A machine whose GSU is in the middle of a drawing loop that never ends: GO set, 21.48 MHz, the code partly in the
 * cache, the pixel cache part full, the ROM buffer just asked for, a branch's delay slot coming up. */
static snes_t *busy(void) {
    snes_t *s = snestu_fx_machine(64, 0x15, 5);
    static const uint8_t code[] = {
        0xA0, 0x01, 0x3D, 0x4E,       /* IBT R0,#1; CMODE */
        0x02,                         /* CACHE */
        0xD5, 0xB5, 0x4E,             /* loop: INC R5; FROM R5; COLOR */
        0x4C,                         /* PLOT */
        0xDE, 0xEF,                   /* INC R14; GETB */
        0xB5, 0x31,                   /* FROM R5; STW (R1) */
        0x25, 0x3E, 0x51,             /* WITH R5; ADD #1 */
        0xD2,                         /* INC R2 */
        0x05, 0xF2, 0xD3,             /* BRA loop; INC R3 (the delay slot) */
    };
    snestu_gsu_code(s, 0x8100, code, sizeof code);
    W(0x3039, 0x01);
    W(0x3038, 0x04);
    W(0x303A, RON | RAN | 0x01);
    W(0x3034, 0x00);
    W(0x301E, 0x00), W(0x301F, 0x81);
    return s;
}

TEST(snes_gsu_state_round_trip) {
    snes_t *a = busy();
    for (int f = 0; f < 3; f++) snes_run_frame(a);
    for (int i = 0; i < 777; i++) snes_debug_step(a); /* the CPU sits in STP: each step is a line event */
    CHECK_EQ(G(a)->sfr & GO, GO);
    CHECK(G(a)->cbr == 0x8100);
    size_t n, n2;
    uint8_t *st = state(a, &n);
    uint32_t len = 0;
    CHECK(chunk(st, n, "GSU ", &len) != NULL);
    CHECK_EQ(len, sizeof(snes_gsu_t));
    /* Into a new machine, saved again: the same bytes; then both run on alike. */
    snes_t *b = snestu_fx_machine(64, 0x15, 5);
    CHECK_EQ(snes_state_load(b, st, n), SNES_OK);
    uint8_t *st2 = state(b, &n2);
    CHECK_EQ(n, n2);
    CHECK(memcmp(st, st2, n) == 0);
    CHECK(memcmp(&a->gsu, &b->gsu, sizeof a->gsu) == 0);
    uint64_t ca = snes_debug_gsu_cycles(a);
    CHECK_EQ(run(a, 30), run(b, 30));
    CHECK(snes_debug_gsu_cycles(a) > ca + 30 * 300000); /* it kept running */
    CHECK_EQ(snes_debug_gsu_cycles(a), snes_debug_gsu_cycles(b));
    CHECK(memcmp(&a->gsu, &b->gsu, sizeof a->gsu) == 0);
    /* The CPU's map follows the loaded GSU: the ROM is the GSU's in b too. */
    CHECK_EQ(snes_debug_read(b, 0x00FFEA), 0x08);
    free(st), free(st2);
    snes_destroy(a), snes_destroy(b);
}

TEST(snes_gsu_state_refuses) {
    snes_t *a = busy(), *s = busy();
    for (int f = 0; f < 2; f++) snes_run_frame(a), snes_run_frame(s);
    snes_run_frame(a);
    size_t n, ns;
    uint8_t *st = state(a, &n), *before = state(s, &ns);
    uint32_t len = 0;
    uint8_t *g = chunk(st, n, "GSU ", &len);
    size_t at = (size_t)(g - st);
#define REFUSED(buf, size) \
    do { \
        CHECK_EQ(snes_state_load(s, (buf), (size)), SNES_ERR_STATE); \
        size_t n3; \
        uint8_t *now = state(s, &n3); \
        CHECK(n3 == ns && memcmp(now, before, ns) == 0); \
        free(now); \
    } while (0)
    REFUSED(st, at);            /* truncated at the chunk's bytes */
    REFUSED(st, at - 12);       /* and at its head */
    REFUSED(st, n - 1);         /* one byte short */
    uint8_t *bad = malloc(n + 1);
    memcpy(bad, st, n), bad[n] = 0;
    REFUSED(bad, n + 1);        /* one byte long */
    memcpy(bad, st, n), bad[at - 8]++;
    REFUSED(bad, n);            /* the chunk's version */
    memcpy(bad, st, n), bad[at - 4]--;
    REFUSED(bad, n);            /* its length */
    memcpy(bad, st, n), bad[at - 12] = 'S', bad[at - 11] = 'A', bad[at - 10] = '1';
    REFUSED(bad, n);            /* its tag */
    /* A plain cartridge's state into the Super FX machine, and the Super FX one into a plain machine. */
    snes_t *plain = snestu_machine(SNES_MAP_LOROM, 64, 0x02, 0x05);
    snes_run_frame(plain);
    size_t np;
    uint8_t *sp = state(plain, &np);
    CHECK(chunk(sp, np, "GSU ", &len) == NULL); /* no chunk without the chip */
    REFUSED(sp, np);
    CHECK_EQ(snes_state_load(plain, st, n), SNES_ERR_STATE);
#undef REFUSED
    CHECK_EQ(snes_state_load(s, st, n), SNES_OK); /* the good one still loads */
    free(st), free(before), free(bad), free(sp);
    snes_destroy(a), snes_destroy(s), snes_destroy(plain);
}

/* Review Focus 3: the chunk's fields at their largest. Each is refused with the machine unchanged, or loads and
 * runs 10 frames (the sanitizer build is the judge). */
TEST(snes_gsu_state_bad_values_safe) {
    snes_t *a = busy();
    for (int f = 0; f < 3; f++) snes_run_frame(a);
    size_t n;
    uint8_t *st = state(a, &n), *bad = malloc(n);
    uint32_t len = 0;
    size_t at = (size_t)(chunk(st, n, "GSU ", &len) - st);
#define AT(field) offsetof(snes_gsu_t, field), sizeof(((snes_gsu_t *)0)->field)
    static const struct {
        size_t off, size;
        bool must_refuse;
    } f[] = {
        {AT(sreg), true},      {AT(dreg), true},     {AT(r.rambr), true}, {AT(r.scmr), true},  {AT(r.por), true},
        {AT(r.clsr), true},    {AT(r.cfgr), true},   {AT(r.cbr), true},   {AT(r.sfr), true},   {AT(r.vcr), true},
        {AT(px_x), true},      {AT(clock), true},    {AT(irq_at), true},  {AT(rom_ready), true}, {AT(ram_ready), true},
        {AT(r.pbr), false},    {AT(r.rombr), false}, {AT(r.scbr), false}, {AT(r.colr), false}, {AT(px_flags), false},
        {AT(px_y), false},     {AT(pipe), false},    {AT(latch), false},  {AT(rom_buf), false}, {AT(ram_addr), false},
        {AT(cycles), false},   {AT(r.r), false},     {AT(cache_valid), false}, {AT(cache), false}, {AT(px), false},
    };
#undef AT
    int refused = 0, loaded = 0;
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) {
        snes_t *s = busy();
        snes_run_frame(s);
        size_t ns, n3;
        uint8_t *before = state(s, &ns);
        memcpy(bad, st, n);
        memset(bad + at + f[i].off, 0xFF, f[i].size);
        if (snes_state_load(s, bad, n) != SNES_OK) {
            uint8_t *now = state(s, &n3);
            CHECK(n3 == ns && memcmp(now, before, ns) == 0);
            free(now);
            refused++;
        } else {
            CHECK(!f[i].must_refuse);
            loaded++;
        }
        uint64_t f0 = s->io.frames;
        for (int k = 0; k < 10; k++) snes_run_frame(s);
        CHECK_EQ(s->io.frames - f0, 10);
        free(before);
        snes_destroy(s);
    }
    CHECK_EQ(refused, 15);
    CHECK_EQ(loaded, 15);
    /* The chip's clock: up to a line ahead of the machine's is what this core leaves; further ahead, or a frame
     * behind, is not. A line ahead loads. */
    snes_t *s = busy();
    uint64_t clock;
    memcpy(&clock, st + at + offsetof(snes_gsu_t, clock), 8);
    static const int64_t delta[] = {1000000, 5000, -600000, -1000000000};
    for (int i = 0; i < 4; i++) {
        uint64_t c = clock + (uint64_t)delta[i];
        memcpy(bad, st, n);
        memcpy(bad + at + offsetof(snes_gsu_t, clock), &c, 8);
        CHECK_EQ(snes_state_load(s, bad, n), SNES_ERR_STATE);
    }
    uint64_t near = clock + 1400;
    memcpy(bad, st, n);
    memcpy(bad + at + offsetof(snes_gsu_t, clock), &near, 8);
    CHECK_EQ(snes_state_load(s, bad, n), SNES_OK);
    free(st), free(bad);
    snes_destroy(a), snes_destroy(s);
}

TEST(snes_gsu_rewind) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    CHECK_EQ(snes_rewind_configure(s, 16u * 1024 * 1024, 1), SNES_OK);
    /* A program that takes about three frames at 10.74 MHz from ROM, then STOPs: 60,000 loops of 2 bytes + the
     * delay slot's INC R3. */
    static const uint8_t code[] = {0xFC, 0x60, 0xEA, 0x2F, 0x1D, 0xD1, 0x3C, 0xD3, 0x00, 0x01};
    snestu_gsu_code(s, 0x8100, code, sizeof code); /* IWT R12,#60000; MOVE R13,R15; INC R1; LOOP; INC R3; STOP */
    for (int f = 0; f < 2; f++) snes_run_frame(s);
    W(0x303A, RON | RAN), W(0x3034, 0x00), W(0x301E, 0x00), W(0x301F, 0x81);
    int frames = 0;
    uint16_t r1_at[16] = {0};
    while ((G(s)->sfr & GO) && frames < 15) snes_run_frame(s), r1_at[++frames] = G(s)->r[1];
    CHECK(frames >= 3 && frames < 15);
    CHECK_EQ(G(s)->r[1], 60000);
    CHECK_EQ(G(s)->sfr & 0x8000, 0x8000);
    snes_run_frame(s);
    /* Two steps back: the frame before the STOP, the GSU running again with the R1 it had then. */
    CHECK_EQ(snes_rewind_step_back(s), 1);
    CHECK_EQ(snes_rewind_step_back(s), 1);
    CHECK_EQ(G(s)->sfr & GO, GO);
    CHECK_EQ(G(s)->r[1], r1_at[frames - 1]);
    CHECK_EQ(G(s)->sfr & 0x8000, 0);
    /* And forward again to the same end. */
    snes_run_frame(s);
    CHECK_EQ(G(s)->sfr & GO, 0);
    CHECK_EQ(G(s)->r[1], 60000);
    CHECK_EQ(G(s)->r[3], 60000);
    snes_destroy(s);
}

TEST(snes_gsu_save_file) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5); /* a battery and 32 KiB */
    CHECK_EQ(snes_save_size(s), 32768);
    (void)snes_save_dirty(s);
    CHECK_EQ(snes_save_dirty(s), 0);
    static const uint8_t code[] = {0xA0, 0x5A, 0xA1, 0x10, 0x31, 0x00, 0x01}; /* IBT R0,#$5A; IBT R1,#$10; STW (R1) */
    snestu_gsu_code(s, 0x8100, code, sizeof code);
    snestu_gsu_exec(s, 0x00, 0x8100, 2);
    CHECK_EQ(snes_save_dirty(s), 1); /* the GSU's store counts */
    CHECK_EQ(snes_save_dirty(s), 0);
    uint8_t *buf = malloc(32768);
    CHECK_EQ(snes_save_write(s, buf, 32768), 32768);
    CHECK_EQ(buf[0x10], 0x5A);
    /* Read back into a new machine: the GSU sees it. */
    snes_t *b = snestu_fx_machine(32, 0x15, 5);
    snes_save_read(b, buf, 32768);
    static const uint8_t load[] = {0xA1, 0x10, 0x12, 0x41, 0x00, 0x01}; /* IBT R1,#$10; TO R2; LDW (R1) */
    snestu_gsu_code(b, 0x8100, load, sizeof load);
    snestu_gsu_exec(b, 0x00, 0x8100, 2);
    CHECK_EQ(snes_debug_gsu(b)->r[2], 0x005A);
    free(buf);
    snes_destroy(s), snes_destroy(b);
    /* Chip $14 has RAM but no battery; $1A has one. */
    s = snestu_fx_machine(32, 0x14, 5);
    CHECK_EQ(snes_save_size(s), 0);
    CHECK(s->sram != NULL);
    snes_destroy(s);
    s = snestu_fx_machine(32, 0x1A, 6);
    CHECK_EQ(snes_save_size(s), 65536);
    snes_destroy(s);
}

static snes_err_t cheat(snes_t *s, const char *text, snes_cheat_type_t type) {
    return snes_cheats_set(s, &text, &type, 1);
}

TEST(snes_gsu_cheats) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    memset(s->sram, 0, s->sram_mask + 1);
    (void)snes_save_dirty(s);
    /* A raw code in the Super FX's RAM is written every frame, so the GSU reads it too. */
    CHECK_EQ(cheat(s, "700010:5A", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x10], 0x5A);
    CHECK_EQ(snes_save_dirty(s), 0); /* a cheat's write is not the game's */
    static const uint8_t lm[] = {0x3D, 0xF1, 0x10, 0x00, 0x00, 0x01}; /* LM R1,($0010) */
    snestu_gsu_code(s, 0x8100, lm, sizeof lm);
    snestu_gsu_exec(s, 0x00, 0x8100, 2);
    CHECK_EQ(G(s)->r[1], 0x005A);
    s->sram[0x10] = 0x00; /* the game clears it: back the next frame */
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x10], 0x5A);
    /* The same RAM through bank $F0, the $6000 window and its $80 mirror; a Pro Action Replay code; a compare. */
    CHECK_EQ(cheat(s, "F00011:11", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x11], 0x11);
    CHECK_EQ(cheat(s, "006012:22", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x12], 0x22);
    CHECK_EQ(cheat(s, "80601333", SNES_CHEAT_PAR), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x13], 0x33);
    CHECK_EQ(cheat(s, "710014?07:44", SNES_CHEAT_RAW), SNES_OK); /* bank $71 folds into 32 KiB */
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x14], 0x00);
    s->sram[0x14] = 0x07;
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x14], 0x44);
    /* While the GSU holds the RAM the write still lands. */
    static const uint8_t spin[] = {0x05, 0xFE, 0x01};
    snestu_gsu_code(s, 0x8200, spin, sizeof spin);
    CHECK_EQ(cheat(s, "700020:66", SNES_CHEAT_RAW), SNES_OK);
    W(0x303A, RON | RAN), W(0x3034, 0x00), W(0x301E, 0x00), W(0x301F, 0x82);
    snes_run_frame(s);
    CHECK_EQ(G(s)->sfr & GO, GO);
    CHECK_EQ(s->sram[0x20], 0x66);
    W(0x3030, 0x00);
    /* A Game Genie code on ROM ($5A at $00:9000) changes the CPU's read, not the GSU's ROM buffer. */
    s->rom[0x1000] = 0x21;
    CHECK_EQ(cheat(s, "9CBD-DDDD", SNES_CHEAT_GAME_GENIE), SNES_OK);
    CHECK_EQ(R(0x009000), 0x5A);
    static const uint8_t getb[] = {0xFE, 0x00, 0x90, 0xEF, 0x00, 0x01}; /* IWT R14,#$9000; GETB */
    snestu_gsu_code(s, 0x8100, getb, sizeof getb);
    snestu_gsu_exec(s, 0x00, 0x8100, 2);
    CHECK_EQ(G(s)->r[0], 0x0021);
    CHECK_EQ(R(0x009000), 0x5A);
    /* On a plain cartridge the same addresses are still read patches. */
    snes_t *p = snestu_machine(SNES_MAP_LOROM, 64, 0x02, 0x05);
    CHECK_EQ(cheat(p, "700010:5A", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(p);
    CHECK(p->sram[0x10] != 0x5A);
    CHECK_EQ(snes_debug_read(p, 0x700010), 0x5A);
    snes_destroy(p);
    snes_destroy(s);
}
