#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 11: the sprites. Scenes are built in VRAM, CGRAM and OAM, then one frame is drawn. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

static uint16_t cg(const snes_t *s, unsigned i) {
    return (uint16_t)((s->ppu.cgram[i * 2] | s->ppu.cgram[i * 2 + 1] << 8) & 0x7FFF);
}

/* Sprite i: X (9 bits), Y, the tile (9 bits), the attribute bits 1-7 (palette, priority, flips), large or small. */
static void obj(snes_t *s, unsigned i, int x, unsigned y, unsigned tile, uint8_t attr, bool big) {
    uint8_t *e = s->ppu.oam + i * 4;
    e[0] = (uint8_t)x, e[1] = (uint8_t)y, e[2] = (uint8_t)tile, e[3] = (uint8_t)((attr & 0xFE) | (tile >> 8 & 1));
    uint8_t *h = &s->ppu.oam[512 + i / 4];
    unsigned sh = (i % 4) * 2;
    *h = (uint8_t)((*h & ~(3u << sh)) | (unsigned)((x >> 8 & 1) | big << 1) << sh);
}

/* Mode 1, sprites on the main screen, the picture on, CGRAM distinct, every sprite small and below the picture. Tile t
 * of the sprites' first table (word 0) is solid colour t % 15 + 1. */
static snes_t *scene(uint8_t obsel) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    for (unsigned i = 0; i < 256; i++) {
        uint16_t c = (uint16_t)((i * 0x1F3 + 0x421) & 0x7FFF);
        s->ppu.cgram[i * 2] = (uint8_t)c, s->ppu.cgram[i * 2 + 1] = (uint8_t)(c >> 8);
    }
    uint8_t px[64];
    for (unsigned t = 0; t < 256; t++) {
        memset(px, (int)(t % 15 + 1), sizeof px);
        snestu_tile(s, 4, t, px);
    }
    for (unsigned i = 0; i < 128; i++) obj(s, i, 0, 0xE0, 0, 0, false);
    w(s, 0x2100, 0x0F);
    w(s, 0x2101, obsel);
    w(s, 0x2105, 0x01);
    w(s, 0x212C, 0x10);
    return s;
}

static const int sizes[8][2][2] = {{{8, 8}, {16, 16}},   {{8, 8}, {32, 32}},   {{8, 8}, {64, 64}},
                                   {{16, 16}, {32, 32}}, {{16, 16}, {64, 64}}, {{32, 32}, {64, 64}},
                                   {{16, 32}, {32, 64}}, {{16, 32}, {32, 32}}};

TEST(snes_obj_sizes) {
    for (int sz = 0; sz < 8; sz++)
        for (int big = 0; big < 2; big++) {
            snes_t *s = scene((uint8_t)(sz << 5));
            obj(s, 0, 16, 40, 0x21, 0x04, big); /* palette 2 */
            snes_run_frame(s);
            int wd = sizes[sz][big][0], ht = sizes[sz][big][1], bad = 0;
            for (int y = 38; y < 40 + ht + 2; y++)
                for (int x = 14; x < 16 + wd + 2; x++) {
                    uint16_t want = cg(s, 0);
                    if (x >= 16 && x < 16 + wd && y >= 40 && y < 40 + ht) {
                        /* The tile 8 x 8 block (c, r) of the sprite: the low nibble + c, the high nibble + r. */
                        unsigned c = (unsigned)(x - 16) / 8, r = (unsigned)(y - 40) / 8;
                        unsigned t = ((0x1 + c) & 15) | ((0x2 + r) & 15) << 4;
                        want = cg(s, 128 + 32 + t % 15 + 1);
                    }
                    if (snestu_px(s, (unsigned)x, (unsigned)y) != want) bad++;
                }
            if (bad) fprintf(stderr, "  size %d big %d: %d pixels\n", sz, big, bad);
            CHECK_EQ(bad, 0);
            snes_destroy(s);
        }
    /* The name select: tiles 256-511 sit (gap + 1) x 4 K words after the first table, here at word $4000 + $2000. */
    snes_t *s = scene(0x0A); /* base 2 (word $4000), gap 1 */
    uint8_t px[64];
    memset(px, 7, sizeof px);
    snestu_tile(s, 4, (0x4000 + 0x2000) / 16 + 5, px);
    memset(px, 9, sizeof px);
    snestu_tile(s, 4, 0x4000 / 16 + 5, px);
    obj(s, 0, 100, 100, 0x105, 0, false);
    obj(s, 1, 120, 100, 0x005, 0, false);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 103, 103), cg(s, 128 + 7));
    CHECK_EQ(snestu_px(s, 123, 103), cg(s, 128 + 9));
    snes_destroy(s);
}

