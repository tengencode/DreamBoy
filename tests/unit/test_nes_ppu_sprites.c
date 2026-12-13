/* The picture chip's sprites (NESdev wiki: "PPU sprite evaluation", "PPU rendering", "PPU OAM", "PPU sprite
 * priority", "PPU registers"): secondary OAM, the evaluation with its overflow bug, the fetches, the pixels and
 * sprite 0 hit. Scenes are built in CHR-RAM and OAM with rendering off; then whole frames, or single dots, run. */
#include <stdlib.h>
#include <string.h>

#include "nestestutil.h"
#include "test.h"

enum { BACKDROP = 0x0F, BG1 = 0x16 };

static const char *solid1[8] = {"11111111", "11111111", "11111111", "11111111",
                                "11111111", "11111111", "11111111", "11111111"};
static const char *solid2[8] = {"22222222", "22222222", "22222222", "22222222",
                                "22222222", "22222222", "22222222", "22222222"};
/* Row 0: colours 1, 2, 3 from the left; row 7: colour 3 at the right. */
static const char *corner[8] = {"12300000", "00000000", "00000000", "00000000",
                                "00000000", "00000000", "00000000", "00000003"};
static const char *right_col[8] = {"00000001", "00000001", "00000001", "00000001",
                                   "00000001", "00000001", "00000001", "00000001"};

/* Sprite palette p (0-3, i.e. palettes 4-7), colour c (1-3). */
static uint8_t spr_colour(int p, int c) {
    return (uint8_t)(0x21 + p * 3 + c - 1);
}

static void vram(nes_t *n, uint16_t addr, uint8_t v) {
    nes_ppu_write(n, 0x2006, (uint8_t)(addr >> 8));
    nes_ppu_write(n, 0x2006, (uint8_t)addr);
    nes_ppu_write(n, 0x2007, v);
}

/* Table 0: tile 1 solid (the background), sprite tiles $10 corner, $11 empty, $12 solid, $13 right column; table 1:
 * $10 solid colour 1, $11 solid colour 2. Nametable 0: columns 0-15 tile 1, 16-31 tile 0 (transparent), or all
 * tile 1. OAM all $F0 (off screen). */
static nes_t *scene(bool all_opaque) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 0, 0, 0, &size);
    rom[16] = 0x4C, rom[17] = 0x00, rom[18] = 0x80; /* JMP $8000 */
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    nestu_tile(n, 0, 1, solid1);
    nestu_tile(n, 0, 0x10, corner);
    nestu_tile(n, 0, 0x12, solid1);
    nestu_tile(n, 0, 0x13, right_col);
    nestu_tile(n, 1, 0x10, solid1);
    nestu_tile(n, 1, 0x11, solid2);
    for (int i = 0; i < 960; i++) vram(n, (uint16_t)(0x2000 + i), (uint8_t)(all_opaque || i % 32 < 16 ? 1 : 0));
    vram(n, 0x3F00, BACKDROP);
    vram(n, 0x3F01, BG1);
    for (int p = 0; p < 4; p++)
        for (int c = 1; c <= 3; c++) vram(n, (uint16_t)(0x3F10 + p * 4 + c), spr_colour(p, c));
    memset(n->ppu.oam, 0xF0, sizeof n->ppu.oam);
    return n;
}

static void sprite(nes_t *n, int i, uint8_t y, uint8_t tile, uint8_t attr, uint8_t x) {
    uint8_t *s = &n->ppu.oam[i * 4];
    s[0] = y, s[1] = tile, s[2] = attr, s[3] = x;
}

/* Rendering on with this ctrl / mask, two frames: the first from power-on is short, the second whole. */
static void show(nes_t *n, uint8_t ctrl, uint8_t mask) {
    nes_ppu_write(n, 0x2000, ctrl);
    nes_ppu_write(n, 0x2005, 0);
    nes_ppu_write(n, 0x2005, 0);
    nes_ppu_write(n, 0x2001, mask);
    nes_run_frame(n);
    nes_run_frame(n);
}

