#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 13: the sound processor — its CPU, timers, ports and our start-up program. */

static uint8_t port_rd(snes_t *s, unsigned p) {
    return snes_debug_read(s, 0x2140 + p);
}

static void port_wr(snes_t *s, unsigned p, uint8_t v) {
    snes_debug_write(s, 0x2140 + p, v);
}

/* Waits (reading port p, each read moving the clock) until it holds v; false after 100,000 reads. */
static bool wait_port(snes_t *s, unsigned p, uint8_t v) {
    for (int i = 0; i < 100000; i++)
        if (port_rd(s, p) == v) return true;
    return false;
}

/* Points the SMP at code placed in sound RAM at addr (the start-up program left behind). */
static void smp_code(snes_t *s, uint16_t addr, const uint8_t *code, size_t n) {
    memcpy(s->apu.aram + addr, code, n);
    s->apu.r.pc = addr;
}

TEST(snes_apu_ports) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    /* The start-up program's ready values. */
    CHECK(wait_port(s, 0, 0xAA));
    CHECK(wait_port(s, 1, 0xBB)); /* written one after the other */
    /* A program copying ports 0-3 in to ports 0-3 out, plus 1, in a loop; $2140-$217F mirror the four ports. */
    static const uint8_t prog[] = {
        0xE4, 0xF4, 0xBC, 0xC4, 0xF4, /* MOV A,$F4; INC A; MOV $F4,A */
        0xE4, 0xF5, 0xBC, 0xC4, 0xF5, 0xE4, 0xF6, 0xBC, 0xC4, 0xF6, 0xE4, 0xF7, 0xBC, 0xC4, 0xF7,
        0x2F, 0xEA, /* BRA to the start */
    };
    smp_code(s, 0x0400, prog, sizeof prog);
    port_wr(s, 0, 0x10), snes_debug_write(s, 0x2155, 0x20), port_wr(s, 2, 0x30), snes_debug_write(s, 0x217F, 0x40);
    CHECK_EQ(s->apu.in[1], 0x20);
    CHECK_EQ(s->apu.in[3], 0x40);
    CHECK(wait_port(s, 0, 0x11));
    CHECK(wait_port(s, 1, 0x21));
    CHECK(wait_port(s, 2, 0x31));
    for (int i = 0; i < 1000 && snes_debug_read(s, 0x217B) != 0x41; i++) {}
    CHECK_EQ(snes_debug_read(s, 0x217B), 0x41); /* port 3 seen through a mirror */
    snes_destroy(s);
}

TEST(snes_apu_clock_ratio) {
    for (int tv = 0; tv < 2; tv++) {
        size_t size;
        uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
        snes_t *s = snes_create();
        snes_set_tv(s, tv ? SNES_PAL : SNES_NTSC);
        CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
        free(rom);
        uint64_t hz = tv ? SNES_PAL_MASTER_HZ : SNES_NTSC_MASTER_HZ;
        while (snes_debug_clock(s) < 10 * hz) snes_run_frame(s);
        port_rd(s, 0); /* catches the SMP up */
        uint64_t want = snes_debug_clock(s) * 1024000 / hz; /* caught up to the clock after the read */
        int64_t d = (int64_t)(s->apu.cycles - want);
        if (d < 0 || d > 12) fprintf(stderr, "  tv %d: %lld cycles off\n", tv, (long long)d);
        CHECK(d >= 0 && d <= 12); /* never behind, ahead by at most one instruction */
        snes_destroy(s);
    }
}

/* Runs the SMP (a loop at $0400) until at least `cycles` cycles have passed since `from`. */
static void smp_until(snes_t *s, uint64_t from, uint64_t cycles) {
    while (s->apu.cycles - from < cycles) snes_apu_step(s);
}

TEST(snes_apu_timers) {
    static const uint8_t loop[] = {0x2F, 0xFE}; /* BRA $ */
    for (int t = 0; t < 3; t++)
        for (int target = 0; target < 3; target++) {
            static const uint8_t targets[3] = {1, 5, 0};
            snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
            smp_code(s, 0x0400, loop, sizeof loop);
            unsigned period = t == 2 ? 16 : 128, tg = targets[target] ? targets[target] : 256;
            snes_smp_write(s, (uint16_t)(0xFA + t), targets[target]);
            snes_smp_write(s, 0xF1, (uint8_t)(1 << t)); /* on: stage and counter restart */
            uint64_t e = s->apu.cycles;
            /* After k divider steps the counter is k / target, in 4 bits; reading clears it. */
            uint64_t run = (uint64_t)period * tg * 3 + period / 2;
            smp_until(s, e, run);
            uint64_t now = s->apu.cycles + 1; /* the read is one more cycle */
            uint64_t steps = now / period - e / period;
            CHECK_EQ(snes_smp_read(s, (uint16_t)(0xFD + t)), (steps / tg) & 15);
            CHECK_EQ(snes_smp_read(s, (uint16_t)(0xFD + t)), 0);
            snes_destroy(s);
        }
    /* The 4-bit wrap: 17 steps of target 1 read as 1. Off: no counting. */
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    smp_code(s, 0x0400, loop, sizeof loop);
    snes_smp_write(s, 0xFC, 1);
    snes_smp_write(s, 0xF1, 0x04);
    uint64_t e = s->apu.cycles;
    smp_until(s, e, 16 * 17 + 2);
    uint64_t steps = (s->apu.cycles + 1) / 16 - e / 16;
    CHECK_EQ(snes_smp_read(s, 0xFF), steps & 15);
    snes_smp_write(s, 0xF1, 0x00);
    smp_until(s, s->apu.cycles, 1000);
    CHECK_EQ(snes_smp_read(s, 0xFF), 0);
    snes_destroy(s);
}

