/* Mode 7: one 1,024 x 1,024 layer turned, scaled and sheared by a matrix, and its second layer EXTBG. Sources:
 * SNESdev wiki, "Mode 7" (the matrix, the 13-bit signed offsets and centre, M7SEL's flips and wrap modes, EXTBG);
 * fullsnes, "SNES PPU Rotation/Scaling"; anomie's register notes (the per-line start values: each product rounded
 * down to 64ths before the sum, the offsets' 10-bit clip). */
#include "snes_internal.h"

/* A 13-bit two's-complement register value as an int. */
static inline int s13(uint16_t v) {
    return (v & 0x1000) ? (int)(v & 0x1FFF) - 0x2000 : (int)(v & 0x1FFF);
}

/* An offset minus the centre, clipped to 10 bits with its sign (bit 13 of the 14-bit difference). */
static inline int clip(int d) {
    return (d & 0x2000) ? (d | ~0x3FF) : (d & 0x3FF);
}

/* Floor to 64ths: a multiple of 64 at or below v. */
static inline int f64(int v) {
    return v - (v & 63);
}

void snes_mode7_line(const snes_ppu_t *p, int bg, int line, const uint8_t ranks[2], snes_layer_t *out) {
    int a = (int16_t)p->m7[0], b = (int16_t)p->m7[1], c = (int16_t)p->m7[2], d = (int16_t)p->m7[3];
    int cx = s13(p->m7[4]), cy = s13(p->m7[5]);
    int h = clip(s13(p->m7hofs) - cx), v = clip(s13(p->m7vofs) - cy);
    unsigned msize = (p->mosaic & 1 << bg) ? (p->mosaic >> 4) + 1u : 1u;
    if (msize > 1) line -= (line - p->mos_start) % (int)msize;
    int y = (p->m7sel & 2) ? 255 - (line & 255) : line & 255;
    int ox = f64(a * h) + f64(b * y) + f64(b * v) + cx * 256, oy = f64(c * h) + f64(d * y) + f64(d * v) + cy * 256;
    int wrap = p->m7sel >> 6; /* 0 / 1 repeat, 2 transparent outside, 3 tile 0 outside */
    bool ext = bg == 1;
    for (int x = 0; x < 256; x++) {
        int sx = x - x % (int)msize;
        if (p->m7sel & 1) sx = 255 - sx;
        int X = (ox + a * sx) >> 8, Y = (oy + c * sx) >> 8; /* whole pixels of the 1,024-square map */
        unsigned tile;
        if ((X | Y) & ~1023) {
            if (wrap == 2) {
                out->rank[x] = 0;
                continue;
            }
            tile = wrap == 3 ? 0 : p->vram[((Y >> 3 & 127) * 128 + (X >> 3 & 127)) * 2];
        } else {
            tile = p->vram[((Y >> 3) * 128 + (X >> 3)) * 2];
        }
        /* The map is the low bytes of words 0-16,383; the 8 x 8 tiles are the high bytes, 64 a tile. */
        unsigned px = p->vram[(tile * 64 + (unsigned)(Y & 7) * 8 + (unsigned)(X & 7)) * 2 + 1];
        if (ext) {
            out->rank[x] = (px & 0x7F) ? ranks[px >> 7] : 0; /* EXTBG: bit 7 is the priority */
            px &= 0x7F;
        } else {
            out->rank[x] = px ? ranks[0] : 0;
        }
        if (px) out->col[x] = (p->cgwsel & 1) && !ext ? snes_direct_colour(px, 0) : snes_cgram(p, px);
    }
}
