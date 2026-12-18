#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 11: windows, colour math, brightness, forced blank and the 256-wide picture. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

static void w16(snes_t *s, uint32_t reg, uint16_t v) {
    w(s, reg, (uint8_t)v);
    w(s, reg, (uint8_t)(v >> 8));
}

static void set_cg(snes_t *s, unsigned i, uint16_t c) {
    s->ppu.cgram[i * 2] = (uint8_t)c, s->ppu.cgram[i * 2 + 1] = (uint8_t)(c >> 8);
}

static uint16_t rgb(unsigned r, unsigned g, unsigned b) {
    return (uint16_t)(r | g << 5 | b << 10);
}

/* Mode 1 with BG1 and BG2 each a solid tile: BG1 colour 1 of palette 0 (= CGRAM 1), BG2 colour 1 of palette 1
 * (= CGRAM 17); the backdrop CGRAM 0. Nothing on either screen yet; the picture on at full brightness. */
static snes_t *scene(uint16_t back, uint16_t c1, uint16_t c2) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    set_cg(s, 0, back), set_cg(s, 1, c1), set_cg(s, 17, c2);
    uint8_t px[64];
    memset(px, 1, sizeof px);
    snestu_tile(s, 4, 1, px);
    w(s, 0x2100, 0x0F);
    w(s, 0x2105, 0x01);
    w(s, 0x2107, 0x40), w(s, 0x2108, 0x44);
    for (unsigned r = 0; r < 32; r++)
        for (unsigned c = 0; c < 32; c++) snestu_map(s, 0, c, r, 0x0001), snestu_map(s, 1, c, r, 0x0401);
    w16(s, 0x210E, 0x3FF), w16(s, 0x2110, 0x3FF);
    return s;
}

static bool in(int x, int l, int r) {
    return x >= l && x <= r;
}

TEST(snes_window_logic) {
    /* Window 1 = 40-99, window 2 = 80-159; BG1 masked on the main screen by both with each logic and invert. */
    for (int logic = 0; logic < 4; logic++)
        for (int inv = 0; inv < 4; inv++) {
            snes_t *s = scene(rgb(1, 2, 3), rgb(31, 0, 0), rgb(0, 31, 0));
            w(s, 0x2126, 40), w(s, 0x2127, 99), w(s, 0x2128, 80), w(s, 0x2129, 159);
            w(s, 0x2123, (uint8_t)(0x0A | (inv & 1) | (inv & 2) << 1));
            w(s, 0x212A, (uint8_t)logic);
            w(s, 0x212C, 0x01);
            w(s, 0x212E, 0x01);
            snes_run_frame(s);
            int bad = 0;
            for (int x = 0; x < 256; x++) {
                bool a = in(x, 40, 99) ^ (inv & 1), b = in(x, 80, 159) ^ (inv >> 1 & 1);
                bool win = logic == 0 ? a || b : logic == 1 ? a && b : logic == 2 ? a != b : a == b;
                uint16_t want = win ? rgb(1, 2, 3) : rgb(31, 0, 0);
                if (snestu_px(s, (unsigned)x, 50) != want) bad++;
            }
            if (bad) fprintf(stderr, "  logic %d invert %d: %d pixels\n", logic, inv, bad);
            CHECK_EQ(bad, 0);
            snes_destroy(s);
        }
    /* One window alone: the logic does not matter. A window whose left is past its right is empty. */
    snes_t *s = scene(rgb(1, 2, 3), rgb(31, 0, 0), rgb(0, 31, 0));
    w(s, 0x2126, 40), w(s, 0x2127, 99), w(s, 0x2128, 200), w(s, 0x2129, 100);
    w(s, 0x2123, 0x02), w(s, 0x212A, 0x01);
    w(s, 0x2124, 0x08); /* BG3 window 2 (empty): BG3 is not on any screen anyway */
    w(s, 0x212C, 0x01), w(s, 0x212E, 0x01);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 39, 10), rgb(31, 0, 0));
    CHECK_EQ(snestu_px(s, 40, 10), rgb(1, 2, 3));
    CHECK_EQ(snestu_px(s, 99, 10), rgb(1, 2, 3));
    CHECK_EQ(snestu_px(s, 100, 10), rgb(31, 0, 0));
    snes_destroy(s);
    /* The sub screen: BG2 masked by TSW inside window 1; colour math adds the sub screen to the backdrop. Where the
     * sub screen is clear its backdrop is the fixed colour (here black). */
    s = scene(rgb(1, 2, 3), rgb(31, 0, 0), rgb(0, 20, 0));
    w(s, 0x2126, 40), w(s, 0x2127, 99), w(s, 0x2123, 0x20);
    w(s, 0x212D, 0x02), w(s, 0x212F, 0x02);
    w(s, 0x2130, 0x02), w(s, 0x2131, 0x20);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 39, 10), rgb(1, 22, 3));
    CHECK_EQ(snestu_px(s, 40, 10), rgb(1, 2, 3));
    snes_destroy(s);
    /* The sprites' window (WOBJSEL bits 0-3, TMW bit 4). */
    s = scene(rgb(1, 2, 3), rgb(31, 0, 0), rgb(0, 20, 0));
    set_cg(s, 129, rgb(9, 9, 9));
    for (unsigned i = 0; i < 128; i++) s->ppu.oam[i * 4 + 1] = 0xE0;
    s->ppu.oam[0] = 36, s->ppu.oam[1] = 10, s->ppu.oam[2] = 1; /* tile 1: solid colour 1 */
    w(s, 0x2126, 40), w(s, 0x2127, 99), w(s, 0x2125, 0x02);
    w(s, 0x212C, 0x10), w(s, 0x212E, 0x10);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 39, 12), rgb(9, 9, 9));
    CHECK_EQ(snestu_px(s, 40, 12), rgb(1, 2, 3));
    snes_destroy(s);
}

