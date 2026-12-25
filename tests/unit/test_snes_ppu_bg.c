#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 10: the backgrounds of modes 0-6, line by line. Scenes are built in VRAM and CGRAM, then one frame is drawn. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

static void w16(snes_t *s, uint32_t reg, uint16_t v) { /* a write-twice register: low byte, then high */
    w(s, reg, (uint8_t)v);
    w(s, reg, (uint8_t)(v >> 8));
}

static uint16_t cg(const snes_t *s, unsigned i) {
    return (uint16_t)((s->ppu.cgram[i * 2] | s->ppu.cgram[i * 2 + 1] << 8) & 0x7FFF);
}

/* A machine with CGRAM set to distinct colours and the screen's first row showing BG row 0 (VOFS = -1). */
static snes_t *scene(uint8_t mode) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    for (unsigned i = 0; i < 256; i++) {
        uint16_t c = (uint16_t)((i * 0x1F3 + 0x421) & 0x7FFF);
        s->ppu.cgram[i * 2] = (uint8_t)c, s->ppu.cgram[i * 2 + 1] = (uint8_t)(c >> 8);
    }
    w(s, 0x2100, 0x0F); /* the picture on, full brightness */
    w(s, 0x2105, mode);
    for (unsigned bg = 0; bg < 4; bg++) {
        w(s, 0x2107 + bg, (uint8_t)(0x40 + bg * 4)); /* the maps at words $4000, $4400, $4800, $4C00 */
        w16(s, 0x210E + bg * 2, 0x3FF);
    }
    w(s, 0x210B, 0x00); /* the tiles at word 0 */
    w(s, 0x210C, 0x00);
    return s;
}

/* A test tile's pixel: never 0, inside the depth. */
static uint8_t pat(int bpp, unsigned x, unsigned y) {
    unsigned max = (1u << bpp) - 1;
    return (uint8_t)((x * 3 + y * 5) % max + 1);
}

static void fill_map(snes_t *s, int bg, uint16_t entry) {
    for (unsigned r = 0; r < 64; r++)
        for (unsigned c = 0; c < 64; c++) snestu_map(s, bg, c, r, entry);
}

TEST(snes_ppu_bg_modes) {
    static const int depth[7][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
                                    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}};
    for (int mode = 0; mode < 7; mode++) {
        for (int bg = 0; bg < 4; bg++) {
            int bpp = depth[mode][bg];
            if (!bpp) continue;
            snes_t *s = scene((uint8_t)mode);
            uint8_t px[64];
            for (unsigned i = 0; i < 64; i++) px[i] = pat(bpp, i % 8, i / 8);
            snestu_tile(s, bpp, 1, px);
            snestu_tile(s, bpp, 2, px); /* the right half of a 16-wide tile (modes 5 and 6) */
            fill_map(s, bg, 0x0801); /* tile 1, palette 2 */
            w(s, 0x212C, (uint8_t)(1 << bg));
            w(s, 0x212D, (uint8_t)(1 << bg)); /* the sub screen gives modes 5 and 6 their even half-pixels */
            snes_run_frame(s);
            bool hires = mode >= 5;
            unsigned base = mode == 0 ? (unsigned)bg * 32 + 8 : bpp == 2 ? 8 : bpp == 4 ? 32 : 0;
            int bad = 0;
            for (unsigned y = 0; y < 16; y++)
                for (unsigned x = 0; x < 16; x++) {
                    uint16_t want = cg(s, base + pat(bpp, (hires ? x * 2 + 1 : x) % 8, y % 8));
                    if (hires) { /* the floor average of the even (sub) and odd (main) half-pixels */
                        uint16_t e = cg(s, base + pat(bpp, x * 2 % 8, y % 8)), o = want;
                        want = 0;
                        for (int c = 0; c < 15; c += 5)
                            want |= (uint16_t)((((e >> c) & 31) + ((o >> c) & 31)) / 2 << c);
                    }
                    if (snestu_px(s, x, y) != want) bad++;
                }
            if (bad) fprintf(stderr, "  mode %d bg %d: %d pixels\n", mode, bg + 1, bad);
            CHECK_EQ(bad, 0);
            snes_destroy(s);
        }
    }
}

