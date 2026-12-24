/* The Super FX's PLOT, RPIX, COLOR, GETC and CMODE with the pixel cache, in every depth and height (the 21b plan's
 * Task 5). The expected RAM bytes come from a reference written here: fullsnes's tile-number and address formulas
 * ("SNES Cart GSU-n Bitmap I/O") and the SNES's planar tile format (SNESdev wiki, "Tiles": bit planes in pairs, plane
 * 2k at +16k and plane 2k + 1 at +16k + 1 of a row's two bytes, the left pixel in bit 7). */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

enum { Z = 0x02, SG = 0x08, GO = 0x20 };

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define G(s) snes_debug_gsu(s)

typedef struct {
    uint8_t x, y, c;
} px_t;

static int depth_of(unsigned scmr) {
    static const int bpp[4] = {2, 4, 4, 8};
    return bpp[scmr & 3];
}

/* The address of the row's first byte, by the formulas, folded into the RAM. */
static uint32_t row_addr(const snes_t *s, unsigned scmr, unsigned por, unsigned scbr, unsigned x, unsigned y) {
    unsigned height = (scmr >> 4 & 2) | (scmr >> 2 & 1), tile;
    if (por & 0x10) height = 3;
    switch (height) {
    case 0: tile = x / 8 * 16 + y / 8; break;
    case 1: tile = x / 8 * 20 + y / 8; break;
    case 2: tile = x / 8 * 24 + y / 8; break;
    default: tile = y / 128 * 512 + x / 128 * 256 + (y / 8 % 16) * 16 + x / 8 % 16; break;
    }
    return (tile * (unsigned)depth_of(scmr) * 8 + scbr * 1024 + (y & 7) * 2) & s->sram_mask;
}

static unsigned ref_pixel(const snes_t *s, unsigned scmr, unsigned por, unsigned scbr, unsigned x, unsigned y) {
    uint32_t a = row_addr(s, scmr, por, scbr, x, y);
    unsigned c = 0;
    for (int p = 0; p < depth_of(scmr); p++)
        c |= (unsigned)(s->sram[(a + (unsigned)(p / 2) * 16 + (p & 1)) & s->sram_mask] >> (7 - (x & 7)) & 1) << p;
    return c;
}

static unsigned ram_bits(const snes_t *s) {
    unsigned n = 0;
    for (uint32_t i = 0; i <= s->sram_mask; i++)
        for (unsigned v = s->sram[i]; v; v &= v - 1) n++;
    return n;
}