/* Runs the picture chip alone until the next dot to run is (line, dot). */
static void dots_to(nes_t *n, int line, int dot) {
    for (long i = 0; i < 200000 && !(n->ppu.line == line && n->ppu.dot == dot); i++) nes_ppu_dot(n);
    CHECK_EQ(n->ppu.line, line);
    CHECK_EQ(n->ppu.dot, dot);
}

static uint16_t rgb(uint8_t colour) {
    return nes_palette[colour];
}

/* Picture row y is NES line y + 8; a sprite at OAM Y shows on lines Y + 1 to Y + 8. */
static int row(int nes_line) {
    return nes_line - 8;
}

TEST(nes_ppu_spr_secondary_clear) {
    nes_t *n = scene(false);
    show(n, 0x00, 0x18);
    dots_to(n, 50, 1);
    memset(n->ppu.oam2, 0x12, sizeof n->ppu.oam2);
    dots_to(n, 50, 33);
    CHECK_EQ(n->ppu.oam2[15], 0xFF); /* dots 1-32 cleared bytes 0-15 */
    CHECK_EQ(n->ppu.oam2[16], 0x12);
    CHECK_EQ(nes_ppu_read(n, 0x2004), 0xFF);
    dots_to(n, 50, 65);
    for (int i = 0; i < 32; i++) CHECK_EQ(n->ppu.oam2[i], 0xFF);
    nes_destroy(n);
}

TEST(nes_ppu_spr_eval_first_eight) {
    nes_t *n = scene(false);
    for (int k = 0; k < 10; k++) sprite(n, 1 + k, 45, (uint8_t)k, 0, (uint8_t)(10 * k)); /* OAM 1-10; 0 is off */
    show(n, 0x00, 0x18);
    CHECK(n->ppu.status & 0x20); /* 10 on a line: overflow */
    dots_to(n, 50, 257);
    for (int k = 0; k < 8; k++) {
        CHECK_EQ(n->ppu.oam2[k * 4 + 1], k); /* OAM order: the first 8 */
        CHECK_EQ(n->ppu.oam2[k * 4 + 3], 10 * k);
    }
    CHECK(!n->ppu.spr0_next); /* OAM 0 is not on the line */
    dots_to(n, 50, 321);
    CHECK_EQ(n->ppu.spr_count, 8);
    CHECK_EQ(n->ppu.oam_addr, 0); /* OAMADDR is 0 through the fetches */
    nes_destroy(n);
}

TEST(nes_ppu_spr_eval_y_range) {
    nes_t *n = scene(false);
    /* Line 50's evaluation finds the sprites for line 51: OAM Y 50 down to 43 (8x8) or 35 (8x16). */
    sprite(n, 0, 50, 0x12, 0, 0);
    sprite(n, 1, 43, 0x12, 0, 0);
    sprite(n, 2, 35, 0x12, 0, 0); /* 8x16 only */
    sprite(n, 3, 34, 0x12, 0, 0); /* neither */
    sprite(n, 4, 51, 0x12, 0, 0); /* starts on line 52 */
    show(n, 0x00, 0x18);
    dots_to(n, 50, 257);
    CHECK_EQ(n->ppu.oam2_i, 8); /* sprites 0 and 1 */
    CHECK(n->ppu.spr0_next);
    show(n, 0x20, 0x18);
    dots_to(n, 50, 257);
    CHECK_EQ(n->ppu.oam2_i, 12);
    nes_destroy(n);
}

/* The 8 found, then OAM 8 off the line: the Y checks walk n and m together, so OAM 9's tile byte is read as its Y. */
TEST(nes_ppu_spr_overflow_bug_misses_ninth) {
    nes_t *n = scene(false);
    for (int k = 0; k < 8; k++) sprite(n, k, 45, 0x12, 0, 0);
    sprite(n, 9, 45, 0xF0, 0xF0, 0xF0); /* on the line, but its byte 1 ($F0) is checked */
    show(n, 0x00, 0x18);
    CHECK(!(n->ppu.status & 0x20));
    nes_destroy(n);
}

