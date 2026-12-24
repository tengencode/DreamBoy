/* The line renderer: the backgrounds of modes 0-6, the sprites, windows and colour math into the 256-wide picture.
 * Sources: SNESdev wiki, "Backgrounds", "Tiles", "Tilemaps", "Offset-per-tile", "Mosaic", "Sprites", "Windows",
 * "Color math" and "PPU registers"; fullsnes, "SNES PPU BG Control", "SNES PPU Video Memory (VRAM)", "SNES PPU
 * Offset-Per-Tile Mode", "SNES PPU Color Palette Memory (CGRAM)" (direct colour), "SNES PPU Sprites (OBJs)" (sizes,
 * the 32-sprite and 34-tile limits, the first-sprite rotation), "SNES PPU Window", "SNES PPU Color-Math", "SNES PPU
 * Control" (INIDISP's brightness, SETINI). */
#include <string.h>

#include "snes_internal.h"

/* Each mode's layers and their depths (bits per pixel; 0: no layer). Mode 7 is ppu_mode7.c's. */
static const uint8_t depth[8][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
                                    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {0, 0, 0, 0}};

/* Each layer's place in the mode's order, by its tiles' priority bit (higher is in front). The sprites' places sit
 * between them: mode 0 S3 1H 2H S2 1L 2L S1 3H 4H S0 3L 4L; mode 1 S3 1H 2H S2 1L 2L S1 3H S0 3L, or with
 * BGMODE bit 3 3H S3 1H 2H S2 1L 2L S1 S0 3L; modes 2-6 S3 1H S2 2H S1 1L S0 2L. */
static const uint8_t rank_m0[4][2] = {{8, 11}, {7, 10}, {2, 5}, {1, 4}};
static const uint8_t rank_m1[4][2] = {{6, 9}, {5, 8}, {1, 3}, {0, 0}};
static const uint8_t rank_m1_bg3[4][2] = {{5, 8}, {4, 7}, {1, 10}, {0, 0}};
static const uint8_t rank_m2[4][2] = {{3, 7}, {1, 5}, {0, 0}, {0, 0}};
/* Mode 7: S3 S2 S1 1 S0; with EXTBG S3 S2 2H S1 1 S0 2L (SNESdev wiki, "Mode 7"). */
static const uint8_t rank_m7[4][2] = {{2, 2}, {0, 0}, {0, 0}, {0, 0}}, rank_m7x[4][2] = {{3, 3}, {1, 5}, {0, 0}, {0, 0}};
/* The sprites' places S0-S3 in the same orders. */
static const uint8_t obj_m0[4] = {3, 6, 9, 12}, obj_m1[4] = {2, 4, 7, 10}, obj_m1_bg3[4] = {2, 3, 6, 9},
                     obj_m2[4] = {2, 4, 6, 8}, obj_m7[4] = {1, 3, 4, 5}, obj_m7x[4] = {2, 4, 6, 7};

typedef snes_layer_t layer_t;

static inline uint16_t vword(const snes_ppu_t *p, unsigned a) {
    a &= 0x7FFF;
    return (uint16_t)(p->vram[a * 2] | p->vram[a * 2 + 1] << 8);
}

/* The map entry for tile column tx, row ty (in map entries) of a BGnSC map: 32 x 32 screens, side by side. */
static inline unsigned map_addr(uint8_t sc, unsigned tx, unsigned ty) {
    unsigned a = (unsigned)(sc & 0xFC) << 8 | (ty & 31) << 5 | (tx & 31);
    if ((tx & 32) && (sc & 1)) a += 0x400;
    if ((ty & 32) && (sc & 2)) a += sc & 1 ? 0x800 : 0x400;
    return a;
}

