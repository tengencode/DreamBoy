/* The picture chip's background, dot by dot (NESdev wiki: "PPU rendering", "PPU scrolling", "PPU attribute
 * tables", "PPU nametables", "PPU mask"): pixel-exact scenes drawn from CHR-RAM. The scenes are set up through the
 * registers with rendering off (nes_ppu_write: no time passes), then whole frames run. */
#include <stdlib.h>

#include "nestestutil.h"
#include "test.h"

/* The four background colours of palette 0, then palettes 1-3's colour 1. */
enum { C0 = 0x0F, C1 = 0x16, C2 = 0x2A, C3 = 0x12, P1C1 = 0x21, P2C1 = 0x27, P3C1 = 0x14 };

static const char *solid1[8] = {"11111111", "11111111", "11111111", "11111111",
                                "11111111", "11111111", "11111111", "11111111"};
static const char *solid2[8] = {"22222222", "22222222", "22222222", "22222222",
                                "22222222", "22222222", "22222222", "22222222"};
static const char *ramp[8] = {"01230123", "01230123", "01230123", "01230123",
                              "01230123", "01230123", "01230123", "01230123"};
static const char *pmar[8] = {"32103210", "32103210", "32103210", "32103210",
                              "32103210", "32103210", "32103210", "32103210"};

static void vram(nes_t *n, uint16_t addr, uint8_t v) {
    nes_ppu_write(n, 0x2006, (uint8_t)(addr >> 8));
    nes_ppu_write(n, 0x2006, (uint8_t)addr);
    nes_ppu_write(n, 0x2007, v);
}

/* Nametable 0's tile at (column, row). */
static void tile_at(nes_t *n, int col, int row, uint8_t index) {
    vram(n, (uint16_t)(0x2000 + row * 32 + col), index);
}

/* A machine with 8 KiB of CHR-RAM spinning on JMP $8000; tiles 1-4 as above, palette 0 = C0-C3 and palettes 1-3's
 * colour 1. flags6 bit 0: vertical mirroring. */
static nes_t *scene(uint8_t flags6) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 0, 0, flags6, &size);
    rom[16] = 0x4C, rom[17] = 0x00, rom[18] = 0x80;
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    nestu_tile(n, 0, 1, solid1);
    nestu_tile(n, 0, 2, solid2);
    nestu_tile(n, 0, 3, ramp);
    nestu_tile(n, 0, 4, pmar);
    static const uint8_t pal[][2] = {{0x00, C0}, {0x01, C1}, {0x02, C2}, {0x03, C3},
                                     {0x05, P1C1}, {0x09, P2C1}, {0x0D, P3C1}};
    for (size_t i = 0; i < sizeof pal / sizeof pal[0]; i++) vram(n, (uint16_t)(0x3F00 + pal[i][0]), pal[i][1]);
    return n;
}

static void fill(nes_t *n, uint8_t (*index)(int col, int row)) {
    for (int row = 0; row < 30; row++)
        for (int col = 0; col < 32; col++) tile_at(n, col, row, index(col, row));
}

/* Scroll and mask set while rendering is off, then two frames: the first from power-on is short, the second whole. */
static void show(nes_t *n, uint8_t ctrl, uint8_t sx, uint8_t sy, uint8_t mask) {
    nes_ppu_read(n, 0x2002);
    nes_ppu_write(n, 0x2000, ctrl);
    nes_ppu_write(n, 0x2005, sx);
    nes_ppu_write(n, 0x2005, sy);
    nes_ppu_write(n, 0x2001, mask);
    nes_run_frame(n);
    nes_run_frame(n);
}

static uint16_t rgb(uint8_t colour) {
    return nes_palette[colour];
}

/* The first x of picture row y whose pixel is not want[x], or -1. */
static int row_mismatch(const nes_t *n, int y, const uint8_t want[256]) {
    for (int x = 0; x < 256; x++)
        if (nestu_px(n, x, y) != rgb(want[x])) return x;
    return -1;
}

static uint8_t alt_ramp(int col, int row) {
    return (uint8_t)(col & 1 ? 4 : 3);
}

