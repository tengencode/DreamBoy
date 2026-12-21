/* The SA-1's messages and interrupts, its timer, the write protection of BW-RAM and I-RAM, and the bitmap view of
 * BW-RAM (the 21b plan's Task 8). Expected values come from fullsnes, "SNES Cart SA-1 Interrupt/Control", "... Timer"
 * and "... Memory Control". The CPU sits in STP unless a test gives it code; the SA-1's programs are in I-RAM. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define C(s) snes_debug_sa1(s)
#define SW(a, v) snes_sa1_bus_write(s, (a), (v)) /* the SA-1's side */
#define SR(a) snes_sa1_bus_read(s, (a))

static void sa1_go(snes_t *s, uint16_t at, const uint8_t *code, size_t n) {
    memcpy(s->sa1.iram + (at & 0x7FF), code, n);
    W(0x2203, (uint8_t)at);
    W(0x2204, (uint8_t)(at >> 8));
    W(0x2200, 0x00);
}

/* The CPU's clock moves on by itself (it is stopped) and the SA-1 catches up. */
static void advance(snes_t *s, uint64_t clocks) {
    s->clock += clocks;
    snes_debug_chip_sync(s);
}

static void cpu_code(snes_t *s, uint32_t at, const uint8_t *code, size_t n) {
    snestu_code(s, at, code, n);
    w65816_regs_t r = *snes_debug_cpu(s);
    r.stp = r.wai = false;
    snes_debug_set_cpu(s, &r);
}

TEST(snes_sa1_messages) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    for (unsigned n = 0; n < 16; n++) {
        W(0x2200, 0x20 | n); /* CCNT bits 0-3 (the SA-1 still held in reset) */
        CHECK_EQ(SR(0x002301) & 0x0F, n);
        SW(0x002209, (uint8_t)(15 - n)); /* SCNT bits 0-3 */
        CHECK_EQ(R(0x2300) & 0x0F, 15 - n);
    }
    CHECK_EQ(SR(0x002301) & 0xF0, 0);
    CHECK_EQ(R(0x2300) & 0xF0, 0);
    /* The CPU reads nothing else there: the open bus. */
    (void)R(0x003000);
    uint8_t last = R(0x008000);
    CHECK_EQ(R(0x2301), last);
    CHECK_EQ(R(0x2209), last);
    CHECK_EQ(R(0x2306), last);
    /* SCNT's vector bits show in SFR. */
    SW(0x002209, 0x50);
    CHECK_EQ(R(0x2300), 0x50);
    snes_destroy(s);
}