TEST(nes_ppu_spr_overflow_bug_false_flag) {
    nes_t *n = scene(false);
    for (int k = 0; k < 8; k++) sprite(n, k, 45, 0x12, 0, 0);
    sprite(n, 9, 0xF0, 45, 0xF0, 0xF0); /* off every line, but its byte 1 (45) looks in range */
    show(n, 0x00, 0x18);
    CHECK(n->ppu.status & 0x20);
    nes_destroy(n);
}

TEST(nes_ppu_spr_overflow_set_and_cleared) {
    nes_t *n = scene(false);
    for (int k = 0; k < 9; k++) sprite(n, k, 100, 0x12, 0, 0);
    show(n, 0x00, 0x18);
    dots_to(n, 100, 1);
    CHECK(!(n->ppu.status & 0x20)); /* cleared on the pre-render line */
    dots_to(n, 101, 0);
    CHECK(n->ppu.status & 0x20); /* set by line 100's evaluation */
    dots_to(n, 261, 1);
    CHECK(n->ppu.status & 0x20);
    nes_ppu_dot(n);
    CHECK(!(n->ppu.status & 0x20));
    nes_destroy(n);
}

TEST(nes_ppu_spr_dummy_fetches) {
    for (int mode = 0; mode < 3; mode++) {
        static const uint8_t ctrls[] = {0x00, 0x08, 0x20};
        static const uint16_t table[] = {0x0FF, 0x1FF, 0x1FE}; /* 8x16: tile $FF is $FE-$FF of table 1 */
        nes_t *n = scene(false);
        sprite(n, 0, 49, 0x12, 0, 0);
        show(n, ctrls[mode], 0x18);
        dots_to(n, 50, 263); /* slot 0's low pattern byte read at dot 262 */
        CHECK_EQ(n->ppu.bus >> 4, mode == 0 ? 0x012 : mode == 1 ? 0x112 : 0x012);
        dots_to(n, 50, 271); /* slot 1: empty, tile $FF */
        CHECK_EQ(n->ppu.bus >> 4, table[mode]);
        dots_to(n, 50, 321);
        CHECK_EQ(n->ppu.bus >> 4, table[mode]);
        CHECK_EQ(n->ppu.bus & 8, 8); /* the high byte last */
        dots_to(n, 261, 263); /* the pre-render line fetches too: all empty */
        CHECK_EQ(n->ppu.bus >> 4, table[mode]);
        nes_destroy(n);
    }
}

TEST(nes_ppu_spr_flips_and_palettes) {
    nes_t *n = scene(false);
    sprite(n, 0, 129, 0x10, 0x00, 140); /* over the transparent right half: lines 130-137 */
    sprite(n, 1, 149, 0x10, 0x41, 140); /* X flip, palette 5 */
    sprite(n, 2, 169, 0x10, 0x82, 140); /* Y flip, palette 6 */
    sprite(n, 3, 189, 0x10, 0xC3, 140); /* both, palette 7 */
    show(n, 0x00, 0x1E);
    CHECK_EQ(nestu_px(n, 140, row(130)), rgb(spr_colour(0, 1)));
    CHECK_EQ(nestu_px(n, 141, row(130)), rgb(spr_colour(0, 2)));
    CHECK_EQ(nestu_px(n, 142, row(130)), rgb(spr_colour(0, 3)));
    CHECK_EQ(nestu_px(n, 143, row(130)), rgb(BACKDROP));
    CHECK_EQ(nestu_px(n, 147, row(137)), rgb(spr_colour(0, 3)));
    CHECK_EQ(nestu_px(n, 147, row(150)), rgb(spr_colour(1, 1)));
    CHECK_EQ(nestu_px(n, 146, row(150)), rgb(spr_colour(1, 2)));
    CHECK_EQ(nestu_px(n, 140, row(157)), rgb(spr_colour(1, 3)));
    CHECK_EQ(nestu_px(n, 140, row(177)), rgb(spr_colour(2, 1)));
    CHECK_EQ(nestu_px(n, 142, row(177)), rgb(spr_colour(2, 3)));
    CHECK_EQ(nestu_px(n, 147, row(170)), rgb(spr_colour(2, 3)));
    CHECK_EQ(nestu_px(n, 147, row(197)), rgb(spr_colour(3, 1)));
    CHECK_EQ(nestu_px(n, 145, row(197)), rgb(spr_colour(3, 3)));
    CHECK_EQ(nestu_px(n, 140, row(190)), rgb(spr_colour(3, 3)));
    nes_destroy(n);
}