TEST(snes_apu_control) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    static const uint8_t loop[] = {0x2F, 0xFE};
    smp_code(s, 0x0400, loop, sizeof loop);
    for (unsigned p = 0; p < 4; p++) port_wr(s, p, (uint8_t)(0x11 * (p + 1)));
    snes_smp_write(s, 0xF1, 0x10); /* clears ports 0 and 1 (the CPU's side) */
    CHECK_EQ(snes_smp_read(s, 0xF4), 0);
    CHECK_EQ(snes_smp_read(s, 0xF5), 0);
    CHECK_EQ(snes_smp_read(s, 0xF6), 0x33);
    snes_smp_write(s, 0xF1, 0x20);
    CHECK_EQ(snes_smp_read(s, 0xF6), 0);
    CHECK_EQ(snes_smp_read(s, 0xF7), 0);
    /* The start-up program at $FFC0 while bit 7 is set, the RAM beneath otherwise; writes reach the RAM. */
    snes_smp_write(s, 0xFFC0, 0x5A);
    CHECK_EQ(snes_smp_read(s, 0xFFC0), 0x5A);
    snes_smp_write(s, 0xF1, 0x80);
    CHECK_EQ(snes_smp_read(s, 0xFFC0), snes_ipl[0]);
    /* The DSP's address and data: $80-$FF read $00-$7F and are not written. */
    snes_smp_write(s, 0xF2, 0x0C), snes_smp_write(s, 0xF3, 0x7F);
    snes_smp_write(s, 0xF2, 0x8C), snes_smp_write(s, 0xF3, 0x01);
    CHECK_EQ(snes_smp_read(s, 0xF3), 0x7F);
    snes_destroy(s);
}

/* The CPU's side of the start-up program's protocol: blocks[i] goes to addr[i]; then a jump to `start`. */
static bool upload(snes_t *s, int nblocks, const uint16_t *addr, const uint8_t *const *data, const size_t *len,
                   uint16_t start) {
    if (!wait_port(s, 0, 0xAA) || !wait_port(s, 1, 0xBB)) return false;
    uint8_t k = 0xCC;
    for (int b = 0; b <= nblocks; b++) {
        uint16_t to = b < nblocks ? addr[b] : start;
        port_wr(s, 2, (uint8_t)to), port_wr(s, 3, (uint8_t)(to >> 8));
        port_wr(s, 1, b < nblocks ? 1 : 0);
        port_wr(s, 0, k);
        if (!wait_port(s, 0, k)) return false;
        if (b == nblocks) return true;
        uint8_t i = 0;
        for (size_t j = 0; j < len[b]; j++, i++) {
            port_wr(s, 1, data[b][j]);
            port_wr(s, 0, i);
            if (!wait_port(s, 0, i)) return false;
        }
        k = (uint8_t)(i + 2);
        if (!k) k = 2;
    }
    return true;
}

TEST(snes_ipl_handshake) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    s->apu.aram[0x10] = 0x77, s->apu.aram[0x80] = 0x66; /* the SMP has not run yet: the start-up program clears them */
    uint8_t a[200], b[100];
    for (int i = 0; i < 200; i++) a[i] = (uint8_t)(i * 7 + 3);
    for (int i = 0; i < 100; i++) b[i] = (uint8_t)(i * 5 + 1);
    static const uint8_t jmp[] = {0x5F, 0x00, 0x05};              /* JMP !$0500 */
    static const uint8_t mark[] = {0x8F, 0x5A, 0xF7, 0x2F, 0xFE}; /* MOV $F7,#$5A; BRA $ */
    memcpy(a, jmp, sizeof jmp), memcpy(b, mark, sizeof mark);
    const uint16_t to[2] = {0x0300, 0x0500};
    const uint8_t *data[2] = {a, b};
    const size_t len[2] = {200, 100};
    CHECK(upload(s, 2, to, data, len, 0x0300));
    CHECK(wait_port(s, 3, 0x5A));
    CHECK_EQ(memcmp(s->apu.aram + 0x0300, a, 200), 0);
    CHECK_EQ(memcmp(s->apu.aram + 0x0500, b, 100), 0);
    /* The zero page was cleared (the address left at $00 / $01), the stack at $01EF. */
    CHECK_EQ(s->apu.aram[0x10], 0);
    CHECK_EQ(s->apu.aram[0x80], 0);
    CHECK_EQ(s->apu.r.sp, 0xEF);
    snes_destroy(s);
}

