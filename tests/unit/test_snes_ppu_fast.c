#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Milestone 21c: the fast line renderer (ppu_draw.c) against the one it replaced, which decided everything again for
 * each pixel. That one stands here as the reference, unchanged but for its names; ppu_draw.c explains what it does. */

static const uint8_t ref_depth[8][4] = {{2, 2, 2, 2}, {4, 4, 2, 0}, {4, 4, 0, 0}, {8, 4, 0, 0},
                                    {8, 2, 0, 0}, {4, 2, 0, 0}, {4, 0, 0, 0}, {0, 0, 0, 0}};

static const uint8_t ref_rank_m0[4][2] = {{8, 11}, {7, 10}, {2, 5}, {1, 4}};
static const uint8_t ref_rank_m1[4][2] = {{6, 9}, {5, 8}, {1, 3}, {0, 0}};
static const uint8_t ref_rank_m1_bg3[4][2] = {{5, 8}, {4, 7}, {1, 10}, {0, 0}};
static const uint8_t ref_rank_m2[4][2] = {{3, 7}, {1, 5}, {0, 0}, {0, 0}};

static const uint8_t ref_rank_m7[4][2] = {{2, 2}, {0, 0}, {0, 0}, {0, 0}}, ref_rank_m7x[4][2] = {{3, 3}, {1, 5}, {0, 0}, {0, 0}};

static const uint8_t ref_obj_m0[4] = {3, 6, 9, 12}, ref_obj_m1[4] = {2, 4, 7, 10}, ref_obj_m1_bg3[4] = {2, 3, 6, 9},
                     ref_obj_m2[4] = {2, 4, 6, 8}, ref_obj_m7[4] = {1, 3, 4, 5}, ref_obj_m7x[4] = {2, 4, 6, 7};

static inline uint16_t ref_vword(const snes_ppu_t *p, unsigned a) {
    a &= 0x7FFF;
    return (uint16_t)(p->vram[a * 2] | p->vram[a * 2 + 1] << 8);
}

static inline unsigned ref_map_addr(uint8_t sc, unsigned tx, unsigned ty) {
    unsigned a = (unsigned)(sc & 0xFC) << 8 | (ty & 31) << 5 | (tx & 31);
    if ((tx & 32) && (sc & 1)) a += 0x400;
    if ((ty & 32) && (sc & 2)) a += sc & 1 ? 0x800 : 0x400;
    return a;
}

static void ref_tile_row(snes_ppu_t *p, unsigned base, unsigned tile, unsigned row, int bpp, uint8_t out[8]) {
    unsigned a = base + tile * (unsigned)bpp * 4 + row;
    for (int i = 0; i < 8; i++) out[i] = 0;
    for (int k = 0; k < bpp; k += 2) {
        uint16_t wd = ref_vword(p, a + (unsigned)k * 4);
        for (int i = 0; i < 8; i++) out[i] |= (uint8_t)(((wd >> (7 - i)) & 1) << k | ((wd >> (15 - i)) & 1) << (k + 1));
    }
}