static uint16_t one(snes_t *s) {
    snes_run_frame(s);
    uint16_t c = snestu_px(s, 128, 100);
    snes_destroy(s);
    return c;
}

TEST(snes_colour_math) {
    const uint16_t A = rgb(20, 10, 3), B = rgb(15, 3, 5);
    snes_t *s;
    /* Add the sub screen (clamped at 31), subtract (clamped at 0), half. */
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0x01);
    CHECK_EQ(one(s), rgb(31, 13, 8));
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0x81);
    CHECK_EQ(one(s), rgb(5, 7, 0));
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0x41);
    CHECK_EQ(one(s), rgb(17, 6, 4));
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0xC1);
    CHECK_EQ(one(s), rgb(2, 3, 0));
    /* The fixed colour (CGWSEL bit 1 clear), written a channel at a time. */
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x2131, 0x01);
    w(s, 0x2132, 0x20 | 4), w(s, 0x2132, 0x40 | 5), w(s, 0x2132, 0x80 | 6);
    CHECK_EQ(one(s), rgb(24, 15, 9));
    /* The sub screen clear: the fixed colour instead, and no half. */
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x2130, 2), w(s, 0x2131, 0x41), w(s, 0x2132, 0xE2);
    CHECK_EQ(one(s), rgb(22, 12, 5));
    /* The backdrop (CGADSUB bit 5); a layer whose bit is clear takes no math. */
    s = scene(A, A, B), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0x20);
    CHECK_EQ(one(s), rgb(31, 13, 8));
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0x3E);
    CHECK_EQ(one(s), A);
    /* Sprites: palettes 4-7 take math, 0-3 never. */
    for (int pal = 3; pal <= 4; pal++) {
        s = scene(0, A, B);
        set_cg(s, 128 + (unsigned)pal * 16 + 1, A);
        for (unsigned i = 0; i < 128; i++) s->ppu.oam[i * 4 + 1] = 0xE0;
        s->ppu.oam[0] = 124, s->ppu.oam[1] = 96, s->ppu.oam[2] = 1, s->ppu.oam[3] = (uint8_t)(pal << 1);
        w(s, 0x212C, 0x10), w(s, 0x212D, 2), w(s, 0x2130, 2), w(s, 0x2131, 0x10);
        CHECK_EQ(one(s), pal == 4 ? rgb(31, 13, 8) : A);
    }
    /* The colour window (window 1 = 100-199): clip to black inside it, math only outside it; half is not applied to a
     * pixel clipped to black. */
    for (int x = 0; x < 2; x++) {
        unsigned px = x ? 150 : 50;
        s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2);
        w(s, 0x2126, 100), w(s, 0x2127, 199), w(s, 0x2125, 0x20);
        w(s, 0x2130, 0x80 | 0x02), w(s, 0x2131, 0x41); /* clip inside, math always, half */
        snes_run_frame(s);
        CHECK_EQ(snestu_px(s, px, 10), x ? B : rgb(17, 6, 4));
        snes_destroy(s);
        s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2);
        w(s, 0x2126, 100), w(s, 0x2127, 199), w(s, 0x2125, 0x20);
        w(s, 0x2130, 0x10 | 0x02), w(s, 0x2131, 0x01); /* math inside the window only (prevented outside) */
        snes_run_frame(s);
        CHECK_EQ(snestu_px(s, px, 10), x ? rgb(31, 13, 8) : A);
        snes_destroy(s);
    }
    /* Always black, never math. */
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x2130, 0xC0);
    CHECK_EQ(one(s), 0);
    s = scene(0, A, B), w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2130, 0x32), w(s, 0x2131, 0x01);
    CHECK_EQ(one(s), A);
}