/* One row of a tile: a byte a pixel, its colour number (0 = transparent), the left pixel in the low byte. */
static uint64_t tile_row(snes_ppu_t *p, unsigned base, unsigned tile, unsigned row, int bpp) {
    unsigned a = base + tile * (unsigned)bpp * 4 + row; /* 8, 16 or 32 words a tile; planes in pairs, 8 words apart */
    uint64_t x = 0, t;
    for (int k = 0; k < bpp; k += 2) x |= (uint64_t)vword(p, a + (unsigned)k * 4) << k * 8;
    /* Byte k is plane k, a bit a pixel: the 8 x 8 bits turned over their diagonal make byte i pixel i, a bit a plane. */
    t = (x ^ x >> 7) & 0x00AA00AA00AA00AAu, x ^= t ^ t << 7;
    t = (x ^ x >> 14) & 0x0000CCCC0000CCCCu, x ^= t ^ t << 14;
    t = (x ^ x >> 28) & 0x00000000F0F0F0F0u, x ^= t ^ t << 28;
#ifndef NDEBUG
    p->tile_rows++;
#endif
    return __builtin_bswap64(x); /* bit 7 is the left pixel */
}

/* Offset-per-tile (modes 2, 4 and 6, BG1 and BG2): the scroll of screen column col. The columns after the first take
 * BG3's map entries (row 0: H, row 1: V; mode 4: one row, bit 15 = V) when bit 13 (BG1) or 14 (BG2) is set. */
static inline void tile_offset(const snes_ppu_t *p, int mode, int bg, int col, unsigned *hofs, unsigned *vofs) {
    *hofs = p->hofs[bg] & 0x3FF, *vofs = p->vofs[bg] & 0x3FF;
    if (col <= 0) return;
    unsigned tx = (unsigned)(col - 1) + (p->hofs[2] >> 3 & 0x7F), ty = p->vofs[2] >> 3 & 0x7F, fine = *hofs & 7;
    uint16_t eh = vword(p, map_addr(p->bgsc[2], tx, ty));
    if (mode == 4) {
        if (eh & 0x2000 << bg) {
            if (eh & 0x8000) *vofs = eh & 0x3FF;
            else *hofs = (eh & 0x3F8) | fine;
        }
    } else {
        uint16_t ev = vword(p, map_addr(p->bgsc[2], tx, ty + 1));
        if (eh & 0x2000 << bg) *hofs = (eh & 0x3F8) | fine;
        if (ev & 0x2000 << bg) *vofs = ev & 0x3FF;
    }
}

/* Layer bg's line, pal = the line's palette. half: in modes 5 / 6 the half-pixel taken (1 odd: the main screen, 0 even:
 * the sub screen). field: >= 0 for modes 5 / 6 with interlace (BG row 2 x line + field), else -1. */
