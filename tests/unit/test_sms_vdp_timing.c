/* The picture chip's timing: lines of 228 CPU cycles, the V counter and its jumps, the H counter latch, the line
 * and frame interrupts, and the exact catch-up before a port access. Each line's events happen at its first cycle
 * (our call: Charles MacDonald's notes give no position within a line). */
#include <stdlib.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c, sms_tv_t tv) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs everywhere: every step 4 T-states */
    sms_t *s = sms_create(c);
    sms_set_tv(s, tv);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

static void reg(sms_t *s, int r, uint8_t v) {
    sms_debug_out(s, 0xBF, v);
    sms_debug_out(s, 0xBF, (uint8_t)(0x80 | r));
}

static int line_of(const sms_t *s) {
    int line, cycle;
    sms_debug_vdp_pos(s, &line, &cycle);
    return line;
}

/* Steps until the VDP is on `line` (or past a whole frame of lines). */
static void to_line(sms_t *s, int line) {
    for (int i = 0; i < 400000 && line_of(s) != line; i++) sms_debug_step(s);
}

TEST(sms_vdp_frame_lines) {
    static const struct {
        sms_tv_t tv;
        int lines;
    } tvs[] = {{SMS_NTSC, 262}, {SMS_PAL, 313}};
    for (int t = 0; t < 2; t++) {
        sms_t *s = plain(SMS_CONSOLE_SMS, tvs[t].tv);
        sms_run_frame(s); /* power-on to line 192 */
        int line, cycle;
        sms_debug_vdp_pos(s, &line, &cycle);
        CHECK_EQ(line, 192);
        CHECK(cycle < 4);
        CHECK_EQ(sms_debug_frames(s), 1);
        uint64_t last = sms_debug_cycles(s);
        for (int f = 0; f < 3; f++) {
            sms_run_frame(s);
            CHECK_EQ(sms_debug_cycles(s) - last, (uint64_t)tvs[t].lines * 228); /* NOPs: 228 and the frame divide by 4 */
            last = sms_debug_cycles(s);
        }
        CHECK_EQ(sms_debug_frames(s), 4);
        sms_destroy(s);
    }
}

/* Every mode's V counter: line by line below the jump, then counting on from the jump's value to $FF. */
TEST(sms_vdp_vcounter_jumps) {
    static const struct {
        sms_tv_t tv;
        uint8_t r0, r1; /* 192: M4; 224: M4 + M2 + M1; 240: M4 + M2 + M3 */
        int jump_line, jump_to, lines;
    } modes[] = {
        {SMS_NTSC, 0x04, 0x00, 219, 0xD5, 262}, {SMS_NTSC, 0x06, 0x10, 235, 0xE5, 262},
        {SMS_NTSC, 0x06, 0x08, 219, 0xD5, 262}, /* NTSC 240 is no real mode: 192 */
        {SMS_PAL, 0x04, 0x00, 243, 0xBA, 313},  {SMS_PAL, 0x06, 0x10, 259, 0xCA, 313},
        {SMS_PAL, 0x06, 0x08, 267, 0xD2, 313},
    };
    for (size_t m = 0; m < sizeof modes / sizeof modes[0]; m++) {
        sms_t *s = plain(SMS_CONSOLE_SMS, modes[m].tv);
        reg(s, 0, modes[m].r0);
        reg(s, 1, modes[m].r1);
        to_line(s, 0);
        for (int line = 0; line < modes[m].lines; line++) {
            to_line(s, line);
            int want = line < modes[m].jump_line ? line & 0xFF : modes[m].jump_to + line - modes[m].jump_line;
            uint8_t got = sms_debug_in(s, 0x7E);
            if (got != want) fprintf(stderr, "  mode %u line %d: %02X, want %02X\n", (unsigned)m, line, got, want);
            CHECK_EQ(got, want);
        }
        CHECK_EQ(modes[m].jump_to + modes[m].lines - 1 - modes[m].jump_line, 0xFF);
        sms_destroy(s);
    }
}

/* The H counter: latched when a TH line goes from 0 to 1 through $3F, else the last latched value (FluBBa's VDP
 * test, "HC change on TH 0->1"). A line is 684 master clocks (3 a CPU cycle); the counter is the master clock / 4,
 * shown as $00-$93 then $E9-$FF; a line's first cycle (where its V counter changes) is master clock 638, H counter
 * $F4 (the test's readme: "VCount change at ... HCount 0xF4"; its table of H counter values fixes the phase). */
