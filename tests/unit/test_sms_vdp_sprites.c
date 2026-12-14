/* Mode 4 sprites: the attribute table, the end marker, the line a sprite starts on, the pattern half, 8 x 16, eight
 * a line and the overflow flag, collision, the shift, zoom, the left column, background priority, the 224-line mode
 * and the Game Gear's window. Charles MacDonald, "Sega Master System VDP documentation". */
#include <stdlib.h>

#include "smstestutil.h"
#include "test.h"

/* Mode 4, the display on, the name table at $3800 (all tile 0, colour 0), the attribute table at $3F00, sprite
 * patterns from $0000; the sprite palette's colour n is n + 0x20, the background's all 0. */
static sms_t *plain(sms_console_t c) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs everywhere */
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    s->vdp.reg[0] = 0x04, s->vdp.reg[1] = 0x40, s->vdp.reg[2] = 0xFF, s->vdp.reg[5] = 0xFF, s->vdp.reg[6] = 0xFB;
    for (int i = 0; i < 64; i++) s->vdp.vram[0x3F00 + i] = 0xE0; /* every sprite off the picture */
    for (int i = 0; i < 16; i++) s->vdp.cram[16 + i] = (uint8_t)(0x20 + i);
    static const char *const solid[8] = {"11111111", "11111111", "11111111", "11111111",
                                         "11111111", "11111111", "11111111", "11111111"};
    static const char *const two[8] = {"22222222", "22222222", "22222222", "22222222",
                                       "22222222", "22222222", "22222222", "22222222"};
    static const char *const edge[8] = {"30000003", "00000000", "00000000", "00000000",
                                        "00000000", "00000000", "00000000", "40000004"};
    smstu_tile(s, 1, solid);
    smstu_tile(s, 2, two);
    smstu_tile(s, 3, edge);
    return s;
}

static void sprite(sms_t *s, int n, int y, int x, int pattern) {
    s->vdp.vram[0x3F00 + n] = (uint8_t)y;
    s->vdp.vram[0x3F80 + n * 2] = (uint8_t)x;
    s->vdp.vram[0x3F81 + n * 2] = (uint8_t)pattern;
}

static uint16_t col(int c) { /* a Master System colour as BGR555 (2 bits a channel: 0, 10, 21, 31) */
    static const int level[4] = {0, 10, 21, 31};
    return (uint16_t)(level[c >> 4 & 3] << 10 | level[c >> 2 & 3] << 5 | level[c & 3]);
}

static uint16_t spr(int c) {
    return col(0x20 + c);
}

static void frames(sms_t *s, int n) {
    for (int i = 0; i < n; i++) sms_run_frame(s);
}

TEST(sms_sprite_table) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    sprite(s, 0, 10, 20, 3);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 20, 10), col(0)); /* a sprite starts on the line after its Y */
    CHECK_EQ(smstu_px(s, 20, 11), spr(3));
    CHECK_EQ(smstu_px(s, 21, 11), col(0)); /* colour 0 is clear */
    CHECK_EQ(smstu_px(s, 27, 11), spr(3));
    CHECK_EQ(smstu_px(s, 20, 18), spr(4));
    CHECK_EQ(smstu_px(s, 20, 19), col(0));
    CHECK_EQ(smstu_px(s, 28, 11), col(0));
    sprite(s, 0, 0xFC, 40, 1); /* Y $FC: lines 253-260, so the bottom five rows at the top of the picture */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 40, 4), spr(1));
    CHECK_EQ(smstu_px(s, 40, 5), col(0));
    sprite(s, 0, 50, 252, 1); /* the right edge clips */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 255, 51), spr(1));
    CHECK_EQ(smstu_px(s, 0, 51), col(0));
    sms_destroy(s);
}

/* Y = $D0 ends the list in the 192-line mode only. */
TEST(sms_sprite_end_marker) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    sprite(s, 0, 30, 10, 1);
    sprite(s, 1, 0xD0, 30, 1);
    sprite(s, 2, 30, 50, 1);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 10, 31), spr(1));
    CHECK_EQ(smstu_px(s, 50, 31), col(0));
    s->vdp.reg[0] = 0x06, s->vdp.reg[1] = 0x50; /* the 224-line mode: $D0 is a place like any other */
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 50, 31 - 16), spr(1)); /* the app shows lines 16-207 */
    sms_destroy(s);
}

/* Register 6 bit 2 picks patterns 256-511; 8 x 16 sprites (register 1 bit 1) ignore the pattern's bit 0. */
TEST(sms_sprite_patterns) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    static const char *const five[8] = {"55555555", "55555555", "55555555", "55555555",
                                        "55555555", "55555555", "55555555", "55555555"};
    smstu_tile(s, 257, five);
    sprite(s, 0, 20, 8, 1);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 8, 21), spr(1));
    s->vdp.reg[6] = 0xFF;
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 8, 21), spr(5));
    s->vdp.reg[6] = 0xFB;
    s->vdp.reg[1] = 0x42; /* 8 x 16: pattern 3 draws 2 then 3 */
    sprite(s, 0, 20, 8, 3);
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 8, 21), spr(2));
    CHECK_EQ(smstu_px(s, 8, 28), spr(2));
    CHECK_EQ(smstu_px(s, 8, 29), spr(3));
    CHECK_EQ(smstu_px(s, 8, 36), spr(4));
    CHECK_EQ(smstu_px(s, 8, 37), col(0));
    sms_destroy(s);
}