TEST(snes_obj_x_wrap_and_9th_bit) {
    snes_t *s = scene(0x00); /* 8 / 16 */
    obj(s, 0, 0x1F8, 50, 0x00, 0, true);  /* X = -8: the right half shows at x 0-7 */
    obj(s, 1, 0x0F8, 80, 0x00, 0, true);  /* X = 248: only its left half */
    obj(s, 2, 0x100, 110, 0x00, 0, true); /* X = -256: not on screen */
    obj(s, 3, 100, 0xF8, 0x00, 0, true);  /* Y = 248: its last 8 rows at the top */
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 0, 52), cg(s, 128 + 2));    /* tile 1 */
    CHECK_EQ(snestu_px(s, 7, 60), cg(s, 128 + 17 % 15 + 1)); /* tile $11 */
    CHECK_EQ(snestu_px(s, 8, 52), cg(s, 0));
    CHECK_EQ(snestu_px(s, 255, 81), cg(s, 128 + 1));
    CHECK_EQ(snestu_px(s, 0, 81), cg(s, 0)); /* nothing wraps round to the left */
    for (unsigned x = 0; x < 256; x += 3) CHECK_EQ(snestu_px(s, x, 112), cg(s, 0));
    CHECK_EQ(snestu_px(s, 100, 0), cg(s, 128 + 16 % 15 + 1)); /* row 8: tile $10 */
    CHECK_EQ(snestu_px(s, 108, 7), cg(s, 128 + 17 % 15 + 1));
    CHECK_EQ(snestu_px(s, 100, 8), cg(s, 0));
    snes_destroy(s);
    /* The flips: a 16 x 16 sprite with one marked pixel in its top-left tile. */
    for (int f = 0; f < 4; f++) {
        s = scene(0x00);
        uint8_t px[64];
        memset(px, 3, sizeof px);
        px[0] = 12;
        snestu_tile(s, 4, 0x40, px);
        obj(s, 0, 32, 32, 0x40, (uint8_t)(f << 6), true);
        snes_run_frame(s);
        unsigned mx = 32 + ((f & 1) ? 15 : 0), my = 32 + ((f & 2) ? 15 : 0);
        CHECK_EQ(snestu_px(s, mx, my), cg(s, 128 + 12));
        CHECK_EQ(snestu_px(s, 32 + ((f & 1) ? 0 : 15), my), cg(s, 128 + 0x41 % 15 + 1));
        snes_destroy(s);
    }
}

/* Mode 1's order: S3 1H 2H S2 1L 2L S1 3H S0 3L. BG1 (or BG3) solid colour 1 of palette 1 at the given priority, a
 * sprite of the given priority over it: 1 when the sprite shows. */
static int obj_front(uint8_t mode, int bg, int bg_pri, int obj_pri) {
    snes_t *s = scene(0x00);
    w(s, 0x2105, mode);
    w(s, 0x2107 + (unsigned)bg, 0x40);
    w(s, 0x210E + (unsigned)bg * 2, 0xFF), w(s, 0x210E + (unsigned)bg * 2, 0x03);
    static const int depth[4][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0}};
    int bpp = depth[mode & 3][bg];
    uint8_t px[64];
    memset(px, 1, sizeof px);
    unsigned per = (unsigned)bpp * 4; /* words a tile */
    snestu_tile(s, bpp, 0x12C0 / per, px); /* at word $12C0, past the sprites' tiles; the layer's tiles from $1000 */
    w(s, 0x210B, (uint8_t)(bg == 0 ? 0x01 : 0x00));
    w(s, 0x210C, (uint8_t)(bg == 2 ? 0x01 : 0x00));
    for (unsigned r = 0; r < 32; r++)
        for (unsigned c = 0; c < 32; c++)
            snestu_map(s, bg, c, r, (uint16_t)(bg_pri << 13 | 1 << 10 | (0x2C0 / per)));
    obj(s, 0, 60, 60, 0x00, (uint8_t)(obj_pri << 4), false);
    w(s, 0x212C, (uint8_t)(0x10 | 1 << bg));
    snes_run_frame(s);
    int r = snestu_px(s, 62, 62) == cg(s, 128 + 1);
    snes_destroy(s);
    return r;
}