static void ref_bg_line(snes_ppu_t *p, int bg, int line, int half, int field, const uint8_t ranks[2], snes_layer_t *out) {
    int mode = p->bgmode & 7, bpp = ref_depth[mode][bg];
    bool hires = mode == 5 || mode == 6, big = p->bgmode >> (4 + bg) & 1;
    bool opt = (mode == 2 || mode == 4 || mode == 6) && bg < 2;
    unsigned base = (unsigned)(p->bgnba[bg >> 1] >> (bg & 1) * 4 & 15) << 12;
    unsigned pal_base = mode == 0 ? (unsigned)bg * 32 : 0, pal_shift = (unsigned)bpp == 2 ? 2 : 4;
    uint8_t sc = p->bgsc[bg];
    unsigned msize = (p->mosaic & 1 << bg) ? (p->mosaic >> 4) + 1u : 1u;
    if (msize > 1) line -= (line - p->mos_start) % (int)msize;
    unsigned hofs0 = p->hofs[bg] & 0x3FF, vofs0 = p->vofs[bg] & 0x3FF, hofs = hofs0, vofs = vofs0;
    int col_now = -1;
    unsigned last_a = ~0u, last_key = ~0u;
    uint8_t row_px[8] = {0};
    uint16_t entry = 0;
    for (int x = 0; x < 256; x++) {
        int sx = x - x % (int)msize;
        if (opt) {
            int col = (sx + (int)(hofs0 & 7)) >> 3;
            if (col != col_now) {
                col_now = col;
                hofs = hofs0, vofs = vofs0;
                if (col > 0) {
                    unsigned tx = (unsigned)(col - 1) + (p->hofs[2] >> 3 & 0x7F), ty = p->vofs[2] >> 3 & 0x7F;
                    uint16_t eh = ref_vword(p, ref_map_addr(p->bgsc[2], tx, ty));
                    if (mode == 4) {
                        if (eh & 0x2000 << bg) {
                            if (eh & 0x8000) vofs = eh & 0x3FF;
                            else hofs = (eh & 0x3F8) | (hofs0 & 7);
                        }
                    } else {
                        uint16_t ev = ref_vword(p, ref_map_addr(p->bgsc[2], tx, ty + 1));
                        if (eh & 0x2000 << bg) hofs = (eh & 0x3F8) | (hofs0 & 7);
                        if (ev & 0x2000 << bg) vofs = ev & 0x3FF;
                    }
                }
            }
        }
        unsigned X = hires ? (unsigned)sx * 2 + (unsigned)half + (hofs << 1) : (unsigned)sx + hofs;
        unsigned Y = (field < 0 ? (unsigned)line : (unsigned)line * 2 + (unsigned)field) + vofs;
        unsigned tw = hires || big ? 4 : 3, th = big ? 4 : 3;
        X &= (1u << (tw + 6)) - 1, Y &= (1u << (th + 6)) - 1;
        unsigned a = ref_map_addr(sc, X >> tw, Y >> th);
        if (a != last_a) last_a = a, entry = ref_vword(p, a);
        bool hflip = entry & 0x4000, vflip = entry & 0x8000;
        unsigned px_x = X & ((1u << tw) - 1), px_y = Y & ((1u << th) - 1);
        if (hflip) px_x = ((1u << tw) - 1) - px_x;
        if (vflip) px_y = ((1u << th) - 1) - px_y;
        unsigned tile = ((entry & 0x3FF) + (px_x >> 3) + (px_y >> 3) * 16) & 0x3FF;
        unsigned key = tile << 3 | (px_y & 7);
        if (key != last_key) last_key = key, ref_tile_row(p, base, tile, px_y & 7, bpp, row_px);
        unsigned c = row_px[px_x & 7];
        if (!c) {
            out->rank[x] = 0;
            continue;
        }
        unsigned pal = entry >> 10 & 7;
        out->rank[x] = ranks[entry >> 13 & 1];
        out->col[x] = bpp == 8 ? ((p->cgwsel & 1) ? snes_direct_colour(c, pal) : snes_cgram(p, c)) : snes_cgram(p, pal_base + (pal << pal_shift) + c);
    }
}

static const uint8_t ref_obj_size[8][2][2] = {{{8, 8}, {16, 16}},   {{8, 8}, {32, 32}},   {{8, 8}, {64, 64}},
                                          {{16, 16}, {32, 32}}, {{16, 16}, {64, 64}}, {{32, 32}, {64, 64}},
                                          {{16, 32}, {32, 64}}, {{16, 32}, {32, 32}}};

