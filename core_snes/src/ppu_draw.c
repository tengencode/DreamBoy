/* The line renderer: the backgrounds of modes 0-6 into the 256-wide picture. Sources: SNESdev wiki, "Backgrounds",
 * "Tiles", "Tilemaps", "Offset-per-tile", "Mosaic" and "PPU registers"; fullsnes, "SNES PPU BG Control", "SNES PPU
 * Video Memory (VRAM)", "SNES PPU Offset-Per-Tile Mode", "SNES PPU Color Palette Memory (CGRAM)" (direct colour). */
#include "snes_internal.h"

/* Each mode's layers and their depths (bits per pixel; 0: no layer). Mode 7 comes with Task 12. */
static const uint8_t depth[8][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
                                    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {0, 0, 0, 0}};

/* Each layer's place in the mode's order, by its tiles' priority bit (higher is in front). The sprites' places sit
 * between them (Task 11): mode 0 S3 1H 2H S2 1L 2L S1 3H 4H S0 3L 4L; mode 1 S3 1H 2H S2 1L 2L S1 3H S0 3L, or with
 * BGMODE bit 3 3H S3 1H 2H S2 1L 2L S1 S0 3L; modes 2-6 S3 1H S2 2H S1 1L S0 2L. */
static const uint8_t rank_m0[4][2] = {{8, 11}, {7, 10}, {2, 5}, {1, 4}};
static const uint8_t rank_m1[4][2] = {{6, 9}, {5, 8}, {1, 3}, {0, 0}};
static const uint8_t rank_m1_bg3[4][2] = {{5, 8}, {4, 7}, {1, 10}, {0, 0}};
static const uint8_t rank_m2[4][2] = {{3, 7}, {1, 5}, {0, 0}, {0, 0}};

typedef struct {
    uint16_t col[256]; /* BGR555 */
    uint8_t rank[256]; /* 0: transparent */
} layer_t;

static inline uint16_t vword(const snes_ppu_t *p, unsigned a) {
    a &= 0x7FFF;
    return (uint16_t)(p->vram[a * 2] | p->vram[a * 2 + 1] << 8);
}

static inline uint16_t cgram(const snes_ppu_t *p, unsigned i) {
    return (uint16_t)((p->cgram[i * 2] | p->cgram[i * 2 + 1] << 8) & 0x7FFF);
}

/* The map entry for tile column tx, row ty (in map entries) of a BGnSC map: 32 x 32 screens, side by side. */
static inline unsigned map_addr(uint8_t sc, unsigned tx, unsigned ty) {
    unsigned a = (unsigned)(sc & 0xFC) << 8 | (ty & 31) << 5 | (tx & 31);
    if ((tx & 32) && (sc & 1)) a += 0x400;
    if ((ty & 32) && (sc & 2)) a += sc & 1 ? 0x800 : 0x400;
    return a;
}

/* One row of a tile, 8 pixels at once: each a colour number (0 = transparent), left to right. */
static void tile_row(snes_ppu_t *p, unsigned base, unsigned tile, unsigned row, int bpp, uint8_t out[8]) {
    unsigned a = base + tile * (unsigned)bpp * 4 + row; /* 8, 16 or 32 words a tile; planes in pairs, 8 words apart */
    for (int i = 0; i < 8; i++) out[i] = 0;
    for (int k = 0; k < bpp; k += 2) {
        uint16_t wd = vword(p, a + (unsigned)k * 4);
        for (int i = 0; i < 8; i++) out[i] |= (uint8_t)(((wd >> (7 - i)) & 1) << k | ((wd >> (15 - i)) & 1) << (k + 1));
    }
#ifndef NDEBUG
    p->tile_rows++;
#endif
}

/* Direct colour (CGWSEL bit 0, 8 bpp): the colour number is BBGGGRRR, the palette bits add one more bit each. */
static inline uint16_t direct(unsigned c, unsigned pal) {
    return (uint16_t)(((c & 7) << 2 | (pal & 1) << 1) | ((c >> 3 & 7) << 2 | (pal & 2)) << 5 |
                      ((c >> 6) << 3 | (pal & 4)) << 10);
}