static void bg_line(snes_ppu_t *p, const uint16_t pal[256], int bg, int line, int half, int field, const uint8_t ranks[2],
                    layer_t *out) {
    int mode = p->bgmode & 7, bpp = depth[mode][bg];
    bool hires = mode == 5 || mode == 6, big = p->bgmode >> (4 + bg) & 1;
    bool opt = (mode == 2 || mode == 4 || mode == 6) && bg < 2, direct = bpp == 8 && (p->cgwsel & 1);
    unsigned base = (unsigned)(p->bgnba[bg >> 1] >> (bg & 1) * 4 & 15) << 12;
    unsigned pal_base = mode == 0 ? (unsigned)bg * 32 : 0, pal_shift = bpp == 2 ? 2 : 4, pal_mask = bpp == 8 ? 0 : 7;
    uint8_t sc = p->bgsc[bg];
    unsigned msize = (p->mosaic & 1 << bg) ? (p->mosaic >> 4) + 1u : 1u;
    unsigned hofs = p->hofs[bg] & 0x3FF, vofs = p->vofs[bg] & 0x3FF, fine = hofs & 7;
    unsigned tw = hires || big ? 4 : 3, th = big ? 4 : 3; /* log2 of a map entry's size in pixels */
    if (msize == 1 && !hires) { /* whole tile rows; the first and the last may stand over the line's ends */
        uint16_t col[8 + 256 + 8];
        uint8_t rank[8 + 256 + 8];
        uint64_t row = 0;
        unsigned last = ~0u; /* the tile row decoded last */
        for (unsigned n = 0, at = 8 - fine; at < 8 + 256; n++, at += 8) {
            if (opt) tile_offset(p, mode, bg, (int)n, &hofs, &vofs);
            unsigned tx = n + (hofs >> 3), Y = (unsigned)line + vofs; /* tx: in 8-pixel columns */
            uint16_t entry = vword(p, map_addr(sc, tx >> (tw - 3), Y >> th));
            if (entry & 0x8000) Y = ~Y;
            if (entry & 0x4000) tx = ~tx;
            unsigned tile = (entry + (big ? (tx & 1) + (Y & 8) * 2 : 0)) & 0x3FF, key = tile << 3 | (Y & 7);
            if (key != last) last = key, row = tile_row(p, base, tile, Y & 7, bpp);
            uint64_t px = row;
            if (!px) {
                memset(rank + at, 0, 8);
                continue;
            }
            if (entry & 0x4000) px = __builtin_bswap64(px);
            const uint64_t low7 = 0x7F7F7F7F7F7F7F7Fu;
            uint64_t r = ((((px & low7) + low7) | px) >> 7 & 0x0101010101010101u) * ranks[entry >> 13 & 1];
            memcpy(rank + at, &r, 8);
            unsigned group = entry >> 10 & 7;
            const uint16_t *colours = pal + pal_base + ((group & pal_mask) << pal_shift);
            for (int i = 0; i < 8; i++, px >>= 8)
                col[at + (unsigned)i] = direct ? snes_direct_colour(px & 255, group) : colours[px & 255];
        }
        memcpy(out->rank, rank + 8, sizeof out->rank);
        memcpy(out->col, col + 8, sizeof out->col);
        return;
    }
    if (msize > 1) line -= (line - p->mos_start) % (int)msize;
    int col_now = -1;
    unsigned last_a = ~0u, last_key = ~0u; /* the map entry read last; the tile row decoded last */
    uint64_t row_px = 0;
    uint16_t entry = 0;
    for (int x = 0; x < 256; x++) {
        int sx = x - x % (int)msize, col = (sx + (int)fine) >> 3;
        if (opt && col != col_now) col_now = col, tile_offset(p, mode, bg, col, &hofs, &vofs);
        unsigned X = hires ? (unsigned)sx * 2 + (unsigned)half + (hofs << 1) : (unsigned)sx + hofs;
        unsigned Y = (field < 0 ? (unsigned)line : (unsigned)line * 2 + (unsigned)field) + vofs;
        unsigned a = map_addr(sc, X >> tw, Y >> th);
        if (a != last_a) last_a = a, entry = vword(p, a);
        if (entry & 0x4000) X = ~X;
        if (entry & 0x8000) Y = ~Y;
        unsigned tile = (entry + (tw == 4 ? X >> 3 & 1 : 0) + (big ? (Y & 8) * 2 : 0)) & 0x3FF;
        unsigned key = tile << 3 | (Y & 7);
        if (key != last_key) last_key = key, row_px = tile_row(p, base, tile, Y & 7, bpp);
        unsigned c = row_px >> (X & 7) * 8 & 255, group = entry >> 10 & 7;
        out->rank[x] = c ? ranks[entry >> 13 & 1] : 0;
        out->col[x] = direct ? snes_direct_colour(c, group) : pal[pal_base + ((group & pal_mask) << pal_shift) + c];
    }
}

/* The OBSEL size pairs: width and height of the small and the large sprite. */
static const uint8_t obj_size[8][2][2] = {{{8, 8}, {16, 16}},   {{8, 8}, {32, 32}},   {{8, 8}, {64, 64}},
                                          {{16, 16}, {32, 32}}, {{16, 16}, {64, 64}}, {{32, 32}, {64, 64}},
                                          {{16, 32}, {32, 64}}, {{16, 32}, {32, 32}}};

/* The sprites of one line into o; pal4[x] is 0xFF where the sprite pixel's palette is 4-7 (only those take colour
 * math). Sets STAT77's range-over and time-over flags. */