static unsigned bits(unsigned v) {
    unsigned n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

static void go(snes_t *s, uint8_t scmr, const uint8_t *code, size_t n) {
    snestu_gsu_code(s, 0x8100, code, n);
    W(0x3030, 0x00);
    W(0x303A, scmr | 0x18);
    W(0x3034, 0x00);
    W(0x301E, 0x00), W(0x301F, 0x81);
    for (int f = 0; f < 3 && (G(s)->sfr & GO); f++) snes_run_frame(s);
    CHECK_EQ(G(s)->sfr & GO, 0);
}

/* CMODE por; then COLOR c and PLOT at (x, y) for each pixel; RPIX at the end when asked (the flush); STOP. */
static void plot(snes_t *s, uint8_t scmr, uint8_t por, const px_t *px, size_t n, bool flush) {
    uint8_t code[1024];
    size_t k = 0;
    code[k++] = 0xF0, code[k++] = por, code[k++] = 0x00, code[k++] = 0x3D, code[k++] = 0x4E;
    for (size_t i = 0; i < n; i++) {
        code[k++] = 0xF0, code[k++] = px[i].c, code[k++] = 0x00, code[k++] = 0x4E; /* IWT R0,#c; COLOR */
        code[k++] = 0xF1, code[k++] = px[i].x, code[k++] = 0x00;                   /* IWT R1,#x */
        code[k++] = 0xF2, code[k++] = px[i].y, code[k++] = 0x00;                   /* IWT R2,#y */
        code[k++] = 0x4C;                                                          /* PLOT */
    }
    if (flush) code[k++] = 0x3D, code[k++] = 0x4C;
    code[k++] = 0x00, code[k++] = 0x01;
    go(s, scmr, code, k);
}

TEST(snes_gsu_plot_depths) {
    static const uint8_t scmrs[] = {0x00, 0x01, 0x02, 0x03}; /* 2, 4, 4 (the reserved value) and 8 bpp */
    static const uint8_t cols[] = {0x01, 0x02, 0x03, 0x04, 0x08, 0x0F, 0x10, 0x5A, 0x80, 0xFF};
    for (int d = 0; d < 4; d++) {
        snes_t *s = snestu_fx_machine(32, 0x15, 6); /* 64 KiB */
        memset(s->sram, 0, s->sram_mask + 1);
        unsigned mask = (1u << depth_of(scmrs[d])) - 1, want_bits = 0;
        px_t px[10];
        for (int i = 0; i < 10; i++) px[i] = (px_t){(uint8_t)(3 + 9 * i), (uint8_t)(5 + i), cols[i]};
        plot(s, scmrs[d], 0x01, px, 10, true); /* POR bit 0: colour 0 is drawn too */
        for (int i = 0; i < 10; i++) {
            CHECK_EQ(ref_pixel(s, scmrs[d], 0, 0, px[i].x, px[i].y), cols[i] & mask);
            want_bits += bits(cols[i] & mask);
        }
        CHECK_EQ(ram_bits(s), want_bits); /* and nothing else was written */
        CHECK_EQ(G(s)->r[1], 3 + 9 * 9 + 1); /* PLOT moves R1 on */
        CHECK_EQ(G(s)->r[2], 14);
        CHECK(snes_save_dirty(s));
        snes_destroy(s);
    }
}

TEST(snes_gsu_plot_heights) {
    /* Worked by hand, 2 bpp, colour 1, SCBR 0: (255, 127) is tile 31 x 16 + 15 = 511, row 7: 511 x 16 + 14, bit 0;
     * height 160: 31 x 20 + 19 = 639; height 192: 31 x 24 + 23 = 767; OBJ mode (200, 200): 512 + 256 + 9 x 16 + 9
     * = 921, row 0, bit 7. */
    static const struct {
        uint8_t scmr, por, x, y;
        uint32_t addr;
        uint8_t byte;
    } c[] = {{0x00, 0x00, 255, 127, 511 * 16 + 14, 0x01}, {0x04, 0x00, 255, 159, 639 * 16 + 14, 0x01},
             {0x20, 0x00, 255, 191, 767 * 16 + 14, 0x01}, {0x24, 0x00, 200, 200, 921 * 16, 0x80},
             {0x00, 0x10, 200, 200, 921 * 16, 0x80},      {0x00, 0x00, 0, 0, 0, 0x80},
             {0x00, 0x00, 8, 8, 17 * 16, 0x80}};
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        snes_t *s = snestu_fx_machine(32, 0x15, 5);
        memset(s->sram, 0, s->sram_mask + 1);
        px_t px = {c[i].x, c[i].y, 1};
        plot(s, c[i].scmr, c[i].por, &px, 1, true);
        CHECK_EQ(s->sram[c[i].addr], c[i].byte);
        CHECK_EQ(ram_bits(s), 1);
        CHECK_EQ(row_addr(s, c[i].scmr, c[i].por, 0, c[i].x, c[i].y), c[i].addr); /* the reference agrees */
        snes_destroy(s);
    }
    /* SCBR counts kilobytes; 4 and 8 bpp tiles are 32 and 64 bytes with the plane pairs 16 apart. */
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    memset(s->sram, 0, s->sram_mask + 1);
    W(0x3038, 0x03);
    px_t px = {9, 10, 0xFF};
    plot(s, 0x03, 0x00, &px, 1, true);
    uint32_t a = 17 * 64 + 3 * 1024 + 4;
    for (unsigned k = 0; k < 4; k++) {
        CHECK_EQ(s->sram[a + k * 16], 0x40);
        CHECK_EQ(s->sram[a + k * 16 + 1], 0x40);
    }
    CHECK_EQ(ram_bits(s), 8);
    memset(s->sram, 0, s->sram_mask + 1);
    plot(s, 0x01, 0x00, &px, 1, true);
    a = 17 * 32 + 3 * 1024 + 4;
    CHECK_EQ(s->sram[a], 0x40);
    CHECK_EQ(s->sram[a + 17], 0x40);
    CHECK_EQ(ram_bits(s), 4);
    snes_destroy(s);
}

