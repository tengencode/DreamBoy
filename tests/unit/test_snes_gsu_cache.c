/* The Super FX's code cache, its two clock speeds, the cycle counts and the two generations (the 21b plan's Task 4).
 * From fullsnes, "SNES Cart GSU-n Code-Cache", "GSU-n Other Caches" and the opcode chapters' clock columns, and the
 * plan's decisions: a code byte from the cache costs 1 cycle, from ROM or RAM 3 cycles at 10.74 MHz and 5 at
 * 21.48 MHz; a RAM byte 3 / 5, a word 6 / 10; the ROM buffer fills 3 / 5 cycles after R14 changes; a GSU cycle is 2
 * master clocks at 10.74 MHz and 1 at 21.48 MHz. Every byte fetched is counted once, the byte behind a STOP too. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

enum { GO = 0x20, RAN = 0x08, RON = 0x10 };

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define G(s) snes_debug_gsu(s)

static void setr(snes_t *s, unsigned n, uint16_t v) {
    W(0x3000 + n * 2, (uint8_t)v);
    W(0x3001 + n * 2, (uint8_t)(v >> 8));
}

/* Runs from pc without touching SFR (the cache stays): the GSU cycles it took. */
static uint64_t run(snes_t *s, uint16_t pc) {
    uint64_t c0 = snes_debug_gsu_cycles(s);
    snestu_gsu_exec(s, 0x00, pc, 2);
    return snes_debug_gsu_cycles(s) - c0;
}

/* The same after SFR = 0: CBR = 0 and the cache empty. */
static uint64_t run_fresh(snes_t *s, uint16_t pc) {
    W(0x3030, 0x00);
    return run(s, pc);
}

#define CODE(at, ...) \
    do { \
        static const uint8_t code_[] = {__VA_ARGS__}; \
        snestu_gsu_code(s, (at), code_, sizeof code_); \
    } while (0)

TEST(snes_gsu_cache_fill) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* CACHE; IBT R12,#2; MOVE R13,R15; loop: INC R1; INC R2; LOOP; NOP; STOP; NOP */
    CODE(0x8100, 0x02, 0xAC, 0x02, 0x2F, 0x1D, 0xD1, 0xD2, 0x3C, 0x01, 0x00, 0x01);
    /* 15 fetches: the 11 bytes once each from ROM (3 cycles), and the loop's 4 again from the cache (1). */
    CHECK_EQ(run_fresh(s, 0x8100), 11 * 3 + 4);
    CHECK_EQ(G(s)->r[1], 2);
    CHECK_EQ(G(s)->cbr, 0x8100);
    /* Again with the cache kept: only the CACHE byte itself, fetched before CBR moved, is still to load. */
    CHECK_EQ(run(s, 0x8100), 3 + 14);
    CHECK_EQ(run(s, 0x8100), 15);
    CHECK_EQ(G(s)->r[1], 6);
    /* At 21.48 MHz an uncached byte costs 5. */
    W(0x3039, 0x01);
    CHECK_EQ(run_fresh(s, 0x8100), 11 * 5 + 4);
    CHECK_EQ(run(s, 0x8100), 5 + 14);
    snes_destroy(s);
}

TEST(snes_gsu_cache_cpu_window) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    W(0x3030, 0x00);
    /* Line 0: IBT R1,#$55 and NOPs; line 1: STOP, NOPs. The second line's last byte is left out for now. */
    for (unsigned i = 0; i < 31; i++) W(0x3100 + i, i == 0 ? 0xA1 : i == 1 ? 0x55 : i == 16 ? 0x00 : 0x01);
    CHECK_EQ(R(0x3100), 0xA1);
    CHECK_EQ(R(0x3101), 0x55);
    CHECK_EQ(R(0x3110), 0x00);
    W(0x303A, 0x00); /* neither bus for the GSU */
    W(0x3034, 0x00);
    W(0x301E, 0x00), W(0x301F, 0x00);
    snes_run_frame(s);
    CHECK_EQ(G(s)->r[1], 0x55);          /* line 0 ran from the cache */
    CHECK_EQ(G(s)->sfr & GO, GO);        /* line 1 is not filled: it waits for the ROM */
    CHECK_EQ(R(0x008000), 0x00);         /* the CPU still has the ROM (bank 0's first byte) */
    W(0x311F, 0x01);                     /* the line's last byte marks it filled */
    snes_run_frame(s);
    CHECK_EQ(G(s)->sfr & GO, 0);
    CHECK_EQ(G(s)->r[15], 0x0012);
    /* The window's mirrors are the registers', not the cache: $3300 is R0's low byte. */
    setr(s, 0, 0x1234);
    CHECK_EQ(R(0x3300), 0x34);
    snes_destroy(s);
}