static void ref_obj_line(snes_t *s, int line, const uint8_t ranks[4], snes_layer_t *o, uint8_t pal4[256]) {
    snes_ppu_t *p = &s->ppu;
    memset(o->rank, 0, sizeof o->rank);
    int sz = p->obsel >> 5, field = (p->setini & 2) ? s->io.field : -1;
    unsigned base = (unsigned)(p->obsel & 7) << 13, gap = ((unsigned)(p->obsel >> 3 & 3) + 1) << 12;
    uint8_t list[32], rows[32];
    int n = 0, first = p->oam_prio ? p->oam_reload >> 2 & 0x7F : 0;
    for (int k = 0; k < 128; k++) {
        int i = (first + k) & 127;
        const uint8_t *e = p->oam + i * 4;
        int hb = p->oam[512 + i / 4] >> (i % 4) * 2, big = hb >> 1 & 1;
        int wd = ref_obj_size[sz][big][0], ht = ref_obj_size[sz][big][1], x = e[0] | (hb & 1) << 8;
        if (x >= 256) x -= 512;
        int dy = (line - 1 - e[1]) & 0xFF, r = field < 0 ? dy : dy * 2 + field;
        if (r >= ht || (x != -256 && (x <= -wd || x >= 256))) continue;
        if (n == 32) {
            p->range_over = true;
            break;
        }
        list[n] = (uint8_t)i, rows[n++] = (uint8_t)r;
    }

    uint8_t cols[32] = {0};
    int tiles = 0;
    for (int j = n - 1; j >= 0; j--) {
        int i = list[j], hb = p->oam[512 + i / 4] >> (i % 4) * 2, x = p->oam[i * 4] | (hb & 1) << 8;
        if (x >= 256) x -= 512;
        for (int c = 0; c < ref_obj_size[sz][hb >> 1 & 1][0] / 8; c++) {
            if (x + c * 8 <= -8 || x + c * 8 >= 256) continue;
            if (tiles == 34) {
                p->time_over = true;
                goto draw;
            }
            tiles++, cols[j] |= (uint8_t)(1 << c);
        }
    }
draw:

    for (int j = 0; j < n; j++) {
        int i = list[j];
        const uint8_t *e = p->oam + i * 4;
        int hb = p->oam[512 + i / 4] >> (i % 4) * 2, big = hb >> 1 & 1, x = e[0] | (hb & 1) << 8;
        if (x >= 256) x -= 512;
        int wd = ref_obj_size[sz][big][0], ht = ref_obj_size[sz][big][1], r = rows[j];
        bool hflip = e[3] & 0x40;
        if (e[3] & 0x80) r = ht - 1 - r;
        unsigned pal = e[3] >> 1 & 7, name = (unsigned)e[2] | (e[3] & 1u) << 8;
        uint8_t rank = ranks[e[3] >> 4 & 3];
        for (int c = 0; c < wd / 8; c++) {
            if (!(cols[j] & 1 << c)) continue;
            int tc = hflip ? wd / 8 - 1 - c : c;

            unsigned t = ((name + (unsigned)tc) & 0x0F) | ((name + ((unsigned)r >> 3 << 4)) & 0xF0);
            uint8_t px[8];
            ref_tile_row(p, base + (name & 0x100 ? gap : 0), t, (unsigned)r & 7, 4, px);
            for (int k = 0; k < 8; k++) {
                int X = x + c * 8 + k;
                unsigned v = px[hflip ? 7 - k : k];
                if (X < 0 || X > 255 || !v || o->rank[X]) continue;
                o->rank[X] = rank, o->col[X] = snes_cgram(p, 128 + pal * 16 + v), pal4[X] = pal >= 4;
            }
        }
    }
}