TEST(snes_gsu_plot_cache_flush) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    memset(s->sram, 0xAA, s->sram_mask + 1);
    /* 8 pixels of one row (x 8-15, y 0: tile 16, address 256): written as whole bytes with no RPIX, whatever the
     * RAM held. */
    px_t row[8];
    for (int i = 0; i < 8; i++) row[i] = (px_t){(uint8_t)(8 + i), 0, 1};
    plot(s, 0x00, 0x00, row, 8, false);
    CHECK_EQ(s->sram[256], 0xFF);
    CHECK_EQ(s->sram[257], 0x00);
    CHECK_EQ(s->sram[258], 0xAA);
    /* 3 pixels (x 16-18): they wait in the cache until RPIX, then merge with what the RAM holds. */
    for (int i = 0; i < 3; i++) row[i].x = (uint8_t)(16 + i);
    plot(s, 0x00, 0x00, row, 3, true);
    CHECK_EQ(s->sram[512], 0xEA);
    CHECK_EQ(s->sram[513], 0x0A);
    /* A pixel on another row sends the cached row to the RAM; the new one waits. */
    memset(s->sram, 0, s->sram_mask + 1);
    static const px_t two[] = {{0, 0, 1}, {0, 1, 1}};
    plot(s, 0x00, 0x00, two, 2, false);
    CHECK_EQ(s->sram[0], 0x80);
    CHECK_EQ(s->sram[2], 0x00);
    /* A change of the screen mode (SCMR) writes it out as the old mode had it. */
    W(0x303A, 0x01);
    CHECK_EQ(s->sram[2], 0x80);
    CHECK_EQ(ram_bits(s), 2);
    /* The same X block on another line is another row; the same row again goes on filling. */
    memset(s->sram, 0, s->sram_mask + 1);
    static const px_t mix[] = {{0, 0, 1}, {1, 0, 1}, {0, 0, 2}};
    plot(s, 0x00, 0x00, mix, 3, true);
    CHECK_EQ(s->sram[0], 0x40);
    CHECK_EQ(s->sram[1], 0x80);
    snes_destroy(s);
}

TEST(snes_gsu_plot_transparent) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    static const struct {
        uint8_t scmr, por, colour;
        bool drawn;
    } c[] = {{0x00, 0x00, 0x00, false}, {0x00, 0x01, 0x00, true},  {0x00, 0x00, 0x04, false}, /* 2 bpp: bits 0-1 */
             {0x00, 0x00, 0x05, true},  {0x01, 0x00, 0x10, false}, {0x01, 0x00, 0x11, true},  /* 4 bpp: bits 0-3 */
             {0x01, 0x01, 0x10, true},  {0x03, 0x00, 0x00, false}, {0x03, 0x00, 0x10, true},  /* 8 bpp: all 8 */
             {0x03, 0x01, 0x00, true}};
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        memset(s->sram, 0xFF, s->sram_mask + 1);
        px_t px = {0, 0, c[i].colour};
        plot(s, c[i].scmr, c[i].por, &px, 1, true);
        unsigned mask = (1u << depth_of(c[i].scmr)) - 1;
        CHECK_EQ(ref_pixel(s, c[i].scmr, 0, 0, 0, 0), c[i].drawn ? c[i].colour & mask : mask);
        CHECK_EQ(G(s)->r[1], 1); /* R1 moves on either way */
    }
    /* 8 bpp with freeze-high: only the low nibble is tested. COLR = $5C, then CMODE $08, COLOR $A0 gives $50. */
    memset(s->sram, 0xFF, s->sram_mask + 1);
    static const uint8_t code[] = {0xF0, 0x5C, 0x00, 0x4E, 0xF0, 0x08, 0x00, 0x3D, 0x4E, 0xF0, 0xA0, 0x00, 0x4E,
                                   0xF1, 0x00, 0x00, 0xF2, 0x00, 0x00, 0x4C, 0x3D, 0x4C, 0x00, 0x01};
    go(s, 0x03, code, sizeof code);
    CHECK_EQ(G(s)->colr, 0x50);
    CHECK_EQ(ref_pixel(s, 0x03, 0, 0, 0, 0), 0xFF);
    snes_destroy(s);
}

