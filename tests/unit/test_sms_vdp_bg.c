/* Mode 4 backgrounds: the name table, flips, the palettes, the scroll registers and their locks, the left column, the
 * backdrop, a split screen, the 224-line mode and the Game Gear's window. Each line is drawn at its start, from the
 * registers and memory as they stand then. */
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs everywhere */
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    /* mode 4, the display on, the name table at $3800, the backdrop colour 0 */
    s->vdp.reg[0] = 0x04, s->vdp.reg[1] = 0x40, s->vdp.reg[2] = 0xFF;
    return s;
}

static uint16_t bgr(int r, int g, int b) {
    return (uint16_t)(b << 10 | g << 5 | r);
}

/* The Master System's 6-bit colours: 2 bits a channel, as 0, 10, 21, 31. */
static uint16_t sms_colour(uint8_t c) {
    static const int level[4] = {0, 10, 21, 31};
    return bgr(level[c & 3], level[c >> 2 & 3], level[c >> 4 & 3]);
}

static void frames(sms_t *s, int n) {
    for (int i = 0; i < n; i++) sms_run_frame(s);
}

TEST(sms_vdp_colours) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    static const uint8_t c[16] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x08, 0x0C, 0x10, 0x20, 0x30, 0x3F, 0x15, 0x2A, 0x05, 0x11, 0x33};
    for (int i = 0; i < 16; i++) s->vdp.cram[i] = c[i];
    static const char *const rows[8] = {"01234567", "89abcdef", "01234567", "89abcdef",
                                        "01234567", "89abcdef", "01234567", "89abcdef"};
    smstu_tile(s, 1, rows);
    smstu_name(s, 0, 0, 1);
    frames(s, 2);
    for (int x = 0; x < 8; x++) {
        CHECK_EQ(smstu_px(s, x, 0), sms_colour(c[x]));
        CHECK_EQ(smstu_px(s, x, 1), sms_colour(c[x + 8]));
    }
    CHECK_EQ(sms_colour(0x3F), 0x7FFF);
    CHECK_EQ(smstu_px(s, 8, 0), sms_colour(c[0])); /* tile 0: all colour 0 */
    sms_destroy(s);
}

TEST(sms_vdp_bg_entries) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    for (int i = 0; i < 32; i++) s->vdp.cram[i] = (uint8_t)(i < 16 ? i : 0x30 | (i & 15));
    static const char *const rows[8] = {"12000000", "00000000", "00000000", "00000000",
                                        "00000000", "00000000", "00000000", "00000034"};
    smstu_tile(s, 0x101, rows); /* pattern 257: bit 8 of the entry */
    smstu_name(s, 1, 0, 0x101);
    smstu_name(s, 2, 0, 0x101 | 0x200);          /* H flip */
    smstu_name(s, 3, 0, 0x101 | 0x400);          /* V flip */
    smstu_name(s, 4, 0, 0x101 | 0x800);          /* the sprite palette */
    smstu_name(s, 5, 0, 0x101 | 0x1000);         /* priority */
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 8, 0), sms_colour(1));
    CHECK_EQ(smstu_px(s, 9, 0), sms_colour(2));
    CHECK_EQ(smstu_px(s, 15, 7), sms_colour(4));
    CHECK_EQ(smstu_px(s, 23, 0), sms_colour(1)); /* H flip: the left pixel on the right */
    CHECK_EQ(smstu_px(s, 22, 0), sms_colour(2));
    CHECK_EQ(smstu_px(s, 24, 7), sms_colour(1)); /* V flip: the top row at the bottom */
    CHECK_EQ(smstu_px(s, 31, 0), sms_colour(4));
    CHECK_EQ(smstu_px(s, 32, 0), sms_colour(0x31)); /* colour 1 of the sprite palette */
    /* the priority is kept for the sprites (line 0, drawn at its start), where the tile's pixel is not colour 0 */
    int line, cycle;
    sms_debug_vdp_pos(s, &line, &cycle);
    while (line != 0) sms_debug_step(s), sms_debug_vdp_pos(s, &line, &cycle);
    CHECK_EQ(s->vdp.prio[40], 1);
    CHECK_EQ(s->vdp.prio[41], 1);
    CHECK_EQ(s->vdp.prio[42], 0);
    CHECK_EQ(s->vdp.prio[8], 0);
    sms_destroy(s);
}