TEST(snes_gsu_cache_cbr) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* CACHE at $C3A5: CBR = $C3A0; GSU address A is the window's byte A & $1FF, so $C3A6 is at $32A6. */
    CODE(0xC3A0, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0xA1, 0x5A, 0x00, 0x01);
    run_fresh(s, 0xC3A0);
    CHECK_EQ(G(s)->cbr, 0xC3A0);
    CHECK_EQ(R(0x303E), 0xA0);
    CHECK_EQ(R(0x303F), 0xC3);
    CHECK_EQ(R(0x32A6), 0xA1);
    CHECK_EQ(R(0x32A7), 0x5A);
    CHECK_EQ(R(0x32A8), 0x00);
    CHECK_EQ(R(0x32A5), 0x00); /* the CACHE byte itself was fetched before the cache moved: not loaded */
    /* Across $C400: those bytes are at $3100 on. */
    CODE(0xC3F5, 0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0xA2, 0x33, 0x00, 0x01);
    run_fresh(s, 0xC3F5);
    CHECK_EQ(G(s)->cbr, 0xC3F0);
    CHECK_EQ(R(0x32F6), 0x01);
    CHECK_EQ(R(0x3100), 0xA2);
    CHECK_EQ(R(0x3101), 0x33);
    CHECK_EQ(G(s)->r[2], 0x33);
    /* A second CACHE in the same 16 bytes changes nothing: the loaded bytes stay (6 fetches, only $8200 new). */
    CODE(0x8200, 0x02, 0x01, 0x01, 0x02, 0x00, 0x01);
    run_fresh(s, 0x8200);
    CHECK_EQ(run(s, 0x8200), 3 + 5);
    snes_destroy(s);
}

TEST(snes_gsu_cache_invalidate) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    CODE(0x8100, 0x02, 0xA1, 0x11, 0x00, 0x01); /* CACHE; IBT R1,#$11; STOP */
    run_fresh(s, 0x8100);
    CHECK_EQ(G(s)->r[1], 0x11);
    /* STOP keeps the cache: the ROM changes under it and the old byte still runs. */
    s->rom[0x0102] = 0x22;
    run(s, 0x8100);
    CHECK_EQ(G(s)->r[1], 0x11);
    /* LJMP empties it and moves it to its target. */
    CODE(0x8400, 0xB8, 0x3D, 0x99, 0x01); /* FROM R8; LJMP R9; NOP */
    setr(s, 8, 0x8101), setr(s, 9, 0x0000);
    run(s, 0x8400);
    CHECK_EQ(G(s)->cbr, 0x8100);
    CHECK_EQ(G(s)->r[1], 0x22);
    s->rom[0x0102] = 0x33;
    run(s, 0x8100);
    CHECK_EQ(G(s)->r[1], 0x22);
    /* The CPU writing GO = 0: CBR = 0, the cache empty. */
    W(0x3030, 0x00);
    CHECK_EQ(G(s)->cbr, 0);
    run(s, 0x8100);
    CHECK_EQ(G(s)->r[1], 0x33);
    /* A CACHE elsewhere moves the cache: $8102 is no longer one of its 512 bytes. */
    s->rom[0x0102] = 0x44;
    CODE(0x8140, 0x02, 0x00, 0x01); /* inside the cached 512 bytes, another line: CBR = $8140 */
    run(s, 0x8140);
    CHECK_EQ(G(s)->cbr, 0x8140);
    CODE(0x8100, 0x01); /* the CACHE at $8100 taken out: the cache stays at $8140, where $8102 is not */
    run(s, 0x8100);
    CHECK_EQ(G(s)->r[1], 0x44);
    snes_destroy(s);
}

/* 100 NOPs and a STOP at `at`, a CACHE in front when asked: master clocks from the start to the STOP. */
static uint64_t nops(snes_t *s, uint16_t at, bool cache, int runs, uint64_t *cycles) {
    uint8_t code[104];
    size_t n = 0;
    if (cache) code[n++] = 0x02;
    memset(code + n, 0x01, 100), n += 100;
    code[n++] = 0x00, code[n++] = 0x01;
    snestu_gsu_code(s, at, code, n);
    W(0x3030, 0x00);
    uint64_t t0 = 0;
    for (int i = 0; i < runs; i++) {
        uint64_t c0 = snes_debug_gsu_cycles(s);
        W(0x303A, RON | RAN), W(0x3034, 0x00), W(0x301E, (uint8_t)at), W(0x301F, (uint8_t)(at >> 8));
        t0 = s->gsu.clock;
        snes_run_frame(s);
        CHECK_EQ(G(s)->sfr & GO, 0);
        *cycles = snes_debug_gsu_cycles(s) - c0;
    }
    return s->gsu.irq_at - t0;
}