TEST(snes_gsu_plot_dither) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    static const px_t px[] = {{0, 0, 0x21}, {1, 0, 0x21}, {0, 1, 0x21}, {1, 1, 0x21}};
    /* 4 bpp and 2 bpp with POR bit 1: where X + Y is odd the high nibble is drawn. */
    memset(s->sram, 0, s->sram_mask + 1);
    plot(s, 0x01, 0x02, px, 4, true);
    CHECK_EQ(ref_pixel(s, 0x01, 0, 0, 0, 0), 1);
    CHECK_EQ(ref_pixel(s, 0x01, 0, 0, 1, 0), 2);
    CHECK_EQ(ref_pixel(s, 0x01, 0, 0, 0, 1), 2);
    CHECK_EQ(ref_pixel(s, 0x01, 0, 0, 1, 1), 1);
    memset(s->sram, 0, s->sram_mask + 1);
    plot(s, 0x00, 0x02, px, 4, true);
    CHECK_EQ(ref_pixel(s, 0x00, 0, 0, 0, 0), 1);
    CHECK_EQ(ref_pixel(s, 0x00, 0, 0, 1, 0), 2);
    /* 8 bpp does not dither. */
    memset(s->sram, 0, s->sram_mask + 1);
    plot(s, 0x03, 0x02, px, 4, true);
    CHECK_EQ(ref_pixel(s, 0x03, 0, 0, 1, 0), 0x21);
    /* Without the bit: no dither. */
    memset(s->sram, 0, s->sram_mask + 1);
    plot(s, 0x01, 0x00, px, 4, true);
    CHECK_EQ(ref_pixel(s, 0x01, 0, 0, 1, 0), 1);
    snes_destroy(s);
}

TEST(snes_gsu_color_modes) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    s->rom[0x1000] = 0xA3;
#define COLR_AFTER(...) \
    do { \
        static const uint8_t code_[] = {0xF0, 0x00, 0x00, 0x3D, 0x4E, 0xF0, 0x5C, 0x00, 0x4E, __VA_ARGS__, 0x00, 0x01}; \
        go(s, 0x00, code_, sizeof code_); \
    } while (0)
    /* Each starts with CMODE 0 and COLOR $5C. */
    COLR_AFTER(0xF0, 0xA3, 0x00, 0x4E); /* COLOR $A3 */
    CHECK_EQ(G(s)->colr, 0xA3);
    COLR_AFTER(0xF0, 0x04, 0x00, 0x3D, 0x4E, 0xF0, 0xA3, 0x00, 0x4E); /* POR bit 2: the high nibble in both */
    CHECK_EQ(G(s)->colr, 0xAA);
    CHECK_EQ(G(s)->por, 0x04);
    COLR_AFTER(0xF0, 0x08, 0x00, 0x3D, 0x4E, 0xF0, 0xA3, 0x00, 0x4E); /* bit 3: the old high nibble stays */
    CHECK_EQ(G(s)->colr, 0x53);
    COLR_AFTER(0xF0, 0x0C, 0x00, 0x3D, 0x4E, 0xF0, 0xA3, 0x00, 0x4E); /* both */
    CHECK_EQ(G(s)->colr, 0x5A);
    COLR_AFTER(0xF0, 0xFF, 0x00, 0x3D, 0x4E); /* CMODE keeps 5 bits */
    CHECK_EQ(G(s)->por, 0x1F);
    /* GETC: the same from the ROM buffer ($00:9000 = $A3). */
    COLR_AFTER(0xFE, 0x00, 0x90, 0xDF);
    CHECK_EQ(G(s)->colr, 0xA3);
    COLR_AFTER(0xF0, 0x04, 0x00, 0x3D, 0x4E, 0xFE, 0x00, 0x90, 0xDF);
    CHECK_EQ(G(s)->colr, 0xAA);
    COLR_AFTER(0xF0, 0x08, 0x00, 0x3D, 0x4E, 0xFE, 0x00, 0x90, 0xDF);
    CHECK_EQ(G(s)->colr, 0x53);