static void stripes(sms_t *s) {
    /* tile 1 colour 1 in its left pixel only; tile 2 all colour 2; every row of the name table: tile (column & 1) + 1,
     * row 1 all tile 3 */
    static const char *const one[8] = {"10000000", "10000000", "10000000", "10000000",
                                       "10000000", "10000000", "10000000", "10000000"};
    static const char *const two[8] = {"22222222", "22222222", "22222222", "22222222",
                                       "22222222", "22222222", "22222222", "22222222"};
    static const char *const three[8] = {"33333333", "33333333", "33333333", "33333333",
                                         "33333333", "33333333", "33333333", "33333333"};
    smstu_tile(s, 1, one);
    smstu_tile(s, 2, two);
    smstu_tile(s, 3, three);
    for (int row = 0; row < 28; row++)
        for (int col = 0; col < 32; col++) smstu_name(s, col, row, row == 1 ? 3 : (uint16_t)((col & 1) + 1));
    for (int i = 0; i < 32; i++) s->vdp.cram[i] = (uint8_t)(i + 1);
}

TEST(sms_vdp_scroll) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    stripes(s);
    s->vdp.reg[8] = 3; /* the picture moves right by 3 */
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 3, 0), sms_colour(2)); /* column 0's left pixel */
    CHECK_EQ(smstu_px(s, 4, 0), sms_colour(1));
    CHECK_EQ(smstu_px(s, 11, 0), sms_colour(3)); /* column 1: tile 2 */
    CHECK_EQ(smstu_px(s, 0, 0), sms_colour(3));  /* column 31 (tile 2) wraps in from the left */
    s->vdp.reg[8] = 0;
    s->vdp.reg[9] = 8; /* row 1 on line 0 */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 0), sms_colour(4));
    CHECK_EQ(smstu_px(s, 0, 8), sms_colour(2));
    s->vdp.reg[9] = 220; /* the 192-line mode wraps at 224: line 4 is row 0 */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 3), sms_colour(2)); /* row 27 */
    CHECK_EQ(smstu_px(s, 0, 4), sms_colour(2)); /* row 0 */
    CHECK_EQ(smstu_px(s, 0, 12), sms_colour(4)); /* row 1 */
    sms_destroy(s);
}

TEST(sms_vdp_scroll_locks) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    stripes(s);
    s->vdp.reg[0] = 0x44; /* the top two rows keep still sideways */
    s->vdp.reg[8] = 8;
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 0, 15), sms_colour(4)); /* row 1 unscrolled */
    CHECK_EQ(smstu_px(s, 8, 0), sms_colour(3));  /* column 1 unscrolled: tile 2 */
    CHECK_EQ(smstu_px(s, 8, 16), sms_colour(2)); /* line 16 scrolled: column 0's tile 1 */
    s->vdp.reg[0] = 0x84; /* the right eight columns keep still up and down */
    s->vdp.reg[8] = 0;
    s->vdp.reg[9] = 8;
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 191, 0), sms_colour(4)); /* scrolled: row 1 */
    CHECK_EQ(smstu_px(s, 192, 0), sms_colour(2)); /* unscrolled: row 0, column 24 (tile 1) */
    sms_destroy(s);
}

TEST(sms_vdp_left_column_and_backdrop) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    stripes(s);
    s->vdp.reg[0] = 0x24; /* the left column blank */
    s->vdp.reg[7] = 0x05; /* the backdrop: sprite palette colour 5 */
    frames(s, 2);
    for (int x = 0; x < 8; x++) CHECK_EQ(smstu_px(s, x, 0), sms_colour(0x16));
    CHECK_EQ(smstu_px(s, 8, 0), sms_colour(3));
    s->vdp.reg[1] = 0x00; /* the display off: the backdrop everywhere */
    frames(s, 1);
    for (int y = 0; y < 192; y += 37)
        for (int x = 0; x < 256; x += 13) CHECK_EQ(smstu_px(s, x, y), sms_colour(0x16));
    sms_destroy(s);
}