TEST(snes_brightness) {
    for (int b = 0; b < 16; b++) {
        snes_t *s = scene(0, rgb(31, 16, 1), 0);
        w(s, 0x212C, 1);
        w(s, 0x2100, (uint8_t)b);
        unsigned k = b ? (unsigned)b + 1 : 0;
        CHECK_EQ(one(s), rgb(31 * k / 16, 16 * k / 16, 1 * k / 16));
    }
}

TEST(snes_forced_blank) {
    snes_t *s = scene(rgb(5, 5, 5), rgb(31, 16, 1), 0);
    w(s, 0x212C, 1);
    w(s, 0x2100, 0x8F);
    for (int f = 0; f < 600; f++) snes_run_frame(s);
    CHECK_EQ(snes_debug_frames(s), 599); /* frames begun: the first began at power-on */
    for (unsigned y = 0; y < 224; y += 7)
        for (unsigned x = 0; x < 256; x += 5) CHECK_EQ(snestu_px(s, x, y), 0);
    w(s, 0x2100, 0x0F);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 10, 10), rgb(31, 16, 1));
    /* On at line 100's middle: line 101 (row 100) on is black. */
    snestu_go(s, 100, 600);
    w(s, 0x2100, 0x80);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 10, 99), rgb(31, 16, 1));
    CHECK_EQ(snestu_px(s, 10, 100), 0);
    snes_destroy(s);
}

static uint16_t avg(uint16_t a, uint16_t b) {
    uint16_t r = 0;
    for (int c = 0; c < 15; c += 5) r |= (uint16_t)((((a >> c) & 31) + ((b >> c) & 31)) / 2 << c);
    return r;
}

TEST(snes_hires_blend) {
    /* Mode 5: BG1's 16-wide tile in half-pixels; the sub screen gives the even ones, the main screen the odd ones. */
    snes_t *s = scene(0, 0, 0);
    for (unsigned i = 1; i < 16; i++) set_cg(s, i, rgb(i * 2 + 1, 31 - i, i));
    uint8_t px[64];
    for (unsigned i = 0; i < 64; i++) px[i] = (uint8_t)(i % 8 + 1);
    snestu_tile(s, 4, 1, px);
    for (unsigned i = 0; i < 64; i++) px[i] = (uint8_t)(i % 8 + 8);
    snestu_tile(s, 4, 2, px);
    w(s, 0x2105, 0x05);
    w(s, 0x212C, 1), w(s, 0x212D, 1);
    snes_run_frame(s);
    for (unsigned x = 0; x < 16; x++) {
        unsigned e = x * 2 % 16, o = (x * 2 + 1) % 16; /* half-pixels within the 16-wide tile */
        uint16_t ce = rgb(0, 0, 0), co = ce;
        unsigned ie = e < 8 ? e + 1 : e - 8 + 8, io = o < 8 ? o + 1 : o - 8 + 8;
        ce = (uint16_t)((s->ppu.cgram[ie * 2] | s->ppu.cgram[ie * 2 + 1] << 8) & 0x7FFF);
        co = (uint16_t)((s->ppu.cgram[io * 2] | s->ppu.cgram[io * 2 + 1] << 8) & 0x7FFF);
        CHECK_EQ(snestu_px(s, x, 20), avg(ce, co));
    }
    /* BG1 on the main screen only: the even halves show the backdrop. */
    w(s, 0x212D, 0);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 0, 20), avg(0, rgb(5, 29, 2)));
    snes_destroy(s);
    /* Pseudo hi-res (SETINI bit 3) in mode 1: main BG1 and sub BG2 averaged, rounding down per channel. */
    s = scene(0, rgb(31, 4, 7), rgb(2, 9, 0));
    w(s, 0x212C, 1), w(s, 0x212D, 2), w(s, 0x2133, 0x08);
    CHECK_EQ(one(s), rgb(16, 6, 3));
}