static void obj_line(snes_t *s, const uint16_t pal[256], int line, const uint8_t ranks[4], layer_t *o, uint8_t pal4[256]) {
    snes_ppu_t *p = &s->ppu;
    memset(o->rank, 0, sizeof o->rank);
    int sz = p->obsel >> 5, field = (p->setini & 2) ? s->io.field : -1;
    unsigned base = (unsigned)(p->obsel & 7) << 13, gap = ((unsigned)(p->obsel >> 3 & 3) + 1) << 12;
    /* Range: up to 32 sprites on the line, from the first one (OAMADD's sprite when its bit 15 is set). */
    uint8_t list[32], rows[32];
    int n = 0, first = p->oam_prio ? p->oam_reload >> 2 & 0x7F : 0;
    for (int k = 0; k < 128; k++) {
        int i = (first + k) & 127;
        const uint8_t *e = p->oam + i * 4;
        int hb = p->oam[512 + i / 4] >> (i % 4) * 2, big = hb >> 1 & 1;
        int wd = obj_size[sz][big][0], ht = obj_size[sz][big][1], x = e[0] | (hb & 1) << 8;
        if (x >= 256) x -= 512;
        int dy = (line - 1 - e[1]) & 0xFF, r = field < 0 ? dy : dy * 2 + field; /* OBJ interlace: every other row */
        if (r >= ht || (x != -256 && (x <= -wd || x >= 256))) continue; /* X = -256 still counts (fullsnes) */
        if (n == 32) {
            p->range_over = true;
            break;
        }
        list[n] = (uint8_t)i, rows[n++] = (uint8_t)r;
    }
    /* Time: 34 tiles (8-pixel slivers on screen), loaded from the last sprite in range back to the first, each
     * sprite's from the left; the tiles that do not fit are lost. */
    uint8_t cols[32] = {0}; /* the loaded slivers of each sprite in range, a bit each from the left */
    int tiles = 0;
    for (int j = n - 1; j >= 0; j--) {
        int i = list[j], hb = p->oam[512 + i / 4] >> (i % 4) * 2, x = p->oam[i * 4] | (hb & 1) << 8;
        if (x >= 256) x -= 512;
        for (int c = 0; c < obj_size[sz][hb >> 1 & 1][0] / 8; c++) {
            if (x + c * 8 <= -8 || x + c * 8 >= 256) continue;
            if (tiles == 34) {
                p->time_over = true;
                goto draw;
            }
            tiles++, cols[j] |= (uint8_t)(1 << c);
        }
    }
draw:
    /* The lower place in the list wins a pixel whatever the priorities; the winner's priority places it. */
    for (int j = 0; j < n; j++) {
        int i = list[j];
        const uint8_t *e = p->oam + i * 4;
        int hb = p->oam[512 + i / 4] >> (i % 4) * 2, big = hb >> 1 & 1, x = e[0] | (hb & 1) << 8;
        if (x >= 256) x -= 512;
        int wd = obj_size[sz][big][0], ht = obj_size[sz][big][1], r = rows[j];
        bool hflip = e[3] & 0x40;
        if (e[3] & 0x80) r = ht - 1 - r;
        unsigned group = e[3] >> 1 & 7, name = (unsigned)e[2] | (e[3] & 1u) << 8;
        uint8_t rank = ranks[e[3] >> 4 & 3];
        for (int c = 0; c < wd / 8; c++) {
            if (!(cols[j] & 1 << c)) continue;
            int tc = hflip ? wd / 8 - 1 - c : c;
            /* The tile grid is 16 wide: column and row add to the name's low and high nibbles separately. */
            unsigned t = ((name + (unsigned)tc) & 0x0F) | ((name + ((unsigned)r >> 3 << 4)) & 0xF0);
            uint64_t px = tile_row(p, base + (name & 0x100 ? gap : 0), t, (unsigned)r & 7, 4);
            for (int k = 0; k < 8; k++) {
                int X = x + c * 8 + k;
                unsigned v = px >> (hflip ? 7 - k : k) * 8 & 255;
                if (X < 0 || X > 255 || !v || o->rank[X]) continue;
                o->rank[X] = rank, o->col[X] = pal[128 + group * 16 + v], pal4[X] = group >= 4 ? 0xFF : 0;
            }
        }
    }
}