TEST(nes_ppu_spr_tables_and_8x16) {
    nes_t *n = scene(false);
    sprite(n, 0, 99, 0x10, 0x00, 200);
    show(n, 0x08, 0x1E); /* 8x8 from table 1: tile $10 is solid colour 1 there */
    CHECK_EQ(nestu_px(n, 207, row(107)), rgb(spr_colour(0, 1)));
    sprite(n, 0, 99, 0x11, 0x00, 200); /* 8x16: odd tile → table 1, tiles $10 then $11 */
    show(n, 0x20, 0x1E);
    CHECK_EQ(nestu_px(n, 200, row(100)), rgb(spr_colour(0, 1)));
    CHECK_EQ(nestu_px(n, 207, row(107)), rgb(spr_colour(0, 1)));
    CHECK_EQ(nestu_px(n, 200, row(108)), rgb(spr_colour(0, 2)));
    CHECK_EQ(nestu_px(n, 207, row(115)), rgb(spr_colour(0, 2)));
    CHECK_EQ(nestu_px(n, 200, row(116)), rgb(BACKDROP));
    sprite(n, 0, 99, 0x11, 0x80, 200); /* Y flip swaps the halves too */
    show(n, 0x20, 0x1E);
    CHECK_EQ(nestu_px(n, 200, row(100)), rgb(spr_colour(0, 2)));
    CHECK_EQ(nestu_px(n, 200, row(115)), rgb(spr_colour(0, 1)));
    sprite(n, 0, 99, 0x10, 0x00, 200); /* 8x16, even tile → table 0: $10 corner, $11 empty */
    show(n, 0x28, 0x1E);
    CHECK_EQ(nestu_px(n, 200, row(100)), rgb(spr_colour(0, 1)));
    CHECK_EQ(nestu_px(n, 201, row(108)), rgb(BACKDROP));
    nes_destroy(n);
}

TEST(nes_ppu_spr_priority) {
    nes_t *n = scene(false); /* background opaque at x 0-127, transparent from 128 */
    sprite(n, 0, 99, 0x12, 0x20, 124); /* behind, palette 4 */
    sprite(n, 1, 99, 0x12, 0x01, 124); /* in front, palette 5, under OAM 0 */
    sprite(n, 2, 119, 0x12, 0x02, 60); /* in front of the background */
    sprite(n, 3, 119, 0x12, 0x22, 40); /* behind the background */
    sprite(n, 4, 119, 0x12, 0x22, 200); /* behind, over the transparent half */
    show(n, 0x00, 0x1E);
    /* The quirk: OAM 0 wins the pixel and is behind, so OAM 1 never shows over the background. */
    CHECK_EQ(nestu_px(n, 124, row(100)), rgb(BG1));
    CHECK_EQ(nestu_px(n, 127, row(107)), rgb(BG1));
    CHECK_EQ(nestu_px(n, 128, row(100)), rgb(spr_colour(0, 1)));
    CHECK_EQ(nestu_px(n, 131, row(107)), rgb(spr_colour(0, 1)));
    CHECK_EQ(nestu_px(n, 60, row(120)), rgb(spr_colour(2, 1)));
    CHECK_EQ(nestu_px(n, 40, row(120)), rgb(BG1));
    CHECK_EQ(nestu_px(n, 200, row(120)), rgb(spr_colour(2, 1)));
    nes_destroy(n);
}