static bool ref_in_window(const snes_ppu_t *p, unsigned sel, unsigned logic, int x) {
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

static inline bool ref_region(unsigned v, bool in) {
    return v == 3 || (v == 1 && !in) || (v == 2 && in);
}

static uint16_t ref_colour_math(uint16_t a, uint16_t b, bool sub, bool half) {
    uint16_t out = 0;
    for (int sh = 0; sh < 15; sh += 5) {
        int x = a >> sh & 31, y = b >> sh & 31, v = sub ? x - y : x + y;
        if (v < 0) v = 0;
        if (half) v >>= 1;
        if (v > 31) v = 31;
        out |= (uint16_t)(v << sh);
    }
    return out;
}

static inline uint16_t ref_average(uint16_t a, uint16_t b) {
    return (uint16_t)((a & b) + (((a ^ b) & 0x7BDE) >> 1));
}

enum { REF_SRC_OBJ = 4, REF_SRC_BACK = 5 };

static void ref_screen(const snes_layer_t *const l[5], uint8_t on, uint8_t masked, const uint8_t win[256], uint8_t src[256]) {
    for (int x = 0; x < 256; x++) {
        int best = 0;
        src[x] = REF_SRC_BACK;
        for (int i = 0; i < 5; i++)
            if ((on & 1 << i) && l[i]->rank[x] > best && !(masked & win[x] & 1 << i)) best = l[i]->rank[x], src[x] = (uint8_t)i;
    }
}

static void ref_draw_line(snes_t *s, int line) {
    snes_ppu_t *p = &s->ppu;
    if (line == 1) {
        p->mos_start = 1;
        if (!(p->inidisp & 0x80)) p->range_over = p->time_over = false;
    }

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
    const uint8_t(*ranks)[2] = mode == 0   ? ref_rank_m0
                               : mode == 1 ? ((p->bgmode & 8) ? ref_rank_m1_bg3 : ref_rank_m1)
                               : mode == 7 ? (ext ? ref_rank_m7x : ref_rank_m7)
                                           : ref_rank_m2;
    const uint8_t *oranks = mode == 0   ? ref_obj_m0
                            : mode == 1 ? ((p->bgmode & 8) ? ref_obj_m1_bg3 : ref_obj_m1)
                            : mode == 7 ? (ext ? ref_obj_m7x : ref_obj_m7)
                                        : ref_obj_m2;
    int field = hires && (p->setini & 1) ? s->io.field : -1;
    uint8_t on = p->tm | p->ts;
    snes_layer_t lm[5], ls[4], none;
    const snes_layer_t *main_l[5], *sub_l[5];
    uint8_t pal4[256];
    memset(none.rank, 0, sizeof none.rank);
    for (int bg = 0; bg < 4; bg++) {
        main_l[bg] = sub_l[bg] = &none;
        if (!(on & 1 << bg)) continue;
        if (mode == 7) {
            if (bg == 0 || (bg == 1 && ext)) snes_mode7_line(p, bg, line, ranks[bg], &lm[bg]), main_l[bg] = sub_l[bg] = &lm[bg];
            continue;
        }
        if (!ref_depth[mode][bg]) continue;
        if (p->tm & 1 << bg) ref_bg_line(p, bg, line, 1, field, ranks[bg], &lm[bg]), main_l[bg] = &lm[bg];
        if (p->ts & 1 << bg) {
            if (hires || !(p->tm & 1 << bg)) ref_bg_line(p, bg, line, 0, field, ranks[bg], &ls[bg]), sub_l[bg] = &ls[bg];
            else sub_l[bg] = &lm[bg];
        }
    }
    main_l[REF_SRC_OBJ] = sub_l[REF_SRC_OBJ] = &none;
    if (on & 0x10) ref_obj_line(s, line, oranks, &lm[REF_SRC_OBJ], pal4), main_l[REF_SRC_OBJ] = sub_l[REF_SRC_OBJ] = &lm[REF_SRC_OBJ];

    uint8_t win[256] = {0};
    if (((p->tmw | p->tsw) & 0x1F) || (p->cgwsel & 0xF0)) {
        const unsigned sel[6] = {p->w12sel & 15u, p->w12sel >> 4, p->w34sel & 15u, p->w34sel >> 4, p->wobjsel & 15u,
                                 p->wobjsel >> 4};
        const unsigned logic[6] = {p->wbglog, p->wbglog >> 2, p->wbglog >> 4, p->wbglog >> 6, p->wobjlog,
                                   p->wobjlog >> 2};
        for (int x = 0; x < 256; x++)
            for (int i = 0; i < 6; i++) win[x] |= (uint8_t)(ref_in_window(p, sel[i], logic[i], x) << i);
    }
    uint8_t msrc[256], ssrc[256];
    ref_screen(main_l, p->tm, p->tmw, win, msrc);
    ref_screen(sub_l, p->ts, p->tsw, win, ssrc);
    uint16_t back = snes_cgram(p, 0), fixed = (uint16_t)(p->coldata[0] | p->coldata[1] << 5 | p->coldata[2] << 10);
    unsigned clip_v = p->cgwsel >> 6, stop_v = p->cgwsel >> 4 & 3;
    for (int x = 0; x < 256; x++) {
        unsigned m = msrc[x], sb = ssrc[x];
        uint16_t c = m == REF_SRC_BACK ? back : main_l[m]->col[x];
        uint16_t sc = sb == REF_SRC_BACK ? fixed : sub_l[sb]->col[x];
        bool cw = win[x] & 0x20, clip = ref_region(clip_v, cw);
        if (clip) c = 0;
        if (!ref_region(stop_v, cw) && (p->cgadsub >> m & 1) && (m != REF_SRC_OBJ || pal4[x])) {
            bool use_sub = p->cgwsel & 2;

            bool half = (p->cgadsub & 0x40) && !clip && !(use_sub && sb == REF_SRC_BACK);
            c = ref_colour_math(c, use_sub ? sc : fixed, p->cgadsub & 0x80, half);
        }

        if (pseudo) c = ref_average(sb == REF_SRC_BACK ? back : sub_l[sb]->col[x], c);
        row[x] = c;
    }

    if (bright < 15)
        for (int x = 0; x < 256; x++) {
            uint16_t c = row[x];
            row[x] = (uint16_t)(((c & 31) * (bright + 1u) >> 4) | ((c >> 5 & 31) * (bright + 1u) >> 4) << 5 |
                                ((c >> 10 & 31) * (bright + 1u) >> 4) << 10);
        }
}

static uint32_t seed;

static uint32_t rnd(void) {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return seed;
}

/* The picture registers a game can change between two lines. */
enum { REGS = 26 };
static uint8_t *reg(snes_ppu_t *p, unsigned i) {
    uint8_t *const regs[REGS] = {&p->obsel,  &p->bgmode, &p->bgsc[0], &p->bgsc[1],  &p->bgsc[2], &p->bgsc[3], &p->bgnba[0],
                                 &p->bgnba[1], &p->m7sel, &p->w12sel, &p->w34sel,   &p->wobjsel, &p->wh[0],   &p->wh[1],
                                 &p->wh[2],  &p->wh[3],  &p->wbglog,  &p->wobjlog,  &p->tm,      &p->ts,      &p->setini,
                                 &p->mosaic, &p->tmw,    &p->tsw,     &p->cgwsel,   &p->cgadsub};
    return regs[i];
}

/* Random memories and picture registers: transparent pixels common, the features that switch whole steps off (mosaic,
 * windows, colour math, clipping) off often enough, never forced blank. */
static void random_ppu(snes_t *s) {
    snes_ppu_t *p = &s->ppu;
    for (size_t i = 0; i < sizeof p->vram; i += 4) {
        uint32_t v = rnd() & rnd();
        memcpy(p->vram + i, &v, 4);
    }
    for (size_t i = 0; i < sizeof p->cgram; i++) p->cgram[i] = (uint8_t)(rnd() >> 8);
    for (size_t i = 0; i < sizeof p->oam; i++) p->oam[i] = (uint8_t)(rnd() >> 8);
    for (unsigned i = 0; i < REGS; i++) *reg(p, i) = (uint8_t)(rnd() >> 8);
    p->inidisp = rnd() & 256 ? 15 : rnd() >> 8 & 15;
    p->mosaic = rnd() >> 8 & 3 ? 0 : (uint8_t)(rnd() >> 8);
    p->tmw = rnd() & 256 ? 0 : (uint8_t)(rnd() >> 8);
    p->tsw = rnd() & 256 ? 0 : (uint8_t)(rnd() >> 8);
    p->cgwsel = (uint8_t)(rnd() >> 8) & (rnd() & 256 ? 0x33 : 0xF3);
    p->cgadsub = rnd() >> 8 & 3 ? (uint8_t)(rnd() >> 8) : 0;
    for (int i = 0; i < 3; i++) p->coldata[i] = rnd() >> 8 & 31;
    for (int i = 0; i < 4; i++) p->hofs[i] = (uint16_t)(rnd() >> 8), p->vofs[i] = (uint16_t)(rnd() >> 8);
    for (int i = 0; i < 6; i++) p->m7[i] = (uint16_t)(rnd() >> 8);
    p->m7hofs = (uint16_t)(rnd() >> 8), p->m7vofs = (uint16_t)(rnd() >> 8);
    p->oam_reload = rnd() >> 8 & 0x3FF, p->oam_prio = rnd() & 256;
    p->mos_start = 1;
    s->io.overscan = p->setini & 4, s->io.field = rnd() & 256;
}

static snes_t *machine(void) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    if (!s) abort();
    return s;
}