/* Whether x is inside a layer's window: sel = its 4 bits of W12SEL / W34SEL / WOBJSEL (bit 0 window 1 inverted,
 * 1 window 1 on, 2 window 2 inverted, 3 window 2 on), logic = its 2 bits of WBGLOG / WOBJLOG (OR, AND, XOR, XNOR). */
static bool in_window(const snes_ppu_t *p, unsigned sel, unsigned logic, int x) {
    bool on1 = sel & 2, on2 = sel & 8;
    bool w1 = (x >= p->wh[0] && x <= p->wh[1]) ^ (sel & 1), w2 = (x >= p->wh[2] && x <= p->wh[3]) ^ (sel >> 2 & 1);
    if (!on1 || !on2) return on1 ? w1 : on2 && w2;
    switch (logic & 3) {
    case 0: return w1 || w2;
    case 1: return w1 && w2;
    case 2: return w1 != w2;
    default: return w1 == w2;
    }
}

void snes_window_line(const snes_ppu_t *p, uint8_t win[256]) {
    memset(win, 0, 256);
    if (!((p->tmw | p->tsw) & 0x1F) && !(p->cgwsel & 0xF0)) return;
    const unsigned sel[6] = {p->w12sel & 15u, p->w12sel >> 4, p->w34sel & 15u, p->w34sel >> 4, p->wobjsel & 15u,
                             p->wobjsel >> 4};
    const unsigned logic[6] = {p->wbglog, p->wbglog >> 2, p->wbglog >> 4, p->wbglog >> 6, p->wobjlog, p->wobjlog >> 2};
    /* The answer changes only at the windows' edges: at most five runs. */
    const int edge[4] = {p->wh[0], p->wh[1] + 1, p->wh[2], p->wh[3] + 1};
    for (int x = 0, end; x < 256; x = end) {
        uint8_t in = 0;
        for (int i = 0; i < 6; i++) in |= (uint8_t)(in_window(p, sel[i], logic[i], x) << i);
        end = 256;
        for (int k = 0; k < 4; k++)
            if (edge[k] > x && edge[k] < end) end = edge[k];
        memset(win + x, in, (size_t)(end - x));
    }
}

/* CGWSEL's regions: 0 nowhere, 1 outside the colour window, 2 inside it, 3 everywhere. */
static inline bool region(unsigned v, bool in) {
    return v == 3 || (v == 1 && !in) || (v == 2 && in);
}

/* The floor average of two colours, a 5-bit channel at a time. */
static inline uint16_t average(uint16_t a, uint16_t b) {
    return (uint16_t)((a & b) + (((a ^ b) & 0x7BDE) >> 1));
}

/* a + b or a - b of the channels under `keep` (every other one: `over` is the free bit above each), halved or held at
 * 0 and 31. half = 0xFFFF or 0. */
static inline uint16_t add_sub(uint16_t a, uint16_t b, uint16_t keep, uint16_t over, bool sub, uint16_t half) {
    a &= keep, b &= keep;
    uint16_t v = sub ? (uint16_t)((a | over) - b) : (uint16_t)(a + b);
    uint16_t bits = v & over, full = (uint16_t)(bits - (bits >> 5)); /* all ones in a channel whose free bit is set */
    if (sub) v &= full; /* the free bit is gone: below 0 */
    uint16_t whole = sub ? v : v | full;
    return (uint16_t)(((v >> 1 & half) | (whole & ~half)) & keep);
}

/* Where a layer's front pixel came from: bit i for layer i as in CGADSUB, so the sprites and the backdrop too. */
enum { SRC_OBJ = 0x10, SRC_BACK = 0x20, OBJ = 4 };

/* One layer over the screen so far: a pixel goes in front when its place is higher and its window does not mask it.
 * (restrict: without it the compiler does not turn the loop into vector code.) */
static void layer_over(const layer_t *restrict l, uint8_t bit, uint8_t mask, const uint8_t *restrict win,
                       uint8_t *restrict best, uint8_t *restrict src, uint16_t *restrict col) {
    for (int x = 0; x < 256; x++) {
        uint8_t r = l->rank[x], b = best[x], s = src[x]; /* every load on its own line: none depends on a choice */
        uint16_t c = l->col[x], d = col[x];
        r = win[x] & mask ? 0 : r;
        bool front = r > b;
        best[x] = front ? r : b;
        src[x] = front ? bit : s;
        col[x] = front ? c : d;
    }
}