TEST(snes_sa1_irqs) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    /* CPU -> SA-1: CCNT bit 7 sets CFR bit 7 whatever CIE says; the line needs CIE bit 7; CIC bit 7 clears. */
    W(0x2200, 0xA0);
    CHECK_EQ(SR(0x002301) & 0xF0, 0x80);
    CHECK(!C(s)->irq_line);
    SW(0x00220A, 0x80);
    CHECK(C(s)->irq_line);
    SW(0x00220A, 0x60); /* the other enables: not this one */
    CHECK(!C(s)->irq_line);
    SW(0x00220A, 0x80);
    SW(0x00220B, 0x70); /* CIC: the other flags */
    CHECK(C(s)->irq_line);
    SW(0x00220B, 0x80);
    CHECK(!C(s)->irq_line);
    CHECK_EQ(SR(0x002301) & 0xF0, 0);
    W(0x2200, 0x20); /* a write of 0 raises nothing */
    CHECK(!C(s)->irq_line);
    W(0x220B, 0x80), W(0x220A, 0x00); /* the CPU cannot write the SA-1's registers */
    W(0x2200, 0xA0);
    CHECK(C(s)->irq_line);
    SW(0x00220B, 0x80);

    /* SA-1 -> CPU: SCNT bit 7 sets SFR bit 7; the line needs SIE bit 7; SIC bit 7 clears. */
    uint64_t at;
    SW(0x002209, 0x80);
    CHECK_EQ(R(0x2300) & 0xA0, 0x80);
    CHECK(!snes_coproc_irq(s, &at));
    W(0x2201, 0x20);
    CHECK(!snes_coproc_irq(s, &at));
    W(0x2201, 0x80);
    CHECK(snes_coproc_irq(s, &at));
    CHECK(at <= s->clock);
    W(0x2202, 0x20);
    CHECK(snes_coproc_irq(s, &at));
    W(0x2202, 0x80);
    CHECK(!snes_coproc_irq(s, &at));
    CHECK_EQ(R(0x2300) & 0xA0, 0);
    SW(0x002201, 0x00), SW(0x002202, 0x80); /* the SA-1 cannot write the CPU's */
    SW(0x002209, 0x80);
    CHECK(snes_coproc_irq(s, &at));
    snes_destroy(s);

    /* The CPU enters its handler at the clock the SA-1 raised the line, within an instruction: spinning, and in WAI
     * (it does not sleep on to the line's end). */
    for (int wai = 0; wai < 2; wai++) {
        static const uint8_t cpu_spin[] = {0x58, 0x80, 0xFE};  /* CLI; BRA self */
        static const uint8_t cpu_wai[] = {0x58, 0xCB, 0x80, 0xFE};
        static const uint8_t handler[] = {0xA2, 0x77, 0x80, 0xFE};
        uint8_t prog[0x200];
        memset(prog, 0xEA, sizeof prog); /* a while of NOPs, then LDA #$C0; STA $2209; BRA self */
        static const uint8_t raise[] = {0xA9, 0xC0, 0x8D, 0x09, 0x22, 0x80, 0xFE};
        memcpy(prog + 0x1F0, raise, sizeof raise);
        s = snestu_sa1_machine(1024, 0x35, 5);
        memcpy(s->wram + 0x1600, handler, 4);
        SW(0x00220E, 0x00), SW(0x00220F, 0x16); /* SIV $1600 */
        W(0x2201, 0x80);
        if (wai) cpu_code(s, 0x7E0100, cpu_wai, 4);
        else cpu_code(s, 0x7E0100, cpu_spin, 3);
        sa1_go(s, 0x0100, prog, sizeof prog);
        int steps = 0;
        while (snes_debug_cpu(s)->x != 0x77 && steps++ < 2000) snes_debug_step(s);
        CHECK(steps < 2000);
        CHECK(s->sa1.irq_at > 1500); /* after the NOPs */
        CHECK(s->clock >= s->sa1.irq_at);
        CHECK(s->clock - s->sa1.irq_at < 160); /* the instruction in flight, the entry, LDX */
        CHECK_EQ(snes_debug_cpu(s)->pbr, 0);
        snes_destroy(s);
    }
}

TEST(snes_sa1_nmi_to_sa1) {
    static const uint8_t spin[] = {0x80, 0xFE};
    static const uint8_t count[] = {0xE8, 0x40}; /* INX; RTI */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memcpy(s->sa1.iram + 0x100, count, 2);
    W(0x2205, 0x00), W(0x2206, 0x01);
    SW(0x00222A, 0xFF); /* the stack is I-RAM */
    sa1_go(s, 0x0000, spin, 2);
    advance(s, 100);
    /* Not enabled: the flag is set, nothing enters. */
    W(0x2200, 0x10);
    advance(s, 200);
    CHECK_EQ(SR(0x002301) & 0x10, 0x10);
    CHECK_EQ(C(s)->x, 0);
    /* Enabled with the flag still set: it enters, once. */
    SW(0x00220A, 0x10);
    advance(s, 400);
    CHECK_EQ(C(s)->x, 1);
    /* Each write of the bit while the flag is clear is one NMI; I does not hold it back. */
    SW(0x00220B, 0x10);
    CHECK_EQ(SR(0x002301) & 0x10, 0);
    CHECK(C(s)->p & W65_I);
    W(0x2200, 0x10);
    advance(s, 400);
    CHECK_EQ(C(s)->x, 2);
    W(0x2200, 0x10); /* the flag was not cleared: no new edge */
    advance(s, 400);
    CHECK_EQ(C(s)->x, 2);
    snes_destroy(s);
}

/* The SA-1 with a timer handler at $0100 that counts in $0700-$0701, keeps the counters it read in $0710-$0713 and
 * acknowledges; the main program sets TMC, HCNT, VCNT, restarts the timer and spins. */