/* The same picture chip and memories in b, and the same picture so far. */
static void same(snes_t *b, const snes_t *a) {
    b->ppu = a->ppu, b->io = a->io;
    memcpy(b->fb, a->fb, sizeof a->fb);
}

TEST(snes_fast_matches_reference) {
    snes_t *a = machine(), *b = machine();
    seed = 0x21C;
    int bad = 0;
    for (int n = 0; n < 2000 && !bad; n++) {
        random_ppu(a), same(b, a);
        for (int k = 0; k < 4; k++) {
            int line = 1 + (int)(rnd() >> 8) % 239;
            snes_ppu_draw_line(a, line), ref_draw_line(b, line);
            bad += a->ppu.range_over != b->ppu.range_over || a->ppu.time_over != b->ppu.time_over;
        }
        bad += memcmp(a->fb, b->fb, sizeof a->fb) != 0;
        if (bad) fprintf(stderr, "  machine %d, mode %d\n", n, a->ppu.bgmode & 7);
    }
    CHECK_EQ(bad, 0);
    snes_destroy(a), snes_destroy(b);
}

/* Both windows with every pair of edges from the list, every selection and every logic; each of the six layers meets
 * every one of the 64 combinations. */
TEST(snes_fast_window_edges) {
    static const uint8_t e[5] = {0, 1, 127, 254, 255};
    static snes_ppu_t p;
    p.tmw = 0x1F;
    int bad = 0;
    for (int w = 0; w < 625; w++) {
        for (int i = 0, v = w; i < 4; i++, v /= 5) p.wh[i] = e[v % 5];
        for (unsigned c = 0; c < 64; c++) {
            unsigned sel[6], logic[6];
            for (unsigned i = 0; i < 6; i++) sel[i] = (c + i * 3) & 15, logic[i] = ((c >> 4) + i) & 3;
            p.w12sel = (uint8_t)(sel[0] | sel[1] << 4), p.w34sel = (uint8_t)(sel[2] | sel[3] << 4);
            p.wobjsel = (uint8_t)(sel[4] | sel[5] << 4);
            p.wbglog = (uint8_t)(logic[0] | logic[1] << 2 | logic[2] << 4 | logic[3] << 6);
            p.wobjlog = (uint8_t)(logic[4] | logic[5] << 2);
            uint8_t win[256], ref[256] = {0};
            snes_window_line(&p, win);
            for (int x = 0; x < 256; x++)
                for (int i = 0; i < 6; i++) ref[x] |= (uint8_t)(ref_in_window(&p, sel[i], logic[i], x) << i);
            bad += memcmp(win, ref, 256) != 0;
        }
    }
    CHECK_EQ(bad, 0);
    uint8_t win[256], none[256] = {0};
    p.tmw = p.tsw = 0xE0, p.cgwsel = 0x0F; /* no layer uses a window: nothing is covered */
    snes_window_line(&p, win);
    CHECK(!memcmp(win, none, 256));
}