TEST(nes_ppu_bg_fine_x) {
    static const uint8_t pal[4] = {C0, C1, C2, C3};
    static const uint8_t scrolls[] = {0, 1, 2, 3, 4, 5, 6, 7, 13, 250};
    nes_t *n = scene(0);
    fill(n, alt_ramp);
    for (size_t s = 0; s < sizeof scrolls; s++) {
        int f = scrolls[s];
        show(n, 0x00, (uint8_t)f, 0, 0x0A);
        uint8_t want[256];
        for (int x = 0; x < 256; x++) {
            int sx = (x + f) & 0xFF, col = sx / 8, px = sx % 8; /* 256 wraps into nametable 1 = nametable 0 here */
            want[x] = pal[col & 1 ? 3 - px % 4 : px % 4];
        }
        CHECK_EQ(row_mismatch(n, 0, want), -1);
        CHECK_EQ(row_mismatch(n, 223, want), -1);
    }
    nes_destroy(n);
}

static uint8_t all1(int col, int row) {
    return 1;
}

TEST(nes_ppu_bg_attribute_quadrants) {
    nes_t *n = scene(0);
    fill(n, all1);
    vram(n, 0x23C0, 0xE4); /* top left 0, top right 1, bottom left 2, bottom right 3 */
    vram(n, 0x23C1, 0x03);
    show(n, 0x00, 0, 0, 0x0A);
    CHECK_EQ(nestu_px(n, 0, 0), rgb(C1)); /* NES line 8: the top half */
    CHECK_EQ(nestu_px(n, 15, 7), rgb(C1));
    CHECK_EQ(nestu_px(n, 16, 0), rgb(P1C1));
    CHECK_EQ(nestu_px(n, 31, 7), rgb(P1C1));
    CHECK_EQ(nestu_px(n, 0, 8), rgb(P2C1)); /* NES line 16: the bottom half */
    CHECK_EQ(nestu_px(n, 16, 23), rgb(P3C1));
    CHECK_EQ(nestu_px(n, 32, 0), rgb(P3C1));
    CHECK_EQ(nestu_px(n, 48, 8), rgb(C1));
    nes_destroy(n);
}

static uint8_t halves(int col, int row) {
    return (uint8_t)(col < 16 ? 1 : 2);
}

TEST(nes_ppu_bg_mirroring_seams) {
    for (int vertical = 0; vertical < 2; vertical++) {
        nes_t *n = scene((uint8_t)vertical);
        fill(n, halves);
        show(n, 0x00, 128, 0, 0x0A); /* across the left / right seam into nametable 1 */
        CHECK_EQ(nestu_px(n, 0, 0), rgb(C2));
        CHECK_EQ(nestu_px(n, 127, 100), rgb(C2));
        /* Horizontal mirroring: nametable 1 is nametable 0. Vertical: its own, empty RAM (tile 0: the backdrop). */
        CHECK_EQ(nestu_px(n, 128, 0), rgb(vertical ? C0 : C1));
        CHECK_EQ(nestu_px(n, 255, 100), rgb(vertical ? C0 : C1));
        show(n, 0x00, 0, 120, 0x0A); /* across the top / bottom seam into nametable 2 at NES line 120 */
        CHECK_EQ(nestu_px(n, 0, 0), rgb(C1));
        CHECK_EQ(nestu_px(n, 200, 111), rgb(C2)); /* NES line 119: nametable 0's last row */
        /* NES line 120 on: nametable 2 - vertical mirroring: nametable 0; horizontal: its own, empty RAM. */
        CHECK_EQ(nestu_px(n, 0, 112), rgb(vertical ? C1 : C0));
        CHECK_EQ(nestu_px(n, 200, 223), rgb(vertical ? C2 : C0));
        nes_destroy(n);
    }
}

static void step_to(nes_t *n, int line, int dot) {
    for (long i = 0; i < 100000 && !(n->ppu.line == line && n->ppu.dot >= dot); i++) nes_debug_step(n);
    CHECK_EQ(n->ppu.line, line);
}