TEST(nes_ppu_spr_left_column_and_off) {
    nes_t *n = scene(false);
    sprite(n, 0, 99, 0x12, 0x00, 4);
    show(n, 0x00, 0x1A); /* sprites' left 8 pixels hidden */
    CHECK_EQ(nestu_px(n, 4, row(100)), rgb(BG1));
    CHECK_EQ(nestu_px(n, 7, row(100)), rgb(BG1));
    CHECK_EQ(nestu_px(n, 8, row(100)), rgb(spr_colour(0, 1)));
    show(n, 0x00, 0x1E);
    CHECK_EQ(nestu_px(n, 4, row(100)), rgb(spr_colour(0, 1)));
    show(n, 0x00, 0x0A); /* sprites off */
    CHECK_EQ(nestu_px(n, 8, row(100)), rgb(BG1));
    nes_destroy(n);
}

TEST(nes_ppu_spr_bottom_and_line_0) {
    nes_t *n = scene(false);
    sprite(n, 0, 238, 0x12, 0x00, 200); /* line 239: the last line drawn (cut from the shown picture) */
    show(n, 0x00, 0x1E);
    dots_to(n, 239, 0);
    CHECK_EQ(n->ppu.spr_line[200] & 0x1F, 0x11); /* palette 4, colour 1 */
    for (uint8_t y = 239; y != 0; y++) { /* 239-255: never shown; 255 would be line 0 if the pre-render line looked */
        sprite(n, 0, y, 0x12, 0x00, 200);
        show(n, 0x00, 0x1E);
        dots_to(n, 261, 0);
        for (int line = 0; line < 240; line++) {
            dots_to(n, line, 0);
            CHECK_EQ(n->ppu.spr_line[200], 0);
            if (n->ppu.spr_line[200]) break;
        }
    }
    nes_destroy(n);
}

TEST(nes_ppu_spr_zero_hit) {
    nes_t *n = scene(true);
    sprite(n, 0, 99, 0x12, 0x00, 100);
    show(n, 0x00, 0x1E);
    dots_to(n, 100, 101); /* line 100, x 100: drawn by dot 101 */
    CHECK(!(n->ppu.status & 0x40));
    nes_ppu_dot(n);
    CHECK(n->ppu.status & 0x40);
    dots_to(n, 261, 1); /* kept until the pre-render line's dot 1 */
    CHECK(n->ppu.status & 0x40);
    nes_ppu_dot(n);
    CHECK(!(n->ppu.status & 0x40));
    nes_destroy(n);
}

/* No hit: on the background's transparent pixels, on the sprite's, at x = 255, in a hidden left column, with the
 * background or the sprites off, or when sprite 0 is not on the line (another sprite is). */
TEST(nes_ppu_spr_zero_no_hit) {
    static const struct {
        bool all_opaque;
        uint8_t y, tile, x, mask;
        bool hit;
    } cases[] = {
        {false, 99, 0x12, 200, 0x1E, false}, /* over the transparent half */
        {true, 99, 0x11, 100, 0x1E, false},  /* an empty tile */
        {true, 99, 0x13, 248, 0x1E, false},  /* only x = 255 */
        {true, 99, 0x13, 247, 0x1E, true},   /* x = 254 */
        {true, 99, 0x12, 0, 0x1A, false},    /* sprites' left column hidden */
        {true, 99, 0x12, 0, 0x1C, false},    /* background's left column hidden */
        {true, 99, 0x12, 0, 0x1E, true},
        {true, 99, 0x12, 100, 0x10, false},  /* background off */
        {true, 99, 0x12, 100, 0x08, false},  /* sprites off */
        {true, 238, 0x12, 100, 0x1E, true},  /* line 239 */
        {true, 239, 0x12, 100, 0x1E, false}, /* line 240: never drawn */
        {true, 255, 0x12, 100, 0x1E, false}, /* not on line 0 */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        nes_t *n = scene(cases[i].all_opaque);
        sprite(n, 0, cases[i].y, cases[i].tile, 0x00, cases[i].x);
        show(n, 0x00, cases[i].mask);
        CHECK_EQ(!!(n->ppu.status & 0x40), cases[i].hit);
        nes_destroy(n);
    }
    nes_t *n = scene(true);
    sprite(n, 1, 99, 0x12, 0x00, 100); /* only OAM 1 on the line */
    show(n, 0x00, 0x1E);
    CHECK(!(n->ppu.status & 0x40));
    nes_destroy(n);
}