static snes_t *timer_machine(uint8_t tmc, uint16_t h, uint16_t v, bool pal) {
    static const uint8_t handler[] = {0xEE, 0x00, 0x07, 0xD0, 0x03, 0xEE, 0x01, 0x07, /* INC $0700 (16 bits) */
                                      0xAD, 0x02, 0x23, 0x8D, 0x10, 0x07,             /* HCR low (latches) */
                                      0xAD, 0x03, 0x23, 0x8D, 0x11, 0x07, 0xAD, 0x04, 0x23, 0x8D, 0x12, 0x07,
                                      0xAD, 0x05, 0x23, 0x8D, 0x13, 0x07, 0xA9, 0x40, 0x8D, 0x0B, 0x22, 0x40};
    const uint8_t main_[] = {0xA9, 0xFF, 0x8D, 0x2A, 0x22,                   /* CIWP */
                             0xA9, (uint8_t)h, 0x8D, 0x12, 0x22, 0xA9, (uint8_t)(h >> 8), 0x8D, 0x13, 0x22,
                             0xA9, (uint8_t)v, 0x8D, 0x14, 0x22, 0xA9, (uint8_t)(v >> 8), 0x8D, 0x15, 0x22,
                             0xA9, tmc, 0x8D, 0x10, 0x22, 0xA9, 0x40, 0x8D, 0x0A, 0x22, /* TMC; CIE: the timer */
                             0x8D, 0x11, 0x22, 0x58, 0x80, 0xFE};                      /* CTR; CLI; BRA self */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    if (pal) s->tv = SNES_PAL;
    memcpy(s->sa1.iram + 0x100, handler, sizeof handler);
    memset(s->sa1.iram + 0x700, 0, 32);
    W(0x2207, 0x00), W(0x2208, 0x01); /* CIV */
    sa1_go(s, 0x0000, main_, sizeof main_);
    advance(s, 400); /* the set-up has run: the timer counts from its CTR write */
    return s;
}

/* Lets the timer count to `clocks` after its restart; returns the IRQs taken. */
static unsigned timer_at(snes_t *s, uint64_t clocks) {
    s->clock = s->sa1.tm_base + clocks;
    snes_debug_chip_sync(s);
    return s->sa1.iram[0x700] | s->sa1.iram[0x701] << 8;
}