TEST(nes_ppu_bg_split_screen) {
    /* $2005's X during line 99 (before dot 257): t's coarse X reaches v at dot 257, so line 100 on scrolls. */
    nes_t *n = scene(0);
    fill(n, halves);
    show(n, 0x00, 0, 0, 0x0A);
    step_to(n, 99, 200);
    CHECK(n->ppu.dot < 257);
    nes_bus_read(n, 0x2002);
    nes_bus_write(n, 0x2005, 128);
    nes_run_frame(n);
    CHECK_EQ(nestu_px(n, 0, 91), rgb(C1)); /* NES line 99: as it was */
    CHECK_EQ(nestu_px(n, 128, 91), rgb(C2));
    CHECK_EQ(nestu_px(n, 0, 92), rgb(C2)); /* NES line 100: scrolled by 128 */
    CHECK_EQ(nestu_px(n, 128, 92), rgb(C1));
    CHECK_EQ(nestu_px(n, 0, 223), rgb(C2));
    nes_destroy(n);

    /* $2006 in line 99's horizontal blank sets v at once: line 100's first tiles (dots 321-336) come from there. */
    n = scene(0);
    fill(n, halves);
    tile_at(n, 16, 0, 3); /* row 0, column 16: the ramp, so the line's fine Y = 0 shows */
    show(n, 0x00, 0, 0, 0x0A);
    step_to(n, 99, 260);
    CHECK(n->ppu.dot < 300);
    nes_bus_read(n, 0x2002);
    nes_bus_write(n, 0x2006, 0x20);
    nes_bus_write(n, 0x2006, 0x10); /* nametable 0, coarse X 16, coarse Y 0, fine Y 0 */
    nes_run_frame(n);
    CHECK_EQ(nestu_px(n, 0, 91), rgb(C1));
    CHECK_EQ(nestu_px(n, 1, 92), rgb(C1)); /* NES line 100: row 0's ramp at column 16 */
    CHECK_EQ(nestu_px(n, 3, 92), rgb(C3));
    CHECK_EQ(nestu_px(n, 8, 92), rgb(C2));
    CHECK_EQ(nestu_px(n, 128, 92), rgb(C1));
    nes_destroy(n);
}

TEST(nes_ppu_bg_left_column_mask) {
    nes_t *n = scene(0);
    fill(n, all1);
    show(n, 0x00, 0, 0, 0x08); /* background on, its left 8 pixels hidden */
    for (int x = 0; x < 8; x++) CHECK_EQ(nestu_px(n, x, 50), rgb(C0));
    CHECK_EQ(nestu_px(n, 8, 50), rgb(C1));
    show(n, 0x00, 0, 0, 0x0A);
    CHECK_EQ(nestu_px(n, 0, 50), rgb(C1));
    nes_destroy(n);
}

TEST(nes_ppu_bg_off_backdrop) {
    nes_t *n = scene(0);
    fill(n, all1);
    show(n, 0x00, 0, 0, 0x10); /* sprites only: the background is the backdrop */
    CHECK_EQ(nestu_px(n, 100, 100), rgb(C0));
    show(n, 0x00, 0, 0, 0x00); /* rendering off, v in the nametables: the backdrop */
    CHECK_EQ(nestu_px(n, 0, 0), rgb(C0));
    CHECK_EQ(nestu_px(n, 255, 223), rgb(C0));
    nes_ppu_write(n, 0x2006, 0x3F); /* rendering off, v in the palette: that colour */
    nes_ppu_write(n, 0x2006, 0x05);
    nes_run_frame(n);
    CHECK_EQ(nestu_px(n, 0, 0), rgb(P1C1));
    CHECK_EQ(nestu_px(n, 255, 223), rgb(P1C1));
    nes_destroy(n);
}

TEST(nes_ppu_bg_greyscale_emphasis) {
    nes_t *n = scene(0);
    fill(n, all1);
    show(n, 0x00, 0, 0, 0x0B);
    CHECK_EQ(nestu_px(n, 50, 50), rgb(C1 & 0x30));
    show(n, 0x00, 0, 0, 0x2A); /* red emphasis */
    CHECK_EQ(nestu_px(n, 50, 50), nes_palette[0x40 | C1]);
    show(n, 0x00, 0, 0, 0xEB); /* all three, and greyscale */
    CHECK_EQ(nestu_px(n, 50, 50), nes_palette[0x1C0 | (C1 & 0x30)]);
    nes_destroy(n);
}

static uint8_t cut_rows(int col, int row) {
    return (uint8_t)(row == 0 || row == 29 ? 2 : row == 1 || row == 28 ? 1 : 0);
}

TEST(nes_ppu_bg_the_cut) {
    nes_t *n = scene(0);
    fill(n, cut_rows);
    show(n, 0x00, 0, 0, 0x0A);
    CHECK_EQ(nestu_px(n, 0, 0), rgb(C1));   /* NES line 8: tile row 1 (row 0 is cut) */
    CHECK_EQ(nestu_px(n, 0, 7), rgb(C1));
    CHECK_EQ(nestu_px(n, 0, 8), rgb(C0));
    CHECK_EQ(nestu_px(n, 0, 215), rgb(C0));
    CHECK_EQ(nestu_px(n, 0, 216), rgb(C1)); /* NES line 224: tile row 28 */
    CHECK_EQ(nestu_px(n, 0, 223), rgb(C1)); /* NES line 231; row 29 is cut */
    nes_destroy(n);
}
