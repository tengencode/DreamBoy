/* The TMS9918's legacy modes (the SG-1000, and a Master System with mode 4 off): Graphics I and II, Text, Multicolor,
 * their sprites, the fifth-sprite flag and number, collision, the early clock, the backdrop. TI's TMS9918A data
 * manual; the Master System's colours for them from Charles MacDonald's VDP notes (sms_legacy_palette). */
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

extern const uint16_t sms_tms_palette[16];
extern const uint16_t sms_legacy_palette[16];

/* Graphics I: names at $3800, colours at $2000, patterns at $0000, sprites at $3B00 with patterns at $1800; the
 * display on; the backdrop dark blue (4). */
static sms_t *plain(sms_console_t c) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs everywhere */
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    uint8_t *r = s->vdp.reg;
    r[0] = 0x00, r[1] = 0x40, r[2] = 0x0E, r[3] = 0x80, r[4] = 0x00, r[5] = 0x76, r[6] = 0x03, r[7] = 0x04;
    s->vdp.vram[0x3B00] = 0xD0; /* no sprites */
    return s;
}

static void frames(sms_t *s, int n) {
    for (int i = 0; i < n; i++) sms_run_frame(s);
}

static uint16_t tms(int c) {
    return sms_tms_palette[c];
}

static void name(sms_t *s, int col, int row, uint8_t n) {
    s->vdp.vram[0x3800 + row * 32 + col] = n;
}

static void sprite(sms_t *s, int n, int y, int x, int pattern, int colour) {
    uint8_t *a = &s->vdp.vram[0x3B00 + n * 4];
    a[0] = (uint8_t)y, a[1] = (uint8_t)x, a[2] = (uint8_t)pattern, a[3] = (uint8_t)colour;
}

TEST(sg_graphics1) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    s->vdp.vram[9 * 8] = 0xF0;     /* pattern 9, row 0: the left four pixels set */
    s->vdp.vram[0x2001] = 0x6A;    /* patterns 8-15: dark red on dark yellow */
    name(s, 0, 0, 9);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 0, 0), tms(6));
    CHECK_EQ(smstu_px(s, 3, 0), tms(6));
    CHECK_EQ(smstu_px(s, 4, 0), tms(10));
    CHECK_EQ(smstu_px(s, 0, 1), tms(10)); /* row 1: nothing set */
    CHECK_EQ(smstu_px(s, 8, 0), tms(4));  /* pattern 0, colours 0 / 0: transparent, the backdrop */
    s->vdp.reg[1] = 0x00; /* the display off: the backdrop */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 0), tms(4));
    sms_destroy(s);
}

/* Graphics II: the pattern and colour tables in three, one per third of the screen, under register 3 / 4's masks. */
TEST(sg_graphics2) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    s->vdp.reg[0] = 0x02, s->vdp.reg[3] = 0xFF, s->vdp.reg[4] = 0x03;
    s->vdp.vram[5 * 8] = 0xFF, s->vdp.vram[0x2000 + 5 * 8] = 0x20;                  /* third 0: all medium green */
    s->vdp.vram[0x800 + 5 * 8] = 0x0F, s->vdp.vram[0x2800 + 5 * 8] = 0x3C;          /* third 1: dark green, light green */
    name(s, 0, 0, 5);
    name(s, 0, 8, 5);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 0, 0), tms(2));
    CHECK_EQ(smstu_px(s, 0, 64), tms(12));
    CHECK_EQ(smstu_px(s, 4, 64), tms(3));
    s->vdp.reg[4] = 0x00; /* the pattern mask takes the third away: third 1 uses third 0's patterns */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 64), tms(3));
    s->vdp.reg[3] = 0x9F; /* and the colour mask: third 0's colours too */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 0, 64), tms(2));
    sms_destroy(s);
}

/* Text: 40 x 24 cells of 6 pixels, the colours from register 7, an 8-pixel border on each side. */
TEST(sg_text) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    s->vdp.reg[1] = 0x50, s->vdp.reg[7] = 0xF4;
    s->vdp.vram[8] = 0x84; /* pattern 1, row 0: pixels 0 and 5 */
    s->vdp.vram[0x3800] = 1;
    s->vdp.vram[0x3800 + 39] = 1;
    s->vdp.vram[0x3800 + 40] = 1; /* row 1, column 0 */
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 7, 0), tms(4));
    CHECK_EQ(smstu_px(s, 8, 0), tms(15));
    CHECK_EQ(smstu_px(s, 9, 0), tms(4));
    CHECK_EQ(smstu_px(s, 13, 0), tms(15));
    CHECK_EQ(smstu_px(s, 14, 0), tms(4));
    CHECK_EQ(smstu_px(s, 8 + 39 * 6, 0), tms(15));
    CHECK_EQ(smstu_px(s, 8, 8), tms(15));
    CHECK_EQ(smstu_px(s, 248, 0), tms(4));
    sms_destroy(s);
}