/* A scroll change between two lines shows from the next line: the split screen. */
TEST(sms_vdp_split_screen) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    stripes(s);
    frames(s, 1);
    int line, cycle;
    sms_debug_vdp_pos(s, &line, &cycle);
    while (line != 100) sms_debug_step(s), sms_debug_vdp_pos(s, &line, &cycle);
    for (int i = 0; i < 20; i++) sms_debug_step(s); /* the middle of line 100 */
    sms_debug_out(s, 0xBF, 8), sms_debug_out(s, 0xBF, 0x88);
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 8, 100), sms_colour(3)); /* unscrolled */
    CHECK_EQ(smstu_px(s, 8, 101), sms_colour(2)); /* scrolled by 8 */
    sms_destroy(s);
}

/* The 224-line mode draws 224 lines; the app shows the middle 192 (lines 16-207). Its name table is 32 x 32 at
 * (register 2 bits 2-3) << 10 | $0700. */
TEST(sms_vdp_224_lines) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    s->vdp.reg[0] = 0x06;
    s->vdp.reg[1] = 0x50;
    s->vdp.reg[2] = 0xFF; /* $3700 */
    static const char *const three[8] = {"33333333", "33333333", "33333333", "33333333",
                                         "33333333", "33333333", "33333333", "33333333"};
    smstu_tile(s, 3, three);
    for (int i = 0; i < 32; i++) s->vdp.cram[i] = (uint8_t)(i + 1);
    uint16_t entry = 3;
    s->vdp.vram[0x3700 + 2 * 32 * 2] = (uint8_t)entry; /* row 2, column 0: lines 16-23 */
    s->vdp.vram[0x3700 + 27 * 32 * 2 + 2] = (uint8_t)entry; /* row 27, column 1: lines 216-223, not shown */
    frames(s, 3);
    CHECK_EQ(sms_height(s), 192);
    CHECK_EQ(smstu_px(s, 0, 0), sms_colour(4));
    CHECK_EQ(smstu_px(s, 0, 8), sms_colour(1));
    CHECK_EQ(smstu_px(s, 8, 191), sms_colour(1));
    sms_destroy(s);
}

/* The Game Gear shows x 48-207, y 24-167 of its 256 x 192 picture, in 12-bit colours (4 bits a channel). */
TEST(gg_window) {
    sms_t *s = plain(SMS_CONSOLE_GG);
    static const char *const one[8] = {"10000000", "00000000", "00000000", "00000000",
                                       "00000000", "00000000", "00000000", "00000000"};
    smstu_tile(s, 1, one);
    smstu_name(s, 6, 3, 1); /* x 48, y 24: the window's corner */
    s->vdp.cram[2] = 0x1F, s->vdp.cram[3] = 0x08; /* colour 1: R 15, G 1, B 8 */
    s->vdp.cram[0] = 0x00, s->vdp.cram[1] = 0x00;
    frames(s, 2);
    CHECK_EQ(sms_width(s), 160);
    CHECK_EQ(smstu_px(s, 0, 0), bgr(31, 2, 17));
    CHECK_EQ(smstu_px(s, 1, 0), 0);
    CHECK_EQ(smstu_px(s, 0, 1), 0);
    sms_destroy(s);
}

/* The vertical scroll is taken once a frame, as the active picture starts (Charles MacDonald's VDP notes: register 9
 * cannot change during the active display; a write shows from the next frame) - final review, 2026-12-14. */
TEST(sms_vdp_vscroll_latched) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    stripes(s);
    frames(s, 1);
    int line, cycle;
    sms_debug_vdp_pos(s, &line, &cycle);
    while (line != 4) sms_debug_step(s), sms_debug_vdp_pos(s, &line, &cycle);
    sms_debug_out(s, 0xBF, 8), sms_debug_out(s, 0xBF, 0x89); /* register 9 = 8 at line 4 */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 8), sms_colour(4));  /* row 1 still at lines 8-15 this frame */
    CHECK_EQ(smstu_px(s, 0, 16), sms_colour(2)); /* row 2 */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 0), sms_colour(4));  /* the next frame: scrolled by 8, row 1 at the top */
    CHECK_EQ(smstu_px(s, 0, 8), sms_colour(2));
    sms_destroy(s);
}