TEST(snes_gsu_clock_speeds) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    uint64_t cycles;
    /* From ROM: 102 fetches (the first NOP's, 100 after the NOPs, 1 after the STOP), the last one after the STOP. */
    W(0x3039, 0x00);
    CHECK_EQ(nops(s, 0x8400, false, 1, &cycles), 101 * 3 * 2);
    CHECK_EQ(cycles, 102 * 3);
    W(0x3039, 0x01);
    CHECK_EQ(nops(s, 0x8400, false, 1, &cycles), 101 * 5 * 1);
    CHECK_EQ(cycles, 102 * 5);
    /* From the cache (the third run: every byte loaded): 103 fetches of 1 cycle. */
    W(0x3039, 0x00);
    CHECK_EQ(nops(s, 0x8400, true, 3, &cycles), 102 * 2);
    CHECK_EQ(cycles, 103);
    W(0x3039, 0x01);
    CHECK_EQ(nops(s, 0x8400, true, 3, &cycles), 102 * 1);
    CHECK_EQ(cycles, 103);
    snes_destroy(s);
}

TEST(snes_gsu_ram_timing) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    setr(s, 1, 0x0100);
    /* Each line: the fetches (3 each from ROM), then the data's time. */
    CODE(0x8100, 0x31, 0x01, 0x31, 0x00, 0x01); /* STW; NOP; STW: the buffer is free again by the second store */
    CHECK_EQ(run_fresh(s, 0x8100), 5 * 3);
    CODE(0x8100, 0x31, 0x31, 0x00, 0x01); /* back to back: the second store waits for the first word's 6 cycles */
    CHECK_EQ(run_fresh(s, 0x8100), 4 * 3 + 3);
    CODE(0x8100, 0x3D, 0x31, 0x3D, 0x31, 0x00, 0x01); /* STB; STB: a byte is 3, over by the next store */
    CHECK_EQ(run_fresh(s, 0x8100), 6 * 3);
    CODE(0x8100, 0x41, 0x00, 0x01); /* LDW: 6 */
    CHECK_EQ(run_fresh(s, 0x8100), 3 * 3 + 6);
    CODE(0x8100, 0x3D, 0x41, 0x00, 0x01); /* LDB: 3 */
    CHECK_EQ(run_fresh(s, 0x8100), 4 * 3 + 3);
    CODE(0x8100, 0x31, 0x41, 0x00, 0x01); /* STW; LDW: the load waits for the store (3 left), then its 6 */
    CHECK_EQ(run_fresh(s, 0x8100), 4 * 3 + 3 + 6);
    CODE(0x8100, 0x3D, 0xF2, 0x00, 0x02, 0x00, 0x01); /* LM R2,($0200) */
    CHECK_EQ(run_fresh(s, 0x8100), 6 * 3 + 6);
    CODE(0x8100, 0x3E, 0xA2, 0x10, 0x90, 0x00, 0x01); /* SMS ($20),R2; SBK: SBK waits 3 */
    CHECK_EQ(run_fresh(s, 0x8100), 6 * 3 + 3);
    /* 21.48 MHz: a byte 5, a word 10. */
    W(0x3039, 0x01);
    CODE(0x8100, 0x41, 0x00, 0x01);
    CHECK_EQ(run_fresh(s, 0x8100), 3 * 5 + 10);
    CODE(0x8100, 0x31, 0x31, 0x00, 0x01);
    CHECK_EQ(run_fresh(s, 0x8100), 4 * 5 + 5);
    W(0x3039, 0x00);
    /* The ROM buffer: a GETB right behind the R14 change waits its 3 cycles; one NOP later it is there. */
    CODE(0x8100, 0xFE, 0x00, 0x90, 0xEF, 0x00, 0x01);
    CHECK_EQ(run_fresh(s, 0x8100), 6 * 3 + 3);
    CODE(0x8100, 0xFE, 0x00, 0x90, 0x01, 0xEF, 0x00, 0x01);
    CHECK_EQ(run_fresh(s, 0x8100), 7 * 3);
    /* SFR's R bit while the buffer fills. */
    CHECK_EQ(R(0x3030) & 0x40, 0);
    s->gsu.rom_ready = s->clock + 1000;
    CHECK_EQ(R(0x3030) & 0x40, 0x40);
    s->gsu.rom_ready = 0;
    snes_destroy(s);
}

