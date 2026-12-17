/* The other TV system and the taller modes, end to end: PAL frames of 313 lines and 71,364 cycles, the frame
 * interrupt's line in each mode, the 240-line mode's shown lines, a mode switch in the middle of a frame, and an NTSC
 * scene whose picture and sound are the same as before this task. */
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

static void to_line(sms_t *s, int line) {
    for (int i = 0; i < 400000 && line_of(s) != line; i++) sms_debug_step(s);
}

TEST(sms_pal_frame_cycles) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_PAL);
    sms_run_frame(s); /* power-on's short first frame */
    uint64_t start = sms_debug_cycles(s);
    for (int f = 0; f < 60; f++) sms_run_frame(s);
    uint64_t ran = sms_debug_cycles(s) - start;
    CHECK(ran >= 60u * 71364 - 4 && ran <= 60u * 71364 + 4);
    int lines = 0, last = line_of(s);
    for (int i = 0; i < 71364 / 4; i++) {
        sms_debug_step(s);
        if (line_of(s) != last) lines++, last = line_of(s);
    }
    CHECK_EQ(lines, 313);
    CHECK(sms_fps(s) > 49.7014 && sms_fps(s) < 49.7016);
    sms_destroy(s);
}

/* The frame flag comes on the line after the picture: 193, 225 or 241. */
TEST(sms_pal_frame_irq_line) {
    static const struct {
        uint8_t r0, r1;
        int h;
    } modes[] = {{0x04, 0x40, 192}, {0x06, 0x50, 224}, {0x06, 0x48, 240}};
    for (int m = 0; m < 3; m++) {
        sms_t *s = plain(SMS_CONSOLE_SMS, SMS_PAL);
        reg(s, 0, modes[m].r0);
        reg(s, 1, modes[m].r1);
        to_line(s, modes[m].h);
        CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0);
        to_line(s, modes[m].h + 1);
        CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x80);
        sms_destroy(s);
    }
}

/* The 240-line mode draws 240 lines; the app shows the middle 192 (lines 24-215), as for the 224-line mode. */
TEST(sms_pal_240_mode) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_PAL);
    s->vdp.reg[0] = 0x06, s->vdp.reg[1] = 0x48, s->vdp.reg[2] = 0xFF; /* names at $3700 */
    static const char *const three[8] = {"33333333", "33333333", "33333333", "33333333",
                                         "33333333", "33333333", "33333333", "33333333"};
    smstu_tile(s, 3, three);
    for (int i = 0; i < 32; i++) s->vdp.cram[i] = (uint8_t)(i + 1);
    s->vdp.vram[0x3700 + 3 * 64] = 3;       /* row 3, column 0: lines 24-31 */
    s->vdp.vram[0x3700 + 26 * 64 + 2] = 3;  /* row 26, column 1: lines 208-215 */
    s->vdp.vram[0x3700 + 27 * 64 + 4] = 3;  /* row 27, column 2: lines 216-223, not shown */
    for (int f = 0; f < 3; f++) sms_run_frame(s);
    CHECK_EQ(sms_vdp_height(s), 240);
    uint16_t tile = smstu_px(s, 0, 0), blank = smstu_px(s, 0, 8);
    CHECK(tile != blank);
    CHECK_EQ(smstu_px(s, 8, 191), tile);
    CHECK_EQ(smstu_px(s, 16, 191), blank);
    sms_destroy(s);
}

/* 192 -> 224 lines at line 100: the counters follow the new mode at once, the frame still ends, no line is drawn
 * out of bounds (the sanitizer build is the judge), and the next frames run whole. */
TEST(sms_mode_switch_mid_frame) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    reg(s, 0, 0x04), reg(s, 1, 0x40);
    sms_run_frame(s);
    to_line(s, 100);
    reg(s, 0, 0x06), reg(s, 1, 0x50);
    to_line(s, 230);
    CHECK_EQ(sms_debug_in(s, 0x7E), 230); /* 224-line NTSC: no jump before line 235 */
    uint64_t frames = sms_debug_frames(s);
    for (int f = 0; f < 3; f++) sms_run_frame(s);
    CHECK_EQ(sms_debug_frames(s), frames + 3);
    reg(s, 1, 0x40); /* and back */
    for (int f = 0; f < 3; f++) sms_run_frame(s);
    CHECK_EQ(sms_debug_frames(s), frames + 6);
    sms_destroy(s);
}

/* An NTSC scene (mode 4, a scrolling tile, a sprite, a tone) gives the picture and sound it gave before this task. */
static uint64_t fnv(uint64_t h, const void *data, size_t n) {
    const uint8_t *p = data;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

TEST(sms_ntsc_unchanged) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    reg(s, 0, 0x04), reg(s, 1, 0x40), reg(s, 2, 0xFF), reg(s, 5, 0xFF), reg(s, 6, 0xFB);
    static const char *const tile[8] = {"12345678", "9abcdef1", "12345678", "9abcdef1",
                                        "12345678", "9abcdef1", "12345678", "9abcdef1"};
    smstu_tile(s, 1, tile);
    smstu_name(s, 3, 4, 1);
    for (int i = 0; i < 32; i++) s->vdp.cram[i] = (uint8_t)(i * 2 + 1);
    s->vdp.vram[0x3F00] = 50, s->vdp.vram[0x3F01] = 0xD0, s->vdp.vram[0x3F80] = 60, s->vdp.vram[0x3F81] = 1;
    sms_debug_out(s, 0x7F, 0x80 | 0x0E), sms_debug_out(s, 0x7F, 0x08), sms_debug_out(s, 0x7F, 0x92);
    uint64_t pic = 0xCBF29CE484222325ull, snd = pic;
    int16_t buf[4096];
    for (int f = 0; f < 30; f++) {
        s->vdp.reg[8] = (uint8_t)f;
        sms_run_frame(s);
        pic = fnv(pic, sms_framebuffer(s), 256 * 192 * 2);
        size_t n = sms_audio_read(s, buf, 2048);
        snd = fnv(snd, buf, n * 4);
    }
    CHECK_EQ(pic, 0xa00d2d3deb375c25ull); /* recorded before Task 11 (commit 3bcb3e1) */
    CHECK_EQ(snd, 0x768c040f4c25629dull); /* re-pinned after the output's DC block (final review, 2026-12-14) */
    sms_destroy(s);
}