#undef COLR_AFTER
    snes_destroy(s);
}

TEST(snes_gsu_rpix_reads) {
    static const uint8_t scmrs[] = {0x00, 0x01, 0x03};
    for (int d = 0; d < 3; d++) {
        snes_t *s = snestu_fx_machine(32, 0x15, 5);
        memset(s->sram, 0, s->sram_mask + 1);
        unsigned mask = (1u << depth_of(scmrs[d])) - 1;
        /* COLOR $E7; PLOT (20, 30); then RPIX there into R3 (the pixel is still in the cache: RPIX writes it out
         * first), and at (21, 30) into R4. */
        static const uint8_t code[] = {0xF0, 0x01, 0x00, 0x3D, 0x4E, 0xF0, 0xE7, 0x00, 0x4E, 0xF1, 20,   0x00,
                                       0xF2, 30,   0x00, 0x4C, 0xF1, 20,   0x00, 0x13, 0x3D, 0x4C, 0xD1, 0x14,
                                       0x3D, 0x4C, 0x00, 0x01};
        go(s, scmrs[d], code, sizeof code);
        CHECK_EQ(G(s)->r[3], 0xE7 & mask);
        CHECK_EQ(G(s)->r[4], 0);
        CHECK_EQ(G(s)->sfr & (Z | SG), Z);
        CHECK_EQ(G(s)->r[1], 21); /* RPIX leaves R1 alone */
        CHECK_EQ(ref_pixel(s, scmrs[d], 0, 0, 20, 30), 0xE7 & mask);
        snes_destroy(s);
    }
}

/* Review Focus 2: X and Y = 255 in every height and depth with the screen at the RAM's last kilobytes. */
TEST(snes_gsu_plot_edges) {
    static const uint8_t depths[] = {0x00, 0x01, 0x02, 0x03}, heights[] = {0x00, 0x04, 0x20, 0x24};
    static const int ram_exp[] = {5, 7, 0};
    for (int r = 0; r < 3; r++)
        for (int d = 0; d < 4; d++)
            for (int h = 0; h < 4; h++)
                for (unsigned por = 0; por <= 0x10; por += 0x10) {
                    snes_t *s = snestu_fx_machine(32, 0x15, ram_exp[r]);
                    uint8_t scmr = depths[d] | heights[h];
                    static const px_t px[] = {{255, 255, 0xFF}, {0, 255, 0xFF}, {255, 0, 0xFF}};
                    W(0x3038, 0xFF);
                    if (s->sram) memset(s->sram, 0, s->sram_mask + 1);
                    plot(s, scmr, (uint8_t)por, px, 3, true);
                    if (s->sram) {
                        unsigned mask = (1u << depth_of(scmr)) - 1;
                        CHECK_EQ(ref_pixel(s, scmr, por, 0xFF, 255, 255), mask);
                        CHECK_EQ(ref_pixel(s, scmr, por, 0xFF, 0, 255), mask);
                        CHECK_EQ(ref_pixel(s, scmr, por, 0xFF, 255, 0), mask);
                        CHECK_EQ(ram_bits(s), 3 * (unsigned)depth_of(scmr));
                    }
                    snes_destroy(s);
                }
}