/* The first eight sprites of a line are drawn; a ninth sets the overflow flag (status bit 6) and is not drawn. The
 * lower-numbered sprite is in front. */
TEST(sms_sprite_eight_a_line) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    for (int n = 0; n < 9; n++) sprite(s, n, 40, n * 16, 1);
    frames(s, 2);
    for (int n = 0; n < 8; n++) CHECK_EQ(smstu_px(s, n * 16, 41), spr(1));
    CHECK_EQ(smstu_px(s, 128, 41), col(0));
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x60, 0x40); /* overflow, no collision */
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x60, 0); /* cleared by the read */
    for (int n = 0; n < 9; n++) sprite(s, n, n < 8 ? 40 : 60, n * 16, 1); /* eight a line: no overflow */
    frames(s, 1);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x40, 0);
    sms_destroy(s);
}

/* Two sprites' opaque pixels meeting set the collision flag (status bit 5); clear pixels do not. */
TEST(sms_sprite_collision) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    sprite(s, 0, 40, 100, 3); /* opaque at its x 0 and 7 only */
    sprite(s, 1, 40, 101, 3); /* opaque at 101 and 108: no pixel shared */
    frames(s, 2);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x20, 0);
    sprite(s, 1, 40, 107, 2); /* 107-114 against sprite 0's pixel at 107 */
    frames(s, 1);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x20, 0x20);
    CHECK_EQ(smstu_px(s, 107, 41), spr(3)); /* sprite 0 in front */
    CHECK_EQ(smstu_px(s, 108, 41), spr(2));
    sms_destroy(s);
}

/* Register 0 bit 3 moves every sprite 8 pixels left; zoom (register 1 bit 0) doubles every sprite both ways. */
TEST(sms_sprite_shift_and_zoom) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    sprite(s, 0, 40, 100, 3);
    s->vdp.reg[0] = 0x0C;
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 92, 41), spr(3));
    CHECK_EQ(smstu_px(s, 100, 41), col(0));
    s->vdp.reg[0] = 0x04, s->vdp.reg[1] = 0x41;
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 100, 41), spr(3));
    CHECK_EQ(smstu_px(s, 101, 41), spr(3));
    CHECK_EQ(smstu_px(s, 102, 41), col(0));
    CHECK_EQ(smstu_px(s, 114, 42), spr(3));
    CHECK_EQ(smstu_px(s, 115, 42), spr(3));
    CHECK_EQ(smstu_px(s, 100, 43), col(0)); /* row 1 of the pattern */
    CHECK_EQ(smstu_px(s, 100, 55), spr(4)); /* row 7, doubled: lines 55 and 56 */
    CHECK_EQ(smstu_px(s, 100, 56), spr(4));
    CHECK_EQ(smstu_px(s, 100, 57), col(0));
    sms_destroy(s);
}

/* The left column's blank hides sprites; a priority tile covers sprites where its pixel is not colour 0. */
TEST(sms_sprite_left_column_and_priority) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    sprite(s, 0, 40, 4, 1);
    s->vdp.reg[0] = 0x24;
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 7, 41), spr(0)); /* the backdrop: sprite palette colour 0 */
    CHECK_EQ(smstu_px(s, 8, 41), spr(1));
    s->vdp.reg[0] = 0x04;
    static const char *const half[8] = {"66660000", "66660000", "66660000", "66660000",
                                        "66660000", "66660000", "66660000", "66660000"};
    smstu_tile(s, 4, half);
    smstu_name(s, 1, 5, 4 | 0x1000);  /* x 8-15, lines 40-47: priority */
    smstu_name(s, 2, 5, 4);           /* x 16-23: no priority */
    s->vdp.cram[6] = 0x06;
    sprite(s, 0, 40, 8, 1);
    sprite(s, 1, 40, 16, 1);
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 8, 41), col(6));  /* the tile's pixel in front */
    CHECK_EQ(smstu_px(s, 12, 41), spr(1)); /* its colour 0: the sprite */
    CHECK_EQ(smstu_px(s, 16, 41), spr(1)); /* no priority: the sprite in front */
    sms_destroy(s);
}

/* The Game Gear's sprites are clipped to its window like the background. */
TEST(gg_sprite_window) {
    sms_t *s = plain(SMS_CONSOLE_GG);
    for (int i = 0; i < 64; i++) s->vdp.cram[i] = 0;
    s->vdp.cram[32 + 2] = 0x0F; /* sprite colour 1: red */
    sprite(s, 0, 30, 44, 1);    /* x 44-51, lines 31-38: window x 0-3, y 7-14 */
    sprite(s, 1, 10, 100, 1);   /* lines 11-18: above the window, still counted */
    sprite(s, 2, 10, 120, 1);
    for (int n = 3; n < 10; n++) sprite(s, n, 10, 130 + n * 10, 1);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 0, 7), 0x001F);
    CHECK_EQ(smstu_px(s, 3, 14), 0x001F);
    CHECK_EQ(smstu_px(s, 4, 7), 0);
    CHECK_EQ(smstu_px(s, 0, 15), 0);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x40, 0x40); /* nine sprites on lines 11-18, outside the window */
    sms_destroy(s);
}