/* Two layers covering the screen, each a solid tile with its own colour and the given priority bits. */
static uint16_t front(uint8_t mode, int a, int pa, int b, int pb) {
    snes_t *s = scene(mode);
    static const int depth[2][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}};
    uint8_t px[64];
    for (int k = 0; k < 2; k++) {
        int bg = k ? b : a, pr = k ? pb : pa;
        int bpp = (mode & 7) == 0 ? 2 : (mode & 7) == 1 ? depth[1][bg] : 4;
        memset(px, 1, sizeof px);
        snestu_tile(s, bpp, (unsigned)(10 + bg * 2), px);
        fill_map(s, bg, (uint16_t)(pr << 13 | (k + 1) << 10 | (10 + bg * 2)));
    }
    w(s, 0x212C, (uint8_t)(1 << a | 1 << b));
    snes_run_frame(s);
    uint16_t c = snestu_px(s, 40, 40);
    int bpp_a = (mode & 7) == 0 ? 2 : (mode & 7) == 1 ? depth[1][a] : 4;
    unsigned base_a = (mode & 7) == 0 ? (unsigned)a * 32 + 4 : bpp_a == 2 ? 4 : 16; /* palette 1 */
    uint16_t is_a = cg(s, base_a + 1);
    snes_destroy(s);
    return c == is_a ? 1 : 2;
}

TEST(snes_ppu_bg_priorities) {
    /* Mode 0: 1H 2H 1L 2L 3H 4H 3L 4L. */
    CHECK_EQ(front(0, 0, 0, 2, 1), 1); /* BG1 low before BG3 high */
    CHECK_EQ(front(0, 1, 1, 0, 0), 1); /* BG2 high before BG1 low */
    CHECK_EQ(front(0, 0, 0, 1, 0), 1); /* BG1 low before BG2 low */
    CHECK_EQ(front(0, 3, 1, 2, 0), 1); /* BG4 high before BG3 low */
    /* Mode 1: 1H 2H 1L 2L 3H 3L; with BGMODE bit 3, BG3 high before everything. */
    CHECK_EQ(front(1, 0, 0, 2, 1), 1);
    CHECK_EQ(front(0x09, 2, 1, 0, 1), 1);
    CHECK_EQ(front(0x09, 0, 0, 2, 0), 1); /* BG3 low stays at the back */
    CHECK_EQ(front(1, 1, 0, 0, 0), 2);    /* BG1 low before BG2 low */
    /* Modes 2-6: 1H 2H 1L 2L. */
    CHECK_EQ(front(2, 1, 1, 0, 0), 1);
    CHECK_EQ(front(2, 0, 1, 1, 1), 1);
    CHECK_EQ(front(2, 0, 0, 1, 0), 1);
}

/* BG1 in mode 3 (8 bpp): tile t (1-63) is solid colour t; map entry (c, r) holds tile (c + 7r) % 63 + 1. */
static snes_t *scroll_scene(uint8_t sc_size) {
    snes_t *s = scene(3);
    uint8_t px[64];
    for (unsigned t = 1; t < 64; t++) {
        memset(px, (int)t, sizeof px);
        snestu_tile(s, 8, t, px);
    }
    w(s, 0x2107, (uint8_t)(0x40 | sc_size));
    for (unsigned r = 0; r < (sc_size & 2 ? 64u : 32u); r++)
        for (unsigned c = 0; c < (sc_size & 1 ? 64u : 32u); c++) snestu_map(s, 0, c, r, (uint16_t)((c + 7 * r) % 63 + 1));
    w(s, 0x212C, 0x01);
    return s;
}

TEST(snes_ppu_bg_scroll) {
    static const struct { uint8_t size; uint16_t h, v; } cases[] = {
        {0, 0, 0x3FF}, {0, 5, 0x3FF}, {1, 256, 0}, {1, 1020, 3}, {2, 3, 300}, {3, 777, 1000}, {3, 1023, 1023}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        snes_t *s = scroll_scene(cases[i].size);
        w16(s, 0x210D, cases[i].h);
        w16(s, 0x210E, cases[i].v);
        snes_run_frame(s);
        unsigned wmask = cases[i].size & 1 ? 511 : 255, hmask = cases[i].size & 2 ? 511 : 255;
        int bad = 0;
        for (unsigned y = 0; y < 224; y += 7)
            for (unsigned x = 0; x < 256; x += 3) {
                unsigned X = (x + cases[i].h) & 1023 & wmask, Y = (y + 1 + cases[i].v) & 1023 & hmask;
                unsigned t = ((X >> 3) + 7 * (Y >> 3)) % 63 + 1;
                if (snestu_px(s, x, y) != cg(s, t)) bad++;
            }
        if (bad) fprintf(stderr, "  case %zu: %d pixels\n", i, bad);
        CHECK_EQ(bad, 0);
        snes_destroy(s);
    }
}