/* Each RAM byte the pixel cache moves costs a RAM byte's time (3 cycles at 10.74 MHz), beside the code's 3 a byte. */
TEST(snes_gsu_plot_cycles) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* IWT R0,#1; COLOR; IWT R1,#0; IWT R2,#0; 8 x PLOT; STOP: 20 bytes fetched; the full row is 2 bytes written. */
    static const uint8_t full[] = {0xF0, 0x01, 0x00, 0x4E, 0xF1, 0x00, 0x00, 0xF2, 0x00, 0x00, 0x4C, 0x4C,
                                   0x4C, 0x4C, 0x4C, 0x4C, 0x4C, 0x4C, 0x00, 0x01};
    uint64_t c0 = snes_debug_gsu_cycles(s);
    go(s, 0x00, full, sizeof full);
    CHECK_EQ(snes_debug_gsu_cycles(s) - c0, 20 * 3 + 2 * 3);
    /* One PLOT, then RPIX: 15 bytes fetched; the part row is read and written (4 bytes), RPIX reads its 2. */
    static const uint8_t part[] = {0xF0, 0x01, 0x00, 0x4E, 0xF1, 0x00, 0x00, 0xF2, 0x00, 0x00, 0x4C, 0x3D, 0x4C, 0x00, 0x01};
    c0 = snes_debug_gsu_cycles(s);
    go(s, 0x00, part, sizeof part);
    CHECK_EQ(snes_debug_gsu_cycles(s) - c0, 15 * 3 + 4 * 3 + 2 * 3);
    snes_destroy(s);
}

/* Milestone 21c: every depth and all 256 combinations of plotted pixels, random pixels over random RAM, against the
 * bit-by-bit loop the flush had before. */
TEST(snes_gsu_flush_matches_bitwise) {
    static const uint8_t depth[4] = {2, 4, 4, 8};
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    size_t size = s->sram_mask + 1;
    uint8_t *ref = malloc(size);
    uint32_t x = 0xF1;
    int bad = 0;
#define RND (x ^= x << 13, x ^= x >> 17, x ^= x << 5, (uint8_t)(x >> 7))
    for (size_t i = 0; i < size; i++) s->sram[i] = RND;
    memcpy(ref, s->sram, size);
    for (unsigned md = 0; md < 4; md++)
        for (unsigned flags = 0; flags < 256; flags++) {
            snes_gsu_t *g = &s->gsu;
            g->r.scmr = (uint8_t)md, g->px_flags = (uint8_t)flags, g->px_x = RND & 0xF8, g->px_y = RND & 0x7F;
            for (int i = 0; i < 8; i++) g->px[i] = RND;
            uint32_t a = ((g->px_x >> 3) * 16u + (g->px_y >> 3)) * depth[md] * 8u + (g->px_y & 7) * 2u; /* height 128 */
            for (unsigned p = 0; flags && p < depth[md]; p++) {
                uint8_t v = 0, *m = &ref[(a + (p >> 1) * 16 + (p & 1)) & (size - 1)];
                for (unsigned i = 0; i < 8; i++) v |= (uint8_t)((g->px[i] >> p & 1) << (7 - i));
                *m = (uint8_t)((*m & ~flags) | (v & flags));
            }
            bad += snes_gsu_pixel_flush(s) != (flags == 0 ? 0u : flags == 0xFF ? depth[md] : depth[md] * 2u) || g->px_flags;
        }
#undef RND
    CHECK_EQ(bad, 0);
    CHECK(!memcmp(s->sram, ref, size));
    free(ref);
    snes_destroy(s);
}