TEST(snes_sa1_timer_hv) {
    /* H = 100: every line (341 dots of 4 master clocks), from the restart. */
    snes_t *s = timer_machine(0x01, 100, 0, false);
    CHECK_EQ(timer_at(s, 396), 0);
    CHECK_EQ(timer_at(s, 400 + 300), 1);
    CHECK_EQ(timer_at(s, 1364 * 49 + 400 + 300), 50);
    CHECK_EQ(timer_at(s, 1364 * 262 * 2 + 300), 524);
    unsigned h = s->sa1.iram[0x710] | s->sa1.iram[0x711] << 8;
    CHECK(h >= 100 && h < 140); /* read in the handler, a few instructions after the dot */
    snes_destroy(s);
    /* V = 50: once a frame of 262 lines, at the line's start. */
    s = timer_machine(0x02, 0, 50, false);
    CHECK_EQ(timer_at(s, 1364 * 50 - 4), 0);
    CHECK_EQ(timer_at(s, 1364 * 50 + 300), 1);
    CHECK_EQ(s->sa1.iram[0x712] | s->sa1.iram[0x713] << 8, 50);
    CHECK((s->sa1.iram[0x710] | s->sa1.iram[0x711] << 8) < 40);
    CHECK_EQ(timer_at(s, 1364 * 262 * 3 + 1364 * 100), 4);
    snes_destroy(s);
    /* Both: at that dot of that line only. */
    s = timer_machine(0x03, 100, 50, false);
    CHECK_EQ(timer_at(s, 1364 * 50 + 396), 0);
    CHECK_EQ(timer_at(s, 1364 * 50 + 400 + 300), 1);
    h = s->sa1.iram[0x710] | s->sa1.iram[0x711] << 8;
    CHECK(h >= 100 && h < 140);
    CHECK_EQ(s->sa1.iram[0x712] | s->sa1.iram[0x713] << 8, 50);
    CHECK_EQ(timer_at(s, 1364 * 262 * 3 + 1364 * 100), 4);
    snes_destroy(s);
    /* A PAL console's 312 lines; a line past the last never comes; neither does a dot past 340. */
    s = timer_machine(0x02, 0, 300, true);
    CHECK_EQ(timer_at(s, 1364 * 312 * 2 + 1364 * 10), 2);
    snes_destroy(s);
    s = timer_machine(0x02, 0, 300, false);
    CHECK_EQ(timer_at(s, 1364 * 262 * 3), 0);
    snes_destroy(s);
    s = timer_machine(0x01, 341, 0, false);
    CHECK_EQ(timer_at(s, 1364 * 262 * 3), 0);
    snes_destroy(s);
    /* Neither enabled: nothing; and the flag is set even with CIE clear (no IRQ then). */
    s = timer_machine(0x00, 100, 50, false);
    CHECK_EQ(timer_at(s, 1364 * 262 * 2), 0);
    SW(0x00220A, 0x00);
    SW(0x002210, 0x01);
    CHECK_EQ(timer_at(s, 1364 * 262 * 2 + 1364 * 3), 0);
    CHECK_EQ(SR(0x002301) & 0x40, 0x40);
    /* HCR / VCR: reading $2302 latches all four. */
    s->clock = s->sa1.tm_base + 1364 * 262 * 5 + 1364 * 7 + 4 * 33;
    W(0x2200, 0x40); /* hold the SA-1: its clock is the CPU's */
    snes_debug_chip_sync(s);
    uint64_t pos = (s->sa1.clock - s->sa1.tm_base) / 4;
    CHECK_EQ(SR(0x002302) | SR(0x002303) << 8, pos % 341);
    advance(s, 1364 * 3 + 40);
    CHECK_EQ(SR(0x002304) | SR(0x002305) << 8, pos / 341 % 262); /* still the latched line */
    CHECK_EQ(SR(0x002303), pos % 341 >> 8);
    snes_destroy(s);
}

TEST(snes_sa1_timer_linear) {
    /* One 18-bit count of dots: H is its low 9 bits, V its high 9. */
    snes_t *s = timer_machine(0x81, 100, 0, false);
    CHECK_EQ(timer_at(s, 396), 0);
    CHECK_EQ(timer_at(s, 400 + 300), 1);
    CHECK_EQ(timer_at(s, 2048 * 9 + 400 + 300), 10); /* every 512 dots */
    snes_destroy(s);
    s = timer_machine(0x82, 0, 3, false);
    CHECK_EQ(timer_at(s, 2048 * 3 - 4), 0);
    CHECK_EQ(timer_at(s, 2048 * 3 + 300), 1);
    CHECK_EQ(s->sa1.iram[0x712] | s->sa1.iram[0x713] << 8, 3);
    CHECK_EQ(timer_at(s, 2048 * 512 + 2048), 1); /* once in 262,144 dots */
    CHECK_EQ(timer_at(s, 2048 * 512 + 2048 * 3 + 300), 2);
    snes_destroy(s);
    s = timer_machine(0x83, 400, 500, false);
    CHECK_EQ(timer_at(s, (uint64_t)4 * (500 * 512 + 400) - 4), 0);
    CHECK_EQ(timer_at(s, (uint64_t)4 * (500 * 512 + 400) + 300), 1);
    unsigned h = s->sa1.iram[0x710] | s->sa1.iram[0x711] << 8;
    CHECK(h >= 400 && h < 440);
    CHECK_EQ(s->sa1.iram[0x712] | s->sa1.iram[0x713] << 8, 500);
    snes_destroy(s);
}