static void bg_line(snes_ppu_t *p, int bg, int line, const uint8_t ranks[2], layer_t *out) {
    int mode = p->bgmode & 7, bpp = depth[mode][bg];
    bool hires = mode == 5 || mode == 6, big = p->bgmode >> (4 + bg) & 1;
    bool opt = (mode == 2 || mode == 4 || mode == 6) && bg < 2;
    unsigned base = (unsigned)(p->bgnba[bg >> 1] >> (bg & 1) * 4 & 15) << 12;
    unsigned pal_base = mode == 0 ? (unsigned)bg * 32 : 0, pal_shift = (unsigned)bpp == 2 ? 2 : 4;
    uint8_t sc = p->bgsc[bg];
    unsigned msize = (p->mosaic & 1 << bg) ? (p->mosaic >> 4) + 1u : 1u;
    if (msize > 1) line -= (line - p->mos_start) % (int)msize;
    unsigned hofs0 = p->hofs[bg] & 0x3FF, vofs0 = p->vofs[bg] & 0x3FF, hofs = hofs0, vofs = vofs0;
    int col_now = -1;
    unsigned last_a = ~0u, last_key = ~0u; /* the map entry read last; the tile row decoded last */
    uint8_t row_px[8] = {0};
    uint16_t entry = 0;
    for (int x = 0; x < 256; x++) {
        int sx = x - x % (int)msize;
        if (opt) {
            /* Offset-per-tile: the column after the first takes BG3's map entries (row 0: H, row 1: V; mode 4: one
             * row, bit 15 = V) when bit 13 (BG1) or 14 (BG2) is set. */
            int col = (sx + (int)(hofs0 & 7)) >> 3;
            if (col != col_now) {
                col_now = col;
                hofs = hofs0, vofs = vofs0;
                if (col > 0) {
                    unsigned tx = (unsigned)(col - 1) + (p->hofs[2] >> 3 & 0x7F), ty = p->vofs[2] >> 3 & 0x7F;
                    uint16_t eh = vword(p, map_addr(p->bgsc[2], tx, ty));
                    if (mode == 4) {
                        if (eh & 0x2000 << bg) {
                            if (eh & 0x8000) vofs = eh & 0x3FF;
                            else hofs = (eh & 0x3F8) | (hofs0 & 7);
                        }
                    } else {
                        uint16_t ev = vword(p, map_addr(p->bgsc[2], tx, ty + 1));
                        if (eh & 0x2000 << bg) hofs = (eh & 0x3F8) | (hofs0 & 7);
                        if (ev & 0x2000 << bg) vofs = ev & 0x3FF;
                    }
                }
            }
        }
        unsigned X = hires ? (unsigned)sx * 2 + 1 + (hofs << 1) : (unsigned)sx + hofs;
        unsigned Y = (unsigned)line + vofs;
        unsigned tw = hires || big ? 4 : 3, th = big ? 4 : 3; /* log2 of a map entry's size in pixels */
        X &= (1u << (tw + 6)) - 1, Y &= (1u << (th + 6)) - 1; /* the 64-entry map's end */
        unsigned a = map_addr(sc, X >> tw, Y >> th);
        if (a != last_a) last_a = a, entry = vword(p, a);
        bool hflip = entry & 0x4000, vflip = entry & 0x8000;
        unsigned px_x = X & ((1u << tw) - 1), px_y = Y & ((1u << th) - 1);
        if (hflip) px_x = ((1u << tw) - 1) - px_x;
        if (vflip) px_y = ((1u << th) - 1) - px_y;
        unsigned tile = ((entry & 0x3FF) + (px_x >> 3) + (px_y >> 3) * 16) & 0x3FF;
        unsigned key = tile << 3 | (px_y & 7);
        if (key != last_key) last_key = key, tile_row(p, base, tile, px_y & 7, bpp, row_px);
        unsigned c = row_px[px_x & 7];
        if (!c) {
            out->rank[x] = 0;
            continue;
        }
        unsigned pal = entry >> 10 & 7;
        out->rank[x] = ranks[entry >> 13 & 1];
        out->col[x] = bpp == 8 ? ((p->cgwsel & 1) ? direct(c, pal) : cgram(p, c)) : cgram(p, pal_base + (pal << pal_shift) + c);
    }
}

void snes_ppu_draw_line(snes_t *s, int line) {
    snes_ppu_t *p = &s->ppu;
    if (line == 1) p->mos_start = 1;
    if (line < 1 || line > SNES_HEIGHT) return;
    int mode = p->bgmode & 7;
    const uint8_t(*ranks)[2] = mode == 0 ? rank_m0 : mode == 1 ? ((p->bgmode & 8) ? rank_m1_bg3 : rank_m1) : rank_m2;
    uint16_t *row = s->fb + (line - 1) * SNES_WIDTH;
    uint16_t back = cgram(p, 0);
    uint8_t best[256];
    for (int x = 0; x < 256; x++) row[x] = back, best[x] = 0;
    uint8_t used = (p->tm | p->ts) & 0x0F;
    for (int bg = 0; bg < 4; bg++) {
        if (!depth[mode][bg] || !(used & 1 << bg)) continue; /* hidden layers cost nothing */
        layer_t l;
        bg_line(p, bg, line, ranks[bg], &l);
        if (!(p->tm & 1 << bg)) continue; /* the sub screen is drawn in Task 11 */
        for (int x = 0; x < 256; x++)
            if (l.rank[x] > best[x]) best[x] = l.rank[x], row[x] = l.col[x];
    }
}