static uint8_t hc_at(int cycle) {
    int m = (638 + 3 * cycle) % 684;
    return (uint8_t)(m < 592 ? m / 4 : 0xE9 + (m - 592) / 4);
}

TEST(sms_vdp_hcounter_latch) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    to_line(s, 3);
    int line, cycle;
    sms_debug_vdp_pos(s, &line, &cycle);
    CHECK_EQ(cycle, 0);
    sms_debug_out(s, 0x3F, 0x55); /* TH goes low: no latch */
    CHECK_EQ(sms_debug_in(s, 0x7F), 0x00);
    sms_debug_out(s, 0x3F, 0xF5); /* TH goes high: latched */
    CHECK_EQ(sms_debug_in(s, 0x7F), 0xF4);
    CHECK_EQ(hc_at(0), 0xF4);
    for (int i = 0; i < 10; i++) sms_debug_step(s); /* 40 cycles into the line */
    sms_debug_out(s, 0x3F, 0xF5); /* no change of level, no latch */
    CHECK_EQ(sms_debug_in(s, 0x7F), 0xF4);
    sms_debug_out(s, 0x3F, 0x55);
    CHECK_EQ(sms_debug_in(s, 0x7F), 0xF4);
    sms_debug_out(s, 0x3F, 0xFF); /* an input floats high: a rising edge too */
    CHECK_EQ(sms_debug_in(s, 0x7F), hc_at(40));
    CHECK_EQ(hc_at(40), 0x12);
    for (int i = 0; i < 30; i++) sms_debug_step(s); /* the value stays */
    CHECK_EQ(sms_debug_in(s, 0x7F), 0x12);
    sms_debug_vdp_pos(s, &line, &cycle);
    CHECK_EQ(cycle, 160);
    sms_debug_out(s, 0x3F, 0x55), sms_debug_out(s, 0x3F, 0xF5);
    CHECK_EQ(sms_debug_in(s, 0x7F), hc_at(160));
    CHECK_EQ(hc_at(160), 0x6C);
    for (int i = 0; i < 14; i++) sms_debug_step(s); /* cycle 216: past $93 */
    sms_debug_out(s, 0x3F, 0x55), sms_debug_out(s, 0x3F, 0xF5);
    CHECK_EQ(sms_debug_in(s, 0x7F), 0xEB);
    CHECK_EQ(hc_at(216), 0xEB);
    sms_destroy(s);
}

/* The line interrupt: the counter counts down on lines 0-192 and reloads from register 10 on the rest; under 0 it
 * reloads and raises the interrupt. Reading the status takes it back. */
static void line_irqs(sms_t *s, bool seen[313]) {
    for (int line = 0; line < 262; line++) {
        to_line(s, line);
        seen[line] = s->z80.irq;
        sms_debug_in(s, 0xBF);
    }
}

TEST(sms_vdp_line_irq) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    bool seen[313];
    reg(s, 0, 0x14); /* M4, line interrupts on */
    reg(s, 10, 0);
    to_line(s, 200);
    sms_debug_in(s, 0xBF);
    line_irqs(s, seen);
    for (int line = 0; line < 262; line++) CHECK_EQ(seen[line], line <= 192);
    reg(s, 10, 31);
    to_line(s, 200);
    sms_debug_in(s, 0xBF);
    line_irqs(s, seen);
    for (int line = 0; line < 262; line++) CHECK_EQ(seen[line], line == 31 || line == 63 || line == 95 ||
                                                                    line == 127 || line == 159 || line == 191);
    /* a new register 10 counts from the next reload */
    to_line(s, 200);
    to_line(s, 40);
    sms_debug_in(s, 0xBF);
    reg(s, 10, 5);
    for (int line = 41; line < 80; line++) {
        to_line(s, line);
        seen[line] = s->z80.irq;
        sms_debug_in(s, 0xBF);
    }
    for (int line = 41; line < 80; line++) CHECK_EQ(seen[line], line == 63 || line == 69 || line == 75);
    /* switched off: no interrupt, the flag still pending for when it is switched on */
    reg(s, 0, 0x04);
    to_line(s, 90);
    CHECK(!s->z80.irq);
    reg(s, 0, 0x14);
    CHECK(s->z80.irq);
    sms_destroy(s);
}

/* The frame interrupt: the flag on line 193 ($C1) of the 192-line mode; the CPU enters at the first instruction
 * boundary at or after it. */