TEST(snes_ppu_bg_16x16) {
    for (int flip = 0; flip < 4; flip++) {
        snes_t *s = scene(0x11); /* mode 1, BG1 16x16 */
        uint8_t px[64];
        static const unsigned tiles[4] = {1, 2, 17, 18};
        for (int k = 0; k < 4; k++) {
            memset(px, k + 1, sizeof px);
            px[0] = 9; /* one marked corner: the flips show in it */
            snestu_tile(s, 4, tiles[k], px);
        }
        fill_map(s, 0, (uint16_t)(flip << 14 | 1));
        w(s, 0x212C, 0x01);
        snes_run_frame(s);
        /* The quarter at (qx, qy) shows tile 1 + qx + 16 qy, each mirrored by the flips. */
        for (int qy = 0; qy < 2; qy++)
            for (int qx = 0; qx < 2; qx++) {
                int sx = (flip & 1) ? 1 - qx : qx, sy = (flip & 2) ? 1 - qy : qy;
                uint16_t want = cg(s, (unsigned)(sx + 2 * sy + 1));
                CHECK_EQ(snestu_px(s, (unsigned)(qx * 8 + 4), (unsigned)(qy * 8 + 4)), want);
                unsigned cx = (unsigned)(qx * 8 + ((flip & 1) ? 7 : 0)), cy = (unsigned)(qy * 8 + ((flip & 2) ? 7 : 0));
                CHECK_EQ(snestu_px(s, cx, cy), cg(s, 9));
            }
        CHECK_EQ(snestu_px(s, 20, 4), snestu_px(s, 4, 4)); /* the next 16x16 entry */
        snes_destroy(s);
    }
}

/* Offset-per-tile: BG3's map row 0 (and row 1) gives each column after the first its own scroll. */
TEST(snes_ppu_offset_per_tile) {
    for (int mode = 2; mode <= 4; mode += 2) {
        snes_t *s = scroll_scene(3);
        w(s, 0x2105, (uint8_t)mode); /* BG1 is 4 or 8 bpp: tiles 1-15 keep their colour in 4 bpp too */
        if (mode == 2) {
            uint8_t px[64];
            for (unsigned t = 1; t < 64; t++) {
                memset(px, (int)(t % 15 + 1), sizeof px);
                snestu_tile(s, 4, t, px);
            }
        }
        w(s, 0x2109, 0x60); /* BG3's map at word $6000, its scroll 0 */
        w16(s, 0x2112, 0);
        /* Column 3 (screen x 24-31): H = 64; column 5: V = 16 (mode 2's second row; mode 4's bit 15). */
        snestu_map(s, 2, 2, 0, 0x2000 | 64);
        if (mode == 2) snestu_map(s, 2, 4, 1, 0x2000 | 16);
        else snestu_map(s, 2, 4, 0, 0x8000 | 0x2000 | 16);
        snestu_map(s, 2, 0, 0, 0x2000 | 128); /* column 1 */
        snes_run_frame(s);
        for (unsigned y = 0; y < 32; y += 5)
            for (unsigned x = 0; x < 64; x++) {
                unsigned col = x >> 3, X = x, Y = y + 1 + 0x3FF;
                if (col == 3) X = 64 + x;
                if (col == 1) X = 128 + x;
                if (col == 5) Y = 16 + y + 1;
                unsigned t = (((X & 511) >> 3) + 7 * ((Y & 511) >> 3)) % 63 + 1;
                unsigned want = mode == 2 ? t % 15 + 1 : t;
                if (snestu_px(s, x, y) != cg(s, want)) {
                    fprintf(stderr, "  mode %d x %u y %u\n", mode, x, y);
                    CHECK(0);
                    break;
                }
            }
        snes_destroy(s);
    }
}

TEST(snes_ppu_mosaic) {
    snes_t *s = scroll_scene(3);
    uint8_t px[64];
    for (unsigned i = 0; i < 64; i++) px[i] = (uint8_t)(i + 1);
    snestu_tile(s, 8, 5, px);
    fill_map(s, 0, 5);
    w(s, 0x2106, 0x31); /* 4 x 4, BG1 */
    snes_run_frame(s);
    int bad = 0, differ = 0;
    for (unsigned y = 0; y < 64; y++)
        for (unsigned x = 0; x < 64; x++) {
            if (snestu_px(s, x, y) != snestu_px(s, x & ~3u, y & ~3u)) bad++;
            if (snestu_px(s, x, y) != snestu_px(s, 0, 0)) differ++;
        }
    CHECK_EQ(bad, 0);
    CHECK(differ > 0);
    /* The block's top-left pixel is the source: BG row 1 (the first line, VOFS = -1 adds 1 then 0) and column 0. */
    CHECK_EQ(snestu_px(s, 5, 5), cg(s, px[4 * 8 + 4]));
    snes_destroy(s);
}