TEST(snes_sa1_bw_protect) {
    static const uint8_t sizes[] = {0, 3, 15};
    for (int k = 0; k < 3; k++) {
        snes_t *s = snestu_sa1_machine(1024, 0x35, 8); /* 256 KiB */
        memset(s->sram, 0x11, s->sram_mask + 1);
        uint32_t area = 256u << sizes[k], last = area - 1 < 0x3FFFF ? area - 1 : 0x3FFFF;
        (void)snes_save_dirty(s);
        /* Power-on: BWPA $FF, everything protected, from both sides. */
        W(0x400000, 0x22), W(0x43FFFF, 0x22), W(0x006000, 0x22);
        SW(0x400000, 0x33), SW(0x43FFFF, 0x33), SW(0x006000, 0x33);
        CHECK_EQ(s->sram[0], 0x11);
        CHECK_EQ(s->sram[0x3FFFF], 0x11);
        CHECK(!snes_save_dirty(s));
        W(0x2228, sizes[k]); /* BWPA: 256 << N bytes from the start */
        W(0x400000 + last, 0x22);
        SW(0x400000 + last, 0x33);
        CHECK_EQ(s->sram[last], 0x11);
        W(0x006000, 0x22), SW(0x006000, 0x33); /* block 0 through the window */
        CHECK_EQ(s->sram[0], 0x11);
        CHECK(!snes_save_dirty(s));
        if (area < 0x40000) { /* past the area both may write without the enable */
            W(0x400000 + area, 0x22);
            CHECK_EQ(s->sram[area], 0x22);
            CHECK(snes_save_dirty(s));
            SW(0x400000 + area, 0x33);
            CHECK_EQ(s->sram[area], 0x33);
            CHECK(snes_save_dirty(s));
        }
        /* SBWE lets the CPU in, CBWE the SA-1: each its own side only. */
        W(0x2226, 0x80);
        W(0x400000 + last, 0x44);
        CHECK_EQ(s->sram[last], 0x44);
        SW(0x400000 + last, 0x55);
        CHECK_EQ(s->sram[last], 0x44);
        W(0x2226, 0x7F);
        SW(0x002227, 0x80);
        SW(0x400000, 0x66);
        CHECK_EQ(s->sram[0], 0x66);
        W(0x400000, 0x77);
        CHECK_EQ(s->sram[0], 0x66);
        SW(0x002226, 0x80), W(0x2227, 0x00); /* the wrong side's writes of the enables do nothing */
        W(0x400000, 0x77);
        CHECK_EQ(s->sram[0], 0x66);
        SW(0x006001, 0x88);
        CHECK_EQ(s->sram[1], 0x88);
        snes_destroy(s);
    }
}

TEST(snes_sa1_iram_protect) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memset(s->sa1.iram, 0x11, 0x800);
    /* Power-on: SIWP and CIWP 0, every block protected from both sides. */
    W(0x3000, 0x22), SW(0x000000, 0x33), SW(0x003000, 0x33);
    CHECK_EQ(s->sa1.iram[0], 0x11);
    for (unsigned blk = 0; blk < 8; blk++) {
        memset(s->sa1.iram, 0x11, 0x800);
        W(0x2229, (uint8_t)(1u << blk)); /* SIWP: the CPU may write this 256-byte block */
        SW(0x00222A, 0x00);
        for (unsigned b = 0; b < 8; b++) {
            W(0x3000 + b * 0x100 + 0xFF, 0x22);
            SW(b * 0x100 + 0x80, 0x33);
        }
        for (unsigned b = 0; b < 8; b++) {
            CHECK_EQ(s->sa1.iram[b * 0x100 + 0xFF], b == blk ? 0x22 : 0x11);
            CHECK_EQ(s->sa1.iram[b * 0x100 + 0x80], 0x11);
        }
        W(0x2229, 0x00);
        SW(0x00222A, (uint8_t)(1u << blk)); /* CIWP: the SA-1 may */
        for (unsigned b = 0; b < 8; b++) {
            W(0x803000 + b * 0x100, 0x44);
            SW(0x003000 + b * 0x100 + 1, 0x55);
            SW(0xBF0000 + b * 0x100 + 2, 0x66);
        }
        for (unsigned b = 0; b < 8; b++) {
            CHECK_EQ(s->sa1.iram[b * 0x100], 0x11);
            CHECK_EQ(s->sa1.iram[b * 0x100 + 1], b == blk ? 0x55 : 0x11);
            CHECK_EQ(s->sa1.iram[b * 0x100 + 2], b == blk ? 0x66 : 0x11);
        }
    }
    W(0x222A, 0xFF), SW(0x002229, 0xFF); /* the wrong side */
    W(0x3000, 0x77), SW(0x000001, 0x77);
    CHECK_EQ(s->sa1.iram[0], 0x11);
    CHECK_EQ(s->sa1.iram[1], 0x11);
    snes_destroy(s);
}