TEST(snes_obj_priorities) {
    CHECK_EQ(obj_front(1, 0, 0, 1), 0); /* 1L before S1 */
    CHECK_EQ(obj_front(1, 0, 0, 2), 1); /* S2 before 1L */
    CHECK_EQ(obj_front(1, 0, 1, 2), 0); /* 1H before S2 */
    CHECK_EQ(obj_front(1, 0, 1, 3), 1); /* S3 before 1H */
    CHECK_EQ(obj_front(1, 2, 1, 0), 0); /* 3H before S0 */
    CHECK_EQ(obj_front(1, 2, 0, 0), 1); /* S0 before 3L */
    CHECK_EQ(obj_front(0x09, 2, 1, 3), 0); /* BGMODE bit 3: 3H before S3 */
    CHECK_EQ(obj_front(0, 2, 1, 0), 0);    /* mode 0: 3H before S0 */
    CHECK_EQ(obj_front(0, 2, 1, 1), 1);    /* S1 before 3H */
    CHECK_EQ(obj_front(0, 0, 0, 1), 0);    /* 1L before S1 */
    CHECK_EQ(obj_front(3, 0, 0, 0), 0);    /* modes 2-6: S3 1H S2 2H S1 1L S0 2L */
    CHECK_EQ(obj_front(3, 0, 0, 1), 1);
    CHECK_EQ(obj_front(3, 0, 1, 2), 0);
    CHECK_EQ(obj_front(3, 0, 0, 2), 1);
    CHECK_EQ(obj_front(3, 0, 1, 3), 1);
    /* Between sprites, the lower number wins whatever the priorities: sprite 0 (priority 0) over sprite 1 (3), so
     * BG1 low covers both where sprite 0 is opaque. */
    snes_t *s = scene(0x00);
    w(s, 0x2107, 0x40);
    w(s, 0x210E, 0xFF), w(s, 0x210E, 0x03);
    w(s, 0x210B, 0x01);
    uint8_t px[64];
    memset(px, 1, sizeof px);
    snestu_tile(s, 4, 300, px);
    for (unsigned r = 0; r < 32; r++)
        for (unsigned c = 0; c < 32; c++) snestu_map(s, 0, c, r, (uint16_t)(1 << 10 | (300 - 0x100)));
    obj(s, 0, 60, 60, 0x00, 0x00, false);
    obj(s, 1, 64, 60, 0x00, 0x32, false); /* priority 3, palette 1 */
    w(s, 0x212C, 0x11);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 65, 62), cg(s, 16 + 1)); /* BG1: sprite 0 won the pixel with priority 0 */
    CHECK_EQ(snestu_px(s, 69, 62), cg(s, 128 + 16 + 1)); /* sprite 1 alone */
    snes_destroy(s);
}

static uint8_t stat77(snes_t *s) {
    return snes_debug_read(s, 0x213E);
}

TEST(snes_obj_range_time_over) {
    /* 33 sprites on one line: the 33rd is dropped and range over is set from that line. */
    snes_t *s = scene(0x00);
    for (unsigned i = 0; i < 33; i++) obj(s, i, (int)i * 7, 100, 0x00, 0, false);
    snestu_go(s, 100, 600);
    CHECK_EQ(stat77(s) & 0xC0, 0);
    snestu_go(s, 102, 600);
    CHECK_EQ(stat77(s) & 0xC0, 0x40);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 31 * 7 + 1, 102), cg(s, 128 + 1));
    CHECK_EQ(snestu_px(s, 32 * 7 + 7, 102), cg(s, 0));
    snes_destroy(s);
    /* 35 tiles: one small sprite (1 tile) and 17 large ones (2 each). The tiles load from the last sprite back, so the
     * first sprite loses its tile. */
    s = scene(0x00);
    obj(s, 0, 0, 100, 0x00, 0, false);
    for (unsigned i = 1; i <= 17; i++) obj(s, i, 8 + (int)(i - 1) * 14, 100, 0x00, 0, true);
    snes_run_frame(s);
    CHECK_EQ(stat77(s) & 0xC0, 0x80);
    CHECK_EQ(snestu_px(s, 3, 102), cg(s, 0));
    CHECK_EQ(snestu_px(s, 10, 102), cg(s, 128 + 1));
    /* Flags clear again at the next frame's start. */
    obj(s, 0, 0, 0xE0, 0, 0, false);
    for (unsigned i = 1; i <= 17; i++) obj(s, i, 0, 0xE0, 0, 0, false);
    snes_run_frame(s);
    snes_run_frame(s);
    CHECK_EQ(stat77(s) & 0xC0, 0);
    /* 34 tiles: no time over. */
    for (unsigned i = 1; i <= 17; i++) obj(s, i, 8 + (int)(i - 1) * 14, 100, 0x00, 0, true);
    snes_run_frame(s);
    CHECK_EQ(stat77(s) & 0xC0, 0);
    snes_destroy(s);
}

TEST(snes_obj_rotation) {
    snes_t *s = scene(0x00);
    obj(s, 0, 50, 50, 0x00, 0x02, false); /* palette 1 */
    obj(s, 5, 52, 50, 0x00, 0x04, false); /* palette 2 */
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 54, 52), cg(s, 128 + 16 + 1));
    w(s, 0x2102, 10); /* word 10 = sprite 5 */
    w(s, 0x2103, 0x80);
    snes_run_frame(s);
    CHECK_EQ(snestu_px(s, 54, 52), cg(s, 128 + 32 + 1));
    CHECK_EQ(snestu_px(s, 50, 52), cg(s, 128 + 16 + 1));
    snes_destroy(s);
}