TEST(snes_ppu_direct_colour) {
    snes_t *s = scene(3);
    w(s, 0x2130, 0x01);
    uint8_t px[64];
    for (unsigned i = 0; i < 64; i++) px[i] = (uint8_t)(i * 37 + 1);
    snestu_tile(s, 8, 1, px);
    fill_map(s, 0, 0x1401); /* palette 5: bits 0 and 2 */
    w(s, 0x212C, 0x01);
    snes_run_frame(s);
    for (unsigned i = 0; i < 64; i++) {
        unsigned c = px[i], p = 5;
        uint16_t want = (uint16_t)(((c & 7) << 2 | (p & 1) << 1) | ((c >> 3 & 7) << 2 | (p & 2)) << 5 |
                                   ((c >> 6) << 3 | (p & 4)) << 10);
        CHECK_EQ(snestu_px(s, i % 8, i / 8), want);
    }
    snes_destroy(s);
}

/* scroll_scene's colour at screen x on line `line` (1-224) with these scroll values (its map is 64 x 64). */
static uint16_t scroll_px(const snes_t *s, unsigned x, unsigned line, unsigned hofs, unsigned vofs) {
    unsigned X = (x + hofs) & 511, Y = (line + vofs) & 511;
    return cg(s, ((X >> 3) + 7 * (Y >> 3)) % 63 + 1);
}

/* A scroll write in the middle of line 100 shows from line 101; an HDMA write shows on the line it comes before. */
TEST(snes_ppu_line_split) {
    snes_t *s = scroll_scene(3);
    snestu_go(s, 100, 600);
    w16(s, 0x210D, 8);
    snes_run_frame(s);
    for (unsigned x = 0; x < 256; x += 5) {
        CHECK_EQ(snestu_px(s, x, 98), scroll_px(s, x, 99, 0, 0x3FF));
        CHECK_EQ(snestu_px(s, x, 99), scroll_px(s, x, 100, 0, 0x3FF)); /* line 100 was drawn before the write */
        CHECK_EQ(snestu_px(s, x, 100), scroll_px(s, x, 101, 8, 0x3FF));
    }
    snes_destroy(s);
    /* HDMA: entry n (one line each) gives BG1HOFS = 8n at line n's HBlank, so line n + 1 (row n) shows it. */
    s = scroll_scene(3);
    uint8_t *t = s->wram + 0x4000;
    for (int i = 0; i < 100; i++) t[i * 3] = 1, t[i * 3 + 1] = (uint8_t)(i * 8), t[i * 3 + 2] = (uint8_t)(i * 8 >> 8);
    t[300] = 0;
    snes_debug_write(s, 0x4300, 0x02);
    snes_debug_write(s, 0x4301, 0x0D);
    snes_debug_write(s, 0x4302, 0x00);
    snes_debug_write(s, 0x4303, 0x40);
    snes_debug_write(s, 0x4304, 0x7E);
    snes_debug_write(s, 0x420C, 0x01);
    snes_run_frame(s); /* this frame's set-up is past: the next frame shows it */
    snes_run_frame(s);
    for (unsigned y = 0; y < 99; y++) CHECK_EQ(snestu_px(s, 0, y), scroll_px(s, 0, y + 1, y * 8, 0x3FF));
    snes_destroy(s);
}

TEST(snes_ppu_layers_off_skipped) {
    snes_t *s = scroll_scene(3);
    w(s, 0x212C, 0x00);
    w(s, 0x212D, 0x00);
    uint64_t n = s->ppu.tile_rows;
    snes_run_frame(s);
    CHECK_EQ(s->ppu.tile_rows, n);
    for (unsigned x = 0; x < 256; x += 17) CHECK_EQ(snestu_px(s, x, 50), cg(s, 0)); /* the backdrop */
    w(s, 0x212D, 0x01); /* on a sub screen nothing shows: not decoded */
    snes_run_frame(s);
    CHECK_EQ(s->ppu.tile_rows, n);
    w(s, 0x2130, 0x02), w(s, 0x2131, 0x20); /* colour math adds it to the backdrop: decoded */
    snes_run_frame(s);
#ifndef NDEBUG /* only the debug build counts */
    CHECK(s->ppu.tile_rows > n);
#endif
    snes_destroy(s);
}
