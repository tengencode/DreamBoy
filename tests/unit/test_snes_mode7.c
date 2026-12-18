#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 12: mode 7. The map and tiles are written into VRAM directly; the registers through the bus. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

static void w16(snes_t *s, uint32_t reg, uint16_t v) {
    w(s, reg, (uint8_t)v);
    w(s, reg, (uint8_t)(v >> 8));
}

static uint16_t cg(const snes_t *s, unsigned i) {
    return (uint16_t)((s->ppu.cgram[i * 2] | s->ppu.cgram[i * 2 + 1] << 8) & 0x7FFF);
}

/* The map pixel at (X, Y) of the 1,024-square plane: tile (X / 8 + 3 Y / 8) & 255, whose pixel (u, v) is colour
 * (tile + 8 v + u) & 255, 0 made 1. */
static unsigned map_px(unsigned X, unsigned Y) {
    unsigned t = ((X & 1023) / 8 + 3 * ((Y & 1023) / 8)) & 255, c = (t + 8 * (Y & 7) + (X & 7)) & 255;
    return c ? c : 1;
}

/* Mode 7, BG1 on the main screen, the identity matrix, M7VOFS = -1 (the first line shows map row 0). */
static snes_t *scene(void) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    for (unsigned i = 0; i < 256; i++) {
        uint16_t c = (uint16_t)((i * 0x1F3 + 0x421) & 0x7FFF);
        s->ppu.cgram[i * 2] = (uint8_t)c, s->ppu.cgram[i * 2 + 1] = (uint8_t)(c >> 8);
    }
    for (unsigned ty = 0; ty < 128; ty++)
        for (unsigned tx = 0; tx < 128; tx++) s->ppu.vram[(ty * 128 + tx) * 2] = (uint8_t)((tx + 3 * ty) & 255);
    for (unsigned t = 0; t < 256; t++)
        for (unsigned i = 0; i < 64; i++) {
            unsigned c = (t + i) & 255;
            s->ppu.vram[(t * 64 + i) * 2 + 1] = (uint8_t)(c ? c : 1);
        }
    w(s, 0x2100, 0x0F);
    w(s, 0x2105, 0x07);
    w16(s, 0x211B, 0x0100), w16(s, 0x211C, 0), w16(s, 0x211D, 0), w16(s, 0x211E, 0x0100);
    w16(s, 0x211F, 0), w16(s, 0x2120, 0);
    w16(s, 0x210D, 0), w16(s, 0x210E, 0x1FFF);
    w(s, 0x212C, 0x01);
    return s;
}

/* Counts the pixels of rows 0-223 (every `step`th) that differ from want(x, line). */
static int differ(const snes_t *s, unsigned (*want)(unsigned x, unsigned line), int step) {
    int bad = 0;
    for (unsigned y = 0; y < 224; y += (unsigned)step)
        for (unsigned x = 0; x < 256; x++)
            if (snestu_px(s, x, y) != cg(s, want(x, y + 1))) bad++;
    return bad;
}

static unsigned identity(unsigned x, unsigned line) {
    return map_px(x, line - 1);
}

static unsigned mosaic4(unsigned x, unsigned line) {
    return map_px(x & ~3u, (line - 1) & ~3u);
}

TEST(snes_mode7_identity) {
    snes_t *s = scene();
    snes_run_frame(s);
    CHECK_EQ(differ(s, identity, 1), 0);
    w(s, 0x2106, 0x31); /* 4 x 4 mosaic on BG1 */
    snes_run_frame(s);
    CHECK_EQ(differ(s, mosaic4, 1), 0);
    snes_destroy(s);
}

static unsigned rot90(unsigned x, unsigned line) {
    return map_px(line, (1024 - x) & 1023);
}

static unsigned rot180(unsigned x, unsigned line) {
    return map_px((1024 - x) & 1023, (1024 - line) & 1023);
}

static unsigned flip_h(unsigned x, unsigned line) {
    return map_px(255 - x, line - 1);
}

TEST(snes_mode7_rotation) {
    /* 90 degrees: A = 0, B = 1, C = -1, D = 0; centre and offsets 0. Screen (x, line) shows map (line, -x). */
    snes_t *s = scene();
    w16(s, 0x211B, 0), w16(s, 0x211C, 0x0100), w16(s, 0x211D, 0xFF00), w16(s, 0x211E, 0);
    w16(s, 0x210E, 0);
    snes_run_frame(s);
    CHECK_EQ(differ(s, rot90, 1), 0);
    /* 180 degrees: A = D = -1. */
    w16(s, 0x211B, 0xFF00), w16(s, 0x211C, 0), w16(s, 0x211D, 0), w16(s, 0x211E, 0xFF00);
    snes_run_frame(s);
    CHECK_EQ(differ(s, rot180, 1), 0);
    snes_destroy(s);
    /* M7SEL bit 0: the screen flipped left to right. */
    s = scene();
    w(s, 0x211A, 0x01);
    snes_run_frame(s);
    CHECK_EQ(differ(s, flip_h, 2), 0);
    snes_destroy(s);
}