TEST(snes_gsu_mult_speed) {
    static const uint8_t chips[] = {0x15, 0x13};
    for (int c = 0; c < 2; c++) {
        snes_t *s = snestu_fx_machine(32, chips[c], 5);
        setr(s, 0, 3), setr(s, 1, 5), setr(s, 6, 7);
        bool fast_chip = chips[c] == 0x15;
        for (unsigned ms0 = 0; ms0 < 2; ms0++) {
            bool fast = ms0 && fast_chip; /* MS0 does nothing on the first generation */
            W(0x3037, ms0 ? 0x20 : 0x00);
            CODE(0x8100, 0x81, 0x00, 0x01); /* MULT R1 */
            CHECK_EQ(run_fresh(s, 0x8100), 3 * 3 + (fast ? 0 : 1));
            CODE(0x8100, 0x3F, 0x83, 0x00, 0x01); /* UMULT #3 */
            CHECK_EQ(run_fresh(s, 0x8100), 4 * 3 + (fast ? 0 : 1));
            CODE(0x8100, 0x9F, 0x00, 0x01); /* FMULT */
            CHECK_EQ(run_fresh(s, 0x8100), 3 * 3 + (fast ? 3 : 7));
            CODE(0x8100, 0x3D, 0x9F, 0x00, 0x01); /* LMULT */
            CHECK_EQ(run_fresh(s, 0x8100), 4 * 3 + (fast ? 3 : 7));
        }
        /* At 21.48 MHz MS0 is not used (fullsnes: it must be 0 there). */
        W(0x3039, 0x01);
        CODE(0x8100, 0x9F, 0x00, 0x01);
        CHECK_EQ(run_fresh(s, 0x8100), 3 * 5 + 7);
        /* From the cache the totals are fullsnes's: MULT 1 / 2, FMULT 4 / 8, LMULT 5 / 9. */
        W(0x3039, 0x00);
        CODE(0x8100, 0x02, 0x9F, 0x3D, 0x9F, 0x81, 0x00, 0x01);
        run_fresh(s, 0x8100), run(s, 0x8100);
        bool fast = fast_chip;
        CHECK_EQ(run(s, 0x8100), 1 + 1 + (fast ? 4 : 8) + (fast ? 5 : 9) + (fast ? 1 : 2) + 1);
        snes_destroy(s);
    }
}

TEST(snes_gsu_generations) {
    static const uint8_t chips[] = {0x13, 0x14, 0x1A, 0x15};
    for (int c = 0; c < 4; c++) {
        snes_t *s = snestu_fx_machine(2048, chips[c], 5);
        bool second = chips[c] == 0x15;
        CHECK_EQ(R(0x303B), second ? 0x04 : 0x01);
        /* ROMB = $20; R14 = $8000; GETB: the 2 MiB ROM's own bank $20 on the second generation, the first megabyte's
         * mirror (bank 0) on the first. Bank $40 (64 KiB banks) the same way from $50. */
        s->rom[0x000000] = 0xA5, s->rom[0x100000] = 0x5A;
        setr(s, 0, 0x0020);
        CODE(0x8100, 0x3F, 0xDF, 0xFE, 0x00, 0x80, 0xEF, 0x00, 0x01);
        run_fresh(s, 0x8100);
        CHECK_EQ(G(s)->r[0], second ? 0x5A : 0xA5);
        CHECK_EQ(R(0x208000), second ? 0x5A : 0xA5); /* the CPU's view is the same ROM */
        setr(s, 0, 0x0050);
        CODE(0x8100, 0x3F, 0xDF, 0xFE, 0x00, 0x00, 0xEF, 0x00, 0x01);
        run_fresh(s, 0x8100);
        CHECK_EQ(G(s)->r[0], second ? 0x5A : 0xA5);
        snes_destroy(s);
    }
}

TEST(snes_gsu_ljmp_delay_slot) {
    /* The byte behind an LJMP runs from the old bank and must not land in the new bank's (just emptied) cache: here
     * bank 0's INC R1 sits at $8107, and bank 1 later runs its own $8107 (INC R2; STOP). Found by the 21b review. */
    snes_t *s = snestu_fx_machine(1024, 0x15, 7);
    static const uint8_t b0[] = {0xA8, 0x01, 0xF0, 0x0A, 0x81, 0x3D, 0x98, 0xD1}; /* IBT R8,#1; IWT R0,#$810A; LJMP R8; INC R1 */
    static const uint8_t b1[] = {0xD2, 0x00, 0x01, 0xFF, 0x07, 0x81, 0x01};       /* $8107: INC R2; STOP; NOP; $810A: IWT R15,#$8107; NOP */
    snestu_gsu_code(s, 0x8100, b0, sizeof b0);
    memcpy(s->rom + 0x8000 + 0x107, b1, sizeof b1);
    snestu_gsu_exec(s, 0x00, 0x8100, 5);
    CHECK_EQ(snes_debug_gsu(s)->pbr, 0x01);
    CHECK_EQ(snes_debug_gsu(s)->r[1], 1);
    CHECK_EQ(snes_debug_gsu(s)->r[2], 1);
    snes_destroy(s);
}