TEST(snes_interlace_field) {
    /* Mode 5 with interlace: screen row y shows BG row 2y + field (VOFS = -2). BG row r is colour (r & 7) + 1. */
    snes_t *s = scene(0, 0, 0);
    for (unsigned i = 1; i < 9; i++) set_cg(s, i, rgb(i * 3, i, 31 - i));
    uint8_t px[64];
    for (unsigned i = 0; i < 64; i++) px[i] = (uint8_t)(i / 8 + 1);
    snestu_tile(s, 4, 1, px), snestu_tile(s, 4, 2, px);
    w(s, 0x2105, 0x05);
    w16(s, 0x210E, 0x3FE);
    w(s, 0x212C, 1), w(s, 0x212D, 1);
    w(s, 0x2133, 0x01);
    int seen[2] = {0, 0};
    for (int f = 0; f < 4; f++) {
        snes_run_frame(s);
        unsigned field = s->io.field;
        seen[field]++;
        for (unsigned y = 0; y < 224; y += 3) {
            unsigned i = (y * 2 + field) % 8 + 1;
            CHECK_EQ(snestu_px(s, 5, y), rgb(i * 3, i, 31 - i));
        }
    }
    CHECK(seen[0] && seen[1]);
    snes_destroy(s);
    /* OBJ interlace (SETINI bit 1): a 16-tall sprite takes 8 lines, each showing sprite row 2n + field. */
    s = scene(0, 0, 0);
    for (unsigned i = 1; i < 9; i++) set_cg(s, 128 + i, rgb(i * 3, i, 31 - i));
    snestu_tile(s, 4, 0x40, px), snestu_tile(s, 4, 0x41, px), snestu_tile(s, 4, 0x50, px), snestu_tile(s, 4, 0x51, px);
    for (unsigned i = 0; i < 128; i++) s->ppu.oam[i * 4 + 1] = 0xE0;
    s->ppu.oam[0] = 20, s->ppu.oam[1] = 30, s->ppu.oam[2] = 0x40, s->ppu.oam[512] = 0x02; /* large: 16 x 16 */
    w(s, 0x212C, 0x10);
    w(s, 0x2133, 0x03);
    for (int f = 0; f < 2; f++) {
        snes_run_frame(s);
        unsigned field = s->io.field;
        for (unsigned n = 0; n < 8; n++) {
            unsigned r = (2 * n + field) % 8 + 1;
            CHECK_EQ(snestu_px(s, 22, 30 + n), rgb(r * 3, r, 31 - r));
        }
        CHECK_EQ(snestu_px(s, 22, 38), 0);
    }
    snes_destroy(s);
}

TEST(snes_overscan_239_middle) {
    /* Mode 0 BG1: BG row r has colour index (r >> 3) % 8 * 4 + r % 3 + 1. VOFS = -1: line L shows row L - 1. */
    for (int over = 0; over < 2; over++) {
        snes_t *s = scene(0, 0, 0);
        for (unsigned i = 0; i < 32; i++) set_cg(s, i, (uint16_t)(i * 0x21 + 1));
        uint8_t px[64];
        for (unsigned i = 0; i < 64; i++) px[i] = (uint8_t)((i / 8) % 3 + 1);
        snestu_tile(s, 2, 1, px);
        w(s, 0x2105, 0x00);
        w(s, 0x210B, 0x00);
        for (unsigned r = 0; r < 32; r++)
            for (unsigned c = 0; c < 32; c++) snestu_map(s, 0, c, r, (uint16_t)((r % 8) << 10 | 1));
        w(s, 0x212C, 1);
        w(s, 0x2133, (uint8_t)(over ? 0x04 : 0x00));
        snes_run_frame(s);
        snes_run_frame(s);
        int bad = 0;
        for (unsigned y = 0; y < 224; y++) {
            unsigned line = y + (over ? 8 : 1), r = line - 1;
            unsigned i = (r >> 3) % 8 * 4 + (r % 8) % 3 + 1;
            if (snestu_px(s, 30, y) != (uint16_t)(i * 0x21 + 1)) bad++;
        }
        if (bad) fprintf(stderr, "  overscan %d: %d rows\n", over, bad);
        CHECK_EQ(bad, 0);
        snes_destroy(s);
    }
}