TEST(snes_sa1_bitmap_view) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5); /* 32 KiB */
    SW(0x002227, 0x80); /* CBWE */
    /* 4 bits a pixel (BBF bit 7 clear): pixel N is the low or high half of BW-RAM byte N / 2, low first. */
    memset(s->sram, 0, s->sram_mask + 1);
    SW(0x600000, 0x01), SW(0x600001, 0x02), SW(0x600002, 0xF3), SW(0x600003, 0x04); /* the high bits are dropped */
    CHECK_EQ(s->sram[0], 0x21);
    CHECK_EQ(s->sram[1], 0x43);
    CHECK_EQ(SR(0x600000), 0x01);
    CHECK_EQ(SR(0x600001), 0x02);
    CHECK_EQ(SR(0x600002), 0x03);
    CHECK_EQ(SR(0x600003), 0x04);
    memset(s->sram, 0xFF, 4);
    SW(0x600001, 0x00); /* only that pixel's bits change */
    CHECK_EQ(s->sram[0], 0x0F);
    CHECK_EQ(s->sram[1], 0xFF);
    s->sram[0x7FFF] = 0xA5;
    CHECK_EQ(SR(0x60FFFE), 0x05); /* pixel $FFFE: byte $7FFF */
    CHECK_EQ(SR(0x60FFFF), 0x0A);
    CHECK_EQ(SR(0x610000), s->sram[0] & 0x0F); /* 32 KiB: the bytes repeat */
    /* 2 bits a pixel: pixel N is a pair of byte N / 4, low pair first. */
    SW(0x00223F, 0x80);
    memset(s->sram, 0, 4);
    SW(0x600000, 0x01), SW(0x600001, 0x02), SW(0x600002, 0xFF), SW(0x600003, 0x00);
    SW(0x600004, 0x02);
    CHECK_EQ(s->sram[0], 0x39);
    CHECK_EQ(s->sram[1], 0x02);
    CHECK_EQ(SR(0x600000), 1);
    CHECK_EQ(SR(0x600001), 2);
    CHECK_EQ(SR(0x600002), 3);
    CHECK_EQ(SR(0x600003), 0);
    CHECK_EQ(SR(0x600004), 2);
    s->sram[0] = 0xFF;
    SW(0x600002, 0x00);
    CHECK_EQ(s->sram[0], 0xCF);
    /* BMAP bit 7: a block of the view at $6000-$7FFF (pixels block x 8,192 on). */
    SW(0x002225, 0x81);
    s->sram[0x800] = 0x1B; /* pixels $2000-$2003 */
    CHECK_EQ(SR(0x006000), 3);
    CHECK_EQ(SR(0x006001), 2);
    CHECK_EQ(SR(0x006002), 1);
    CHECK_EQ(SR(0x006003), 0);
    SW(0x006003, 0x03);
    CHECK_EQ(s->sram[0x800], 0xDB);
    CHECK_EQ(SR(0x602003), 3);
    SW(0x002225, 0x01); /* bit 7 clear: the plain block again */
    CHECK_EQ(SR(0x006000), s->sram[0x2000]);
    /* The CPU's $6000 and its banks $60-$6F never show the view. */
    CHECK_EQ(R(0x006000), s->sram[0]);
    (void)R(0x008000);
    CHECK_EQ(R(0x600000), s->rom[0]);
    /* Write protection holds through the view: the byte's place in BW-RAM decides. */
    SW(0x002227, 0x00);
    W(0x2228, 0x00); /* the first 256 bytes: pixels 0-1,023 at 2 bits */
    s->sram[0xFF] = 0x00, s->sram[0x100] = 0x00;
    (void)snes_save_dirty(s);
    SW(0x6003FF, 0x03);
    CHECK_EQ(s->sram[0xFF], 0x00);
    CHECK(!snes_save_dirty(s));
    SW(0x600400, 0x03);
    CHECK_EQ(s->sram[0x100], 0x03);
    CHECK(snes_save_dirty(s));
    snes_destroy(s);
}