TEST(snes_mode7_wrap_modes) {
    /* M7HOFS = 1,000: from x = 24 the plane's X passes 1,023; M7HOFS = -16: x below 16 is left of 0. */
    static const uint16_t hofs[2] = {1000, 0x1FF0};
    for (int k = 0; k < 2; k++)
        for (int wrap = 0; wrap < 4; wrap++) {
            snes_t *s = scene();
            w16(s, 0x210D, hofs[k]);
            w(s, 0x211A, (uint8_t)(wrap << 6));
            snes_run_frame(s);
            int off = k ? -16 : 1000, bad = 0;
            for (unsigned y = 0; y < 224; y += 9)
                for (unsigned x = 0; x < 256; x++) {
                    int X = (int)x + off;
                    unsigned Y = y, want;
                    if (X >= 0 && X < 1024) want = cg(s, map_px((unsigned)X, Y));
                    else if (wrap < 2) want = cg(s, map_px((unsigned)X & 1023, Y));
                    else if (wrap == 2) want = cg(s, 0); /* transparent: the backdrop */
                    else want = cg(s, (8 * (Y & 7) + ((unsigned)X & 7)) ? 8 * (Y & 7) + ((unsigned)X & 7) : 1); /* tile 0 */
                    if (snestu_px(s, x, y) != want) bad++;
                }
            if (bad) fprintf(stderr, "  offset %d wrap %d: %d pixels\n", off, wrap, bad);
            CHECK_EQ(bad, 0);
            snes_destroy(s);
        }
}

TEST(snes_mode7_extbg) {
    /* SETINI bit 6: BG2 is the same plane, its colour the low 7 bits, bit 7 its priority. Order: S3 S2 2H S1 1 S0 2L. */
    snes_t *s = scene();
    w(s, 0x2133, 0x40);
    w(s, 0x212C, 0x02);
    snes_run_frame(s);
    int bad = 0;
    for (unsigned y = 0; y < 224; y += 7)
        for (unsigned x = 0; x < 256; x++) {
            unsigned c = map_px(x, y) & 0x7F;
            if (snestu_px(s, x, y) != (c ? cg(s, c) : cg(s, 0))) bad++;
        }
    CHECK_EQ(bad, 0);
    /* BG1 and BG2 together: BG2's high pixels cover BG1, its low ones are behind. */
    w(s, 0x212C, 0x03);
    snes_run_frame(s);
    bad = 0;
    for (unsigned y = 0; y < 224; y += 7)
        for (unsigned x = 0; x < 256; x++) {
            unsigned c = map_px(x, y);
            if (snestu_px(s, x, y) != cg(s, (c & 0x80) && (c & 0x7F) ? c & 0x7F : c)) bad++;
        }
    CHECK_EQ(bad, 0);
    /* A sprite of priority 1 sits between: in front of BG1, behind BG2's high pixels. Its tile (solid colour 1) is
     * at word $6000, past the plane. */
    for (unsigned i = 0; i < 128; i++) s->ppu.oam[i * 4 + 1] = 0xE0;
    for (unsigned i = 0; i < 8; i++) s->ppu.vram[(0x6000 + i) * 2] = 0xFF;
    s->ppu.oam[0] = 100, s->ppu.oam[1] = 100, s->ppu.oam[2] = 0, s->ppu.oam[3] = 0x10;
    w(s, 0x2101, 0x03);
    w(s, 0x212C, 0x13);
    snes_run_frame(s);
    bad = 0;
    for (unsigned y = 100; y < 108; y++)
        for (unsigned x = 100; x < 108; x++) {
            unsigned c = map_px(x, y);
            if (snestu_px(s, x, y) != ((c & 0x80) && (c & 0x7F) ? cg(s, c & 0x7F) : cg(s, 129))) bad++;
        }
    CHECK_EQ(bad, 0);
    snes_destroy(s);
}

TEST(snes_mode7_extremes) {
    static const uint16_t mat[] = {0x7FFF, 0x8000, 0x8001, 0xFFFF, 0x0000};
    static const uint16_t ofs[] = {0x0FFF, 0x1000, 0x1FFF, 0x0000};
    for (int wrap = 0; wrap < 4; wrap++)
        for (size_t i = 0; i < 5; i++)
            for (size_t j = 0; j < 4; j++) {
                snes_t *s = scene();
                w(s, 0x211A, (uint8_t)(wrap << 6 | (i & 3)));
                w16(s, 0x211B, mat[i]), w16(s, 0x211C, mat[(i + 1) % 5]), w16(s, 0x211D, mat[(i + 2) % 5]);
                w16(s, 0x211E, mat[(i + 3) % 5]);
                w16(s, 0x211F, ofs[j]), w16(s, 0x2120, ofs[(j + 1) % 4]);
                w16(s, 0x210D, ofs[(j + 2) % 4]), w16(s, 0x210E, ofs[(j + 3) % 4]);
                w(s, 0x2133, (uint8_t)(i & 1 ? 0x40 : 0));
                w(s, 0x212C, 0x03), w(s, 0x2106, (uint8_t)(j << 4 | 3));
                snes_run_frame(s);
                snes_run_frame(s);
                CHECK(snes_debug_frames(s) >= 1);
                snes_destroy(s);
            }
}

static unsigned hdma_a(unsigned x, unsigned line) {
    unsigned y = line - 1; /* row y shows HDMA entry y's M7A: 1 on even rows, 2 on odd ones */
    return map_px(y & 1 ? 2 * x : x, y);
}

TEST(snes_mode7_hdma_per_line) {
    snes_t *s = scene();
    uint8_t *t = s->wram + 0x4000;
    for (int i = 0; i < 224; i++) t[i * 3] = 1, t[i * 3 + 1] = 0, t[i * 3 + 2] = (uint8_t)(i & 1 ? 2 : 1);
    t[224 * 3] = 0;
    w(s, 0x4300, 0x02), w(s, 0x4301, 0x1B), w(s, 0x4302, 0x00), w(s, 0x4303, 0x40), w(s, 0x4304, 0x7E);
    w(s, 0x420C, 0x01);
    snes_run_frame(s);
    snes_run_frame(s);
    CHECK_EQ(differ(s, hdma_a, 1), 0);
    snes_destroy(s);
}