/* Multicolor: each name's pattern gives 4 x 4 blocks; two bytes per row of names, chosen by the row (mod 4). */
TEST(sg_multicolor) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    s->vdp.reg[1] = 0x48;
    s->vdp.vram[2 * 8] = 0x6A, s->vdp.vram[2 * 8 + 1] = 0x3F; /* rows 0, 4, 8, ...: lines 0-3 and 4-7 */
    s->vdp.vram[2 * 8 + 2] = 0xD5;                            /* rows 1, 5, ...: lines 0-3 */
    name(s, 0, 0, 2);
    name(s, 0, 1, 2);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 0, 0), tms(6));
    CHECK_EQ(smstu_px(s, 4, 3), tms(10));
    CHECK_EQ(smstu_px(s, 0, 4), tms(3));
    CHECK_EQ(smstu_px(s, 7, 7), tms(15));
    CHECK_EQ(smstu_px(s, 0, 8), tms(13));
    CHECK_EQ(smstu_px(s, 4, 8), tms(5));
    sms_destroy(s);
}

/* 32 sprites; Y = $D0 ends the list; a sprite starts on the line after its Y; colour 0 is clear; the early clock bit
 * moves it 32 pixels left; 16 x 16 takes four patterns; magnified doubles it. */
TEST(sg_sprites) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    memset(&s->vdp.vram[0x1800 + 8], 0xFF, 8); /* sprite pattern 1: solid */
    sprite(s, 0, 10, 20, 1, 9);
    sprite(s, 1, 10, 40, 1, 0);    /* colour 0: clear */
    sprite(s, 2, 10, 60, 1, 0x85); /* the early clock: x 28 */
    sprite(s, 3, 0xD0, 0, 1, 15);
    sprite(s, 4, 50, 0, 1, 15);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 20, 10), tms(4));
    CHECK_EQ(smstu_px(s, 20, 11), tms(9));
    CHECK_EQ(smstu_px(s, 27, 18), tms(9));
    CHECK_EQ(smstu_px(s, 28, 11), tms(5));
    CHECK_EQ(smstu_px(s, 40, 11), tms(4));
    CHECK_EQ(smstu_px(s, 60, 11), tms(4));
    CHECK_EQ(smstu_px(s, 0, 51), tms(4)); /* after the end marker */
    /* 16 x 16: patterns 4-7 (the pattern's low 2 bits ignored), left half 4 / 5, right half 6 / 7 */
    s->vdp.reg[1] = 0x42;
    s->vdp.vram[0x1800 + 4 * 8] = 0x80;      /* top left */
    s->vdp.vram[0x1800 + 5 * 8 + 7] = 0x01;  /* bottom left, its last row */
    s->vdp.vram[0x1800 + 6 * 8] = 0x01;      /* top right */
    sprite(s, 0, 100, 100, 5, 8);
    sprite(s, 1, 0xD0, 0, 0, 0);
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 100, 101), tms(8));
    CHECK_EQ(smstu_px(s, 115, 101), tms(8));
    CHECK_EQ(smstu_px(s, 107, 116), tms(8));
    CHECK_EQ(smstu_px(s, 101, 101), tms(4));
    s->vdp.reg[1] = 0x43; /* magnified: 32 x 32 */
    frames(s, 1);
    CHECK_EQ(smstu_px(s, 100, 101), tms(8));
    CHECK_EQ(smstu_px(s, 101, 102), tms(8));
    CHECK_EQ(smstu_px(s, 102, 101), tms(4));
    CHECK_EQ(smstu_px(s, 130, 101), tms(8));
    CHECK_EQ(smstu_px(s, 131, 102), tms(8));
    sms_destroy(s);
}

/* Four sprites a line; the fifth sets status bit 6 and its number in bits 0-4 and is not drawn. Two sprites' set
 * pattern bits meeting set the collision flag (bit 5), even in colour 0. */
TEST(sg_sprite_limits) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    memset(&s->vdp.vram[0x1800 + 8], 0xFF, 8);
    for (int n = 0; n < 6; n++) sprite(s, n, 40, n * 20, 1, 15);
    sprite(s, 6, 0xD0, 0, 0, 0);
    frames(s, 2);
    for (int n = 0; n < 4; n++) CHECK_EQ(smstu_px(s, n * 20, 41), tms(15));
    CHECK_EQ(smstu_px(s, 80, 41), tms(4));
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x7F, 0x40 | 4);
    sprite(s, 4, 80, 10, 1, 0); /* lines 81-88: colour 0 (clear), its pattern still collides */
    sprite(s, 5, 80, 14, 1, 7);
    frames(s, 1);
    uint8_t st = sms_debug_in(s, 0xBF);
    CHECK_EQ(st & 0x40, 0);
    CHECK_EQ(st & 0x20, 0x20);
    CHECK_EQ(smstu_px(s, 12, 81), tms(4)); /* sprite 4 is clear */
    CHECK_EQ(smstu_px(s, 14, 81), tms(7));
    sms_destroy(s);
}

/* A Master System with mode 4 off shows the legacy modes in its own fixed colours. */
TEST(sms_legacy_mode_colours) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    s->vdp.vram[9 * 8] = 0xF0;
    s->vdp.vram[0x2001] = 0x6A;
    name(s, 0, 0, 9);
    frames(s, 2);
    CHECK_EQ(smstu_px(s, 0, 0), sms_legacy_palette[6]);
    CHECK_EQ(smstu_px(s, 4, 0), sms_legacy_palette[10]);
    CHECK_EQ(smstu_px(s, 8, 0), sms_legacy_palette[4]);
    sms_destroy(s);
}