/* Modes 0-4, both tile sizes, every map size and every horizontal scroll, the vertical one moving with it: random maps
 * hold every flip. One layer a line, each at every fine position. */
TEST(snes_fast_scroll_wrap) {
    snes_t *a = machine(), *b = machine();
    seed = 0x5C2011;
    int bad = 0;
    for (unsigned c = 0; c < 40; c++) {
        random_ppu(a);
        snes_ppu_t *p = &a->ppu;
        p->inidisp = 15, p->mosaic = p->tmw = p->cgwsel = p->cgadsub = p->ts = p->setini = 0, a->io.overscan = false;
        p->bgmode = (uint8_t)(c % 5 | (c / 5 & 1 ? 0xF0 : 0));
        for (int bg = 0; bg < 4; bg++) p->bgsc[bg] = (uint8_t)((p->bgsc[bg] & 0xFC) | (c / 10));
        same(b, a);
        for (unsigned h = 0; h < 1024; h++) {
            int line = 1 + (int)(h % 224);
            unsigned at = (unsigned)(line - 1) * SNES_WIDTH;
            for (int k = 0; k < 2; k++) {
                snes_ppu_t *q = k ? &b->ppu : &a->ppu;
                q->tm = (uint8_t)(1 << ((h ^ h >> 3 ^ h >> 6) & 3));
                for (int bg = 0; bg < 4; bg++) q->hofs[bg] = (uint16_t)h, q->vofs[bg] = h * 7 & 0x3FF;
            }
            snes_ppu_draw_line(a, line), ref_draw_line(b, line);
            bad += memcmp(a->fb + at, b->fb + at, SNES_WIDTH * 2) != 0;
        }
    }
    CHECK_EQ(bad, 0);
    snes_destroy(a), snes_destroy(b);
}