/* One screen: per pixel the colour and the source of the front layer among those in `on` that the window does not mask
 * (NULL: the mode has no such layer), else the backdrop's. */
static void screen(const layer_t *const l[5], uint8_t on, uint8_t masked, const uint8_t win[256], uint16_t backdrop,
                   uint8_t src[256], uint16_t col[256]) {
    uint8_t best[256] = {0};
    memset(src, SRC_BACK, 256);
    for (int x = 0; x < 256; x++) col[x] = backdrop;
    for (int i = 0; i < 5; i++)
        if ((on & 1 << i) && l[i]) layer_over(l[i], (uint8_t)(1 << i), masked & (uint8_t)(1 << i), win, best, src, col);
}

/* The two screens into the picture's row: clipping, colour math and the hi-res blend. scol / ssrc: the sub screen, with
 * CGRAM 0 where it is clear. sub (CGADSUB bit 7) is a constant in each copy of the loop. */
static inline void compose(const snes_ppu_t *p, const uint8_t *restrict win, const uint8_t *restrict pal4,
                           const uint8_t *restrict msrc, const uint16_t *restrict mcol, const uint8_t *restrict ssrc,
                           const uint16_t *restrict scol, bool blend, bool sub, uint16_t *restrict row) {
    uint16_t fixed = (uint16_t)(p->coldata[0] | p->coldata[1] << 5 | p->coldata[2] << 10);
    unsigned clip_v = p->cgwsel >> 6, stop_v = p->cgwsel >> 4 & 3;
    uint16_t clip_in = region(clip_v, true) ? 0xFFFF : 0, clip_out = region(clip_v, false) ? 0xFFFF : 0;
    uint16_t math_in = region(stop_v, true) ? 0 : 0xFFFF, math_out = region(stop_v, false) ? 0 : 0xFFFF;
    uint16_t use_sub = p->cgwsel & 2 ? 0xFFFF : 0, halve = p->cgadsub & 0x40 ? 0xFFFF : 0, blended = blend ? 0xFFFF : 0;
    uint8_t layers = p->cgadsub & 0x3F;
    for (int x = 0; x < 256; x++) {
        bool in = win[x] & 0x20;
        uint8_t high = pal4[x], from = msrc[x];
        uint16_t clip = in ? clip_in : clip_out, math = in ? math_in : math_out;
        uint16_t clear = ssrc[x] == SRC_BACK ? 0xFFFF : 0;
        /* The sprites of palettes 0-3 take no colour math. */
        math &= (from & layers & (from == SRC_OBJ ? high : 0xFF)) ? 0xFFFF : 0;
        /* Half is not applied to a pixel clipped to black, nor when the sub screen is clear (the fixed colour). */
        uint16_t half = halve & ~clip & ~(use_sub & clear);
        uint16_t c = mcol[x] & ~clip, other = use_sub & ~clear, b = (scol[x] & other) | (fixed & ~other);
        uint16_t v = add_sub(c, b, 0x7C1F, 0x8020, sub, half) | add_sub(c, b, 0x03E0, 0x0400, sub, half);
        c = (v & math) | (c & ~math);
        /* Hi-res: the sub screen's half-pixel (its backdrop CGRAM 0, no colour math) on the left of the main one's. */
        row[x] = (average(scol[x], c) & blended) | (c & ~blended);
    }
}