TEST(snes_sa1_bitmap_edges) {
    /* Review Focus 2: the view's last address in both depths with 2 KiB of BW-RAM, and through the window. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 1);
    SW(0x002227, 0x80);
    for (int two = 0; two < 2; two++) {
        SW(0x00223F, two ? 0x80 : 0x00);
        memset(s->sram, 0, 0x800);
        SW(0x6FFFFF, 0xFF);
        uint32_t byte = (two ? 0xFFFFF >> 2 : 0xFFFFF >> 1) & 0x7FF;
        CHECK_EQ(s->sram[byte], two ? 0xC0 : 0xF0);
        CHECK_EQ(SR(0x6FFFFF), two ? 3 : 15);
        s->sram[byte] = 0;
        for (unsigned v = 0x80; v < 0x100; v++) {
            SW(0x002225, (uint8_t)v);
            SW(0x007FFF, 0xFF);
            (void)SR(0x006000);
        }
        SW(0x002225, 0xFF); /* block 127: pixels $FE000-$FFFFF */
        memset(s->sram, 0, 0x800);
        SW(0x007FFF, 0xFF);
        CHECK_EQ(s->sram[byte], two ? 0xC0 : 0xF0);
    }
    snes_destroy(s);
    s = snestu_sa1_machine(1024, 0x34, 0); /* no BW-RAM: nothing there */
    SW(0x002225, 0x80);
    SW(0x600000, 1), SW(0x006000, 1);
    (void)SR(0x6FFFFF), (void)SR(0x007FFF);
    snes_destroy(s);
}

/* Both processors pass a nibble back and forth by messages and IRQs: the CPU sends n, the SA-1 answers n + 1. The
 * CPU counts the answers in $12-$13 and keeps the last one in $10. */
static uint32_t pingpong(int frames, unsigned *count, unsigned *last) {
    static const uint8_t sa1_main[] = {0xA9, 0xFF, 0x8D, 0x2A, 0x22, /* CIWP: the stack */
                                       0xA9, 0x80, 0x8D, 0x0A, 0x22, /* CIE: the CPU's IRQ */
                                       0xA9, 0x00, 0x8D, 0x0E, 0x22, 0xA9, 0x03, 0x8D, 0x0F, 0x22, /* SIV $0300 */
                                       0x58, 0x80, 0xFE};
    static const uint8_t sa1_irq[] = {0xAD, 0x01, 0x23, 0x29, 0x0F, 0x1A, 0x29, 0x0F, 0x09, 0xC0, 0xAA, /* the answer */
                                      0xA9, 0x80, 0x8D, 0x0B, 0x22,                                     /* CIC first */
                                      0x8A, 0x8D, 0x09, 0x22, 0x40};                                    /* SCNT; RTI */
    static const uint8_t cpu_main[] = {0xA9, 0x80, 0x8D, 0x01, 0x22, /* SIE */
                                       0xA9, 0x80, 0x8D, 0x00, 0x22, /* the first message: 0 */
                                       0x58, 0x80, 0xFE};
    static const uint8_t cpu_irq[] = {0xAD, 0x00, 0x23, 0x29, 0x0F, 0x85, 0x10, 0xA9, 0x80, 0x8D, 0x02, 0x22, /* SIC */
                                      0xE6, 0x12, 0xD0, 0x02, 0xE6, 0x13, 0xA5, 0x10, 0x09, 0x80, 0x8D, 0x00, 0x22, 0x40};
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memcpy(s->sa1.iram + 0x100, sa1_irq, sizeof sa1_irq);
    W(0x2207, 0x00), W(0x2208, 0x01); /* CIV $0100 */
    sa1_go(s, 0x0000, sa1_main, sizeof sa1_main);
    advance(s, 400);
    memset(s->wram + 0x10, 0, 4);
    memcpy(s->wram + 0x300, cpu_irq, sizeof cpu_irq);
    cpu_code(s, 0x7E0200, cpu_main, sizeof cpu_main);
    w65816_regs_t r = *snes_debug_cpu(s);
    r.pbr = 0x00, r.d = 0;
    snes_debug_set_cpu(s, &r);
    for (int f = 0; f < frames; f++) snes_run_frame(s);
    *count = s->wram[0x12] | s->wram[0x13] << 8;
    *last = s->wram[0x10];
    uint32_t crc = snestu_crc32(s->wram, 0x2000) ^ snestu_crc32((const uint8_t *)&s->sa1, sizeof s->sa1) ^
                   (uint32_t)s->clock;
    snes_destroy(s);
    return crc;
}