/* A game that changes one thing before every line (HDMA): nothing worked out for one line may live on into the next. */
TEST(snes_fast_line_by_line_changes) {
    snes_t *a = machine(), *b = machine();
    seed = 0x11E5;
    for (int n = 0; n < 20; n++) {
        random_ppu(a), same(b, a);
        for (int line = 1; line <= 224; line++) {
            snes_ppu_t *p = &a->ppu;
            unsigned what = rnd() >> 8 & 3, i = rnd() >> 8;
            uint8_t v = (uint8_t)(rnd() >> 8);
            if (what == 0) *reg(p, i % REGS) = v;
            else if (what == 1) p->cgram[i & 511] = v;
            else if (what == 2) p->vram[i & 0xFFFF] = v;
            else p->hofs[i & 3] = v, p->vofs[i >> 2 & 3] = v;
            b->ppu = a->ppu;
            snes_ppu_draw_line(a, line), ref_draw_line(b, line);
        }
        CHECK(!memcmp(a->fb, b->fb, sizeof a->fb));
    }
    snes_destroy(a), snes_destroy(b);
}

/* A line whose sub screen nothing shows still sets the sprites' flags; a line without colour math still needs its sub
 * screen where the picture blends both: modes 5 and 6, and SETINI bit 3 in any mode. */
TEST(snes_fast_sub_screen_skip) {
    snes_t *a = machine(), *b = machine();
    snes_ppu_t *p = &a->ppu;
    seed = 0x5B5C;
    random_ppu(a);
    p->inidisp = 15, p->mosaic = p->tmw = p->tsw = p->cgwsel = p->cgadsub = p->setini = 0, a->io.overscan = false;
    p->obsel = 0x60, p->bgmode = 1; /* 16 x 16 small sprites */
    memset(p->oam + 512, 0, 32);
    for (unsigned i = 0; i < 128; i++) p->oam[i * 4] = (uint8_t)(i * 6), p->oam[i * 4 + 1] = i < 40 ? 95 : 224;
    p->tm = 0, p->ts = 0x10;
    p->range_over = p->time_over = false;
    same(b, a);
    snes_ppu_draw_line(a, 100), ref_draw_line(b, 100);
    CHECK(a->ppu.range_over && a->ppu.time_over);
    CHECK(!memcmp(a->fb, b->fb, sizeof a->fb));
    static const uint8_t modes[4][2] = {{5, 0}, {6, 0}, {1, 8}, {7, 8}}; /* BGMODE, SETINI */
    p->tm = 0x01, p->ts = 0x12;
    for (int m = 0; m < 4; m++) {
        p->bgmode = modes[m][0], p->setini = modes[m][1];
        same(b, a);
        for (int line = 90; line < 120; line++) snes_ppu_draw_line(a, line), ref_draw_line(b, line);
        CHECK(!memcmp(a->fb, b->fb, sizeof a->fb));
    }
    snes_destroy(a), snes_destroy(b);
}