void snes_ppu_draw_line(snes_t *s, int line) {
    snes_ppu_t *p = &s->ppu;
    if (line == 1) {
        p->mos_start = 1;
        if (!(p->inidisp & 0x80)) p->range_over = p->time_over = false; /* the flags clear as the frame starts */
    }
    /* The picture is 224 lines: the 239-line mode shows lines 8-231 (7 dropped above, 8 below). */
    int y = line - (s->io.overscan ? 8 : 1);
    if (y < 0 || y >= SNES_HEIGHT) return;
    uint16_t *row = s->fb + y * SNES_WIDTH;
    int bright = p->inidisp & 15;
    if ((p->inidisp & 0x80) || !bright) {
        memset(row, 0, SNES_WIDTH * sizeof row[0]);
        return;
    }
    int mode = p->bgmode & 7;
    bool hires = mode == 5 || mode == 6, pseudo = hires || (p->setini & 8);
    bool ext = p->setini & 0x40;
    const uint8_t(*ranks)[2] = mode == 0   ? rank_m0
                               : mode == 1 ? ((p->bgmode & 8) ? rank_m1_bg3 : rank_m1)
                               : mode == 7 ? (ext ? rank_m7x : rank_m7)
                                           : rank_m2;
    const uint8_t *oranks = mode == 0   ? obj_m0
                            : mode == 1 ? ((p->bgmode & 8) ? obj_m1_bg3 : obj_m1)
                            : mode == 7 ? (ext ? obj_m7x : obj_m7)
                                        : obj_m2;
    int field = hires && (p->setini & 1) ? s->io.field : -1;
    uint8_t on = p->tm | p->ts;
    uint16_t pal[256]; /* the palette as it is on this line */
    for (unsigned i = 0; i < 256; i++) pal[i] = snes_cgram(p, i);
    /* The sub screen shows through colour math or the hi-res blend only: without them its layers cost nothing. */
    bool math = (p->cgadsub & 0x3F) && (p->cgwsel >> 4 & 3) != 3, need_sub = pseudo || (math && (p->cgwsel & 2));
    layer_t lm[5], ls[4];
    const layer_t *main_l[5] = {NULL}, *sub_l[5] = {NULL};
    uint8_t pal4[256] = {0}; /* 0xFF where a sprite's palette is 4-7 */
    for (int bg = 0; bg < 4; bg++) {
        if (!((need_sub ? on : p->tm) & 1 << bg)) continue; /* hidden layers cost nothing */
        if (mode == 7) { /* one plane for both screens: BG1, and BG2 with EXTBG */
            if (bg == 0 || (bg == 1 && ext)) snes_mode7_line(p, bg, line, ranks[bg], &lm[bg]), main_l[bg] = sub_l[bg] = &lm[bg];
            continue;
        }
        if (!depth[mode][bg]) continue;
        if (p->tm & 1 << bg) bg_line(p, pal, bg, line, 1, field, ranks[bg], &lm[bg]), main_l[bg] = &lm[bg];
        if (need_sub && (p->ts & 1 << bg)) {
            if (hires || !(p->tm & 1 << bg)) bg_line(p, pal, bg, line, 0, field, ranks[bg], &ls[bg]), sub_l[bg] = &ls[bg];
            else sub_l[bg] = &lm[bg];
        }
    }
    /* On either screen the sprites are always worked out: they set the range-over and time-over flags. */
    if (on & SRC_OBJ) obj_line(s, pal, line, oranks, &lm[OBJ], pal4), main_l[OBJ] = sub_l[OBJ] = &lm[OBJ];
    uint8_t win[256], msrc[256], ssrc[256] = {0};
    uint16_t mcol[256], scol[256] = {0};
    snes_window_line(p, win);
    screen(main_l, p->tm, p->tmw, win, pal[0], msrc, mcol);
    if (need_sub) screen(sub_l, p->ts, p->tsw, win, pal[0], ssrc, scol);
    if (!math && !pseudo && !(p->cgwsel >> 6)) memcpy(row, mcol, sizeof mcol);
    else if (p->cgadsub & 0x80) compose(p, win, pal4, msrc, mcol, ssrc, scol, pseudo, true, row);
    else compose(p, win, pal4, msrc, mcol, ssrc, scol, pseudo, false, row);
    /* Brightness: each channel x (N + 1) / 16 (fullsnes, INIDISP; 15 leaves it as it is). */
    if (bright < 15)
        for (int x = 0; x < 256; x++) {
            uint16_t c = row[x];
            row[x] = (uint16_t)(((c & 31) * (bright + 1u) >> 4) | ((c >> 5 & 31) * (bright + 1u) >> 4) << 5 |
                                ((c >> 10 & 31) * (bright + 1u) >> 4) << 10);
        }
}