TEST(sms_vdp_frame_irq) {
    static const uint8_t code[] = {0xED, 0x56, 0xFB, 0x00, 0x18, 0xFD}; /* IM 1; EI; NOP; JR -3 */
    sms_t *s = smstu_boot(SMS_CONSOLE_SMS, code, sizeof code);
    reg(s, 1, 0x20);
    uint64_t flag = 193 * 228;
    while (sms_debug_reg(s, SMS_REG_PC) != 0x0038) {
        uint64_t at = sms_debug_cycles(s);
        sms_debug_step(s);
        if (sms_debug_reg(s, SMS_REG_PC) == 0x0038) {
            CHECK(at >= flag);
            CHECK(at < flag + 12);
        } else {
            CHECK(at < flag);
        }
    }
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x80);
    /* the 224-line mode: line 225 ($E1) */
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    reg(s, 0, 0x06);
    reg(s, 1, 0x10);
    to_line(s, 224);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x00);
    to_line(s, 225);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x80);
    sms_destroy(s);
}

TEST(sms_vdp_irq_level) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    to_line(s, 194);
    CHECK(!s->z80.irq); /* the flag is set, frame interrupts are off */
    reg(s, 1, 0x20);
    CHECK(s->z80.irq); /* on with the flag set: /INT at once */
    sms_debug_in(s, 0xBF);
    CHECK(!s->z80.irq);
    sms_destroy(s);
}

/* Review Focus 4: the display off for 100 frames, then on - one frame each time, its cycles every time. */
TEST(sms_vdp_display_off_frames) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    reg(s, 1, 0x00);
    sms_run_frame(s);
    uint64_t last = sms_debug_cycles(s);
    for (int f = 0; f < 110; f++) {
        if (f == 100) reg(s, 1, 0x40);
        sms_run_frame(s);
        uint64_t now = sms_debug_cycles(s);
        CHECK(now - last >= 59736 - 4 && now - last <= 59736 + 4);
        last = now;
    }
    CHECK_EQ(sms_debug_frames(s), 111);
    sms_destroy(s);
}

/* A status read whose I/O cycle falls one cycle before the frame flag's sees it clear; at that cycle, set. */
TEST(sms_vdp_port_access_synced) {
    uint64_t flag = 193 * 228;
    for (int early = 0; early < 2; early++) {
        sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
        s->cycles = flag - 11 - (uint64_t)early; /* IN A,($BF) reads at its T-state 11 */
        sms_debug_set_reg(s, SMS_REG_AF, 0);
        smstu_exec(s, (const uint8_t[]){0xDB, 0xBF}, 2);
        CHECK_EQ(sms_debug_reg(s, SMS_REG_AF) >> 8 & 0x80, early ? 0x00 : 0x80);
        sms_destroy(s);
    }
}

/* Review Focus 4: a game that switches to the 224-line mode on line 191 and back on line 207 meets neither frame end
 * (line 192 in the 192-line mode, 208 in the 224-line one); a frame still ends after its cycles. */
TEST(sms_vdp_mode_switch_frames) {
    static const uint8_t code[] = {
        0xDB, 0x7E, 0xFE, 0xBF, 0x28, 0x06, 0xFE, 0xCF, 0x28, 0x14, 0x18, 0xF4, /* IN A,($7E); CP; JR Z ... */
        0x3E, 0x06, 0xD3, 0xBF, 0x3E, 0x80, 0xD3, 0xBF, 0x3E, 0x10, 0xD3, 0xBF, 0x3E, 0x81, 0xD3, 0xBF, 0x18, 0xE2,
        0x3E, 0x04, 0xD3, 0xBF, 0x3E, 0x80, 0xD3, 0xBF, 0x3E, 0x00, 0xD3, 0xBF, 0x3E, 0x81, 0xD3, 0xBF, 0x18, 0xD0,
    };
    sms_t *s = smstu_boot(SMS_CONSOLE_SMS, code, sizeof code);
    sms_run_frame(s);
    uint64_t last = sms_debug_cycles(s);
    for (int f = 0; f < 5; f++) {
        sms_run_frame(s);
        uint64_t now = sms_debug_cycles(s);
        CHECK(now - last <= 59736 + 24);
        last = now;
    }
    CHECK_EQ(sms_debug_frames(s), 0); /* the frame end was never met */
    sms_destroy(s);
}