/* A second block whose first byte is $00, written while the program still sees the block command's counter in port 0
 * (k = $12: 16 bytes in the first block). Port 1 changes at the moment the program reads its command again ($FFD9),
 * before port 0 drops to 0: the program must not take the $00 as "jump" (final review, 21a Task 18). */
TEST(snes_ipl_first_byte_waits) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(wait_port(s, 0, 0xAA));
    uint8_t one[16] = {0x5F, 0x00, 0x05}; /* JMP !$0500 */
    static const uint8_t two[] = {0x00, 0x8F, 0x5A, 0xF7, 0x2F, 0xFE}; /* NOP; MOV $F7,#$5A; BRA $ */
    port_wr(s, 2, 0x00), port_wr(s, 3, 0x03), port_wr(s, 1, 1), port_wr(s, 0, 0xCC);
    CHECK(wait_port(s, 0, 0xCC));
    for (uint8_t i = 0; i < 16; i++) {
        port_wr(s, 1, one[i]), port_wr(s, 0, i);
        CHECK(wait_port(s, 0, i));
    }
    port_wr(s, 2, 0x00), port_wr(s, 3, 0x05), port_wr(s, 1, 1), port_wr(s, 0, 0x12);
    CHECK(wait_port(s, 0, 0x12));
    for (int n = 0; n < 200 && s->apu.r.pc != 0xFFD9; n++) snes_apu_step(s);
    s->apu.in[1] = two[0]; /* the CPU's write of the first byte, exactly then */
    for (int n = 0; n < 3; n++) snes_apu_step(s);
    port_wr(s, 0, 0);
    CHECK(wait_port(s, 0, 0));
    for (uint8_t i = 1; i < sizeof two; i++) {
        port_wr(s, 1, two[i]), port_wr(s, 0, i);
        CHECK(wait_port(s, 0, i));
    }
    port_wr(s, 2, 0x00), port_wr(s, 3, 0x03), port_wr(s, 1, 0), port_wr(s, 0, (uint8_t)(sizeof two + 1));
    CHECK(wait_port(s, 0, (uint8_t)(sizeof two + 1)));
    CHECK_EQ(memcmp(s->apu.aram + 0x0500, two, sizeof two), 0);
    CHECK(wait_port(s, 3, 0x5A));
    snes_destroy(s);
}

TEST(snes_ipl_rerun) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    static const uint8_t back[] = {0x8F, 0x01, 0xF7, 0x5F, 0xC0, 0xFF}; /* MOV $F7,#1; JMP !$FFC0 */
    static const uint8_t mark[] = {0x8F, 0x02, 0xF7, 0x2F, 0xFE};
    const uint16_t to = 0x0600;
    const uint8_t *d1 = back, *d2 = mark;
    size_t l1 = sizeof back, l2 = sizeof mark;
    CHECK(upload(s, 1, &to, &d1, &l1, 0x0600));
    CHECK(upload(s, 1, &to, &d2, &l2, 0x0600));
    CHECK(wait_port(s, 3, 0x02));
    snes_destroy(s);
}

TEST(snes_ipl_own_bytes) {
    CHECK_EQ(sizeof snes_ipl, 64);
    CHECK_EQ(snes_ipl[62], 0xC0); /* the reset vector: $FFC0 */
    CHECK_EQ(snes_ipl[63], 0xFF);
    /* Our program, as written in ipl.c (an FNV-1a sum of its 64 bytes): a change to it shows here. */
    uint32_t h = 2166136261u;
    for (int i = 0; i < 64; i++) h = (h ^ snes_ipl[i]) * 16777619u;
    CHECK_EQ(h, 0xC858F064u);
}

TEST(snes_smp_stop_frame_returns) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    snes_run_frame(s); /* now at a frame's end: each run below begins a frame */
    static const uint8_t stop[] = {0xFF};
    for (int k = 0; k < 2; k++) {
        smp_code(s, 0x0400, stop, 1);
        s->apu.r.stop = s->apu.r.sleep = false;
        s->apu.aram[0x0400] = k ? 0xEF : 0xFF; /* SLEEP, STOP */
        uint64_t c0 = snes_debug_clock(s), f0 = snes_debug_frames(s);
        for (int f = 0; f < 30; f++) snes_run_frame(s);
        CHECK_EQ(snes_debug_frames(s) - f0, 30);
        CHECK(snes_debug_clock(s) - c0 < 31 * 357368);
        CHECK(s->apu.r.stop || s->apu.r.sleep);
        int16_t buf[4096 * 2];
        size_t n = snes_audio_read(s, buf, 4096);
        CHECK(n > 0); /* sound keeps coming: silence */
        for (size_t i = 0; i < n * 2; i++) CHECK_EQ(buf[i], 0);
    }
    snes_destroy(s);
}