TEST(snes_sa1_pingpong) {
    /* Review Focus 4: 10,000 exchanges and more, none lost, and the same every time. */
    unsigned n1, n2, last1, last2;
    uint32_t a = pingpong(12, &n1, &last1), b = pingpong(12, &n2, &last2);
    CHECK(n1 >= 10000);
    CHECK_EQ(last1, n1 & 0x0F); /* the k-th answer is k */
    CHECK_EQ(n1, n2);
    CHECK_EQ(last1, last2);
    CHECK_EQ(a, b);
}

TEST(snes_sa1_irq_while_masked) {
    /* Review Focus 4: the SA-1's IRQ while the CPU has I set is held until CLI and entered once. */
    static const uint8_t raise[] = {0xA9, 0x80, 0x8D, 0x09, 0x22, 0x80, 0xFE}; /* SCNT: IRQ, the ROM's vector */
    static const uint8_t handler[] = {0xE6, 0x12, 0xA9, 0x80, 0x8D, 0x02, 0x22, 0x40}; /* INC $12; SIC; RTI */
    uint8_t cpu[0x40];
    memset(cpu, 0xEA, sizeof cpu);
    cpu[0] = 0x78;                                 /* SEI */
    cpu[0x30] = 0x58, cpu[0x33] = 0x80, cpu[0x34] = 0xFE; /* CLI; NOP; NOP; BRA self */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    s->rom[0x7FFE] = 0x00, s->rom[0x7FFF] = 0x13; /* the ROM's IRQ vector (emulation mode): $1300 */
    memcpy(s->wram + 0x1300, handler, sizeof handler);
    s->wram[0x12] = 0;
    W(0x2201, 0x80);
    cpu_code(s, 0x7E0200, cpu, sizeof cpu);
    w65816_regs_t r = *snes_debug_cpu(s);
    r.pbr = 0x00, r.d = 0;
    snes_debug_set_cpu(s, &r);
    sa1_go(s, 0x0000, raise, sizeof raise);
    uint64_t at;
    int steps = 0;
    while (snes_debug_cpu(s)->pc < 0x0230 && steps++ < 200) {
        snes_debug_step(s);
        CHECK_EQ(s->wram[0x12], 0);
    }
    CHECK(snes_coproc_irq(s, &at)); /* raised long ago, held by I */
    CHECK_EQ(snes_debug_cpu(s)->pc, 0x0230);
    for (int i = 0; i < 12; i++) snes_debug_step(s);
    CHECK_EQ(s->wram[0x12], 1);
    CHECK(!snes_coproc_irq(s, &at));
    for (int f = 0; f < 3; f++) snes_run_frame(s);
    CHECK_EQ(s->wram[0x12], 1);
    snes_destroy(s);
}

TEST(snes_sa1_timer_after_restart) {
    /* A reset of the SA-1 puts its clock back to the CPU's (it may have been far ahead, inside a DMA): the timer's
     * next IRQ is planned from there again (found by the 21b review). */
    snes_t *s = timer_machine(0x01, 100, 0, false);
    SW(0x002230, 0x80), SW(0x002238, 0xFF), SW(0x002239, 0xFF), SW(0x002235, 0x00), SW(0x002236, 0x00);
    CHECK(s->sa1.clock > s->clock + 100000);
    W(0x2200, 0x20);
    W(0x2200, 0x00);
    CHECK(s->sa1.clock <= s->clock + 64);
    CHECK(s->sa1.tm_next > s->sa1.clock);
    CHECK(s->sa1.tm_next <= s->sa1.clock + 1364);
    snes_destroy(s);
}
