/* The Super FX's PLOT and RPIX with the pixel cache, in every depth and height (the 21b plan's Task 5).
 * Source: fullsnes, "SNES Cart GSU-n Bitmap I/O" (SCBR, SCMR, POR, the tile-number and address formulas) and the
 * pixel cache part of "GSU-n Other Caches"; the SNES's planar tile format from the SNESdev wiki, "Tiles". Nothing
 * here comes from another emulator's code.
 * The cache is one row of 8 pixels with a flag for each one plotted. It goes to the RAM when a pixel for another row
 * comes, when all 8 are plotted, at RPIX and when the CPU changes the screen mode; fewer than 8 pixels are merged
 * with the bytes the RAM holds. The hardware's second cache (a copy on its way to the RAM) is only its time here:
 * each function returns the RAM bytes it moved, and gsu.c charges a RAM byte's time for each. */
#include <string.h>

#include "snes_internal.h"

/* SCMR bits 0-1: 4, 16, (reserved, taken as 16) and 256 colours. */
static const uint8_t depth[4] = {2, 4, 4, 8};

/* Where the row of 8 pixels holding (x, y) starts, before folding into the RAM: the tile's number by the screen's
 * height (SCMR bits 5 and 2; 3, or POR bit 4, is OBJ mode) x the tile's bytes + SCBR x 1 K + the row x 2. */
static uint32_t row_addr(const snes_t *s, unsigned x, unsigned y) {
    const snes_gsu_regs_t *r = &s->gsu.r;
    unsigned height = r->por & 0x10 ? 3 : (r->scmr >> 4 & 2) | (r->scmr >> 2 & 1), tile;
    switch (height) {
    case 0: tile = (x >> 3) * 16 + (y >> 3); break;
    case 1: tile = (x >> 3) * 20 + (y >> 3); break;
    case 2: tile = (x >> 3) * 24 + (y >> 3); break;
    default: tile = (y >> 7) * 512 + (x >> 7) * 256 + (y >> 3 & 15) * 16 + (x >> 3 & 15); break;
    }
    return tile * depth[r->scmr & 3] * 8u + r->scbr * 1024u + (y & 7) * 2;
}

/* Bit plane p of the row at a: the planes lie in pairs, 16 bytes apart; in bank $70, folded into the RAM's size. */
static inline uint32_t plane_at(const snes_t *s, uint32_t a, unsigned p) {
    return (a + (p >> 1) * 16 + (p & 1)) & s->sram_mask;
}

unsigned snes_gsu_pixel_flush(snes_t *s) {
    snes_gsu_t *g = &s->gsu;
    uint8_t flags = g->px_flags; /* bit 7 the left pixel, as in a plane's byte */
    unsigned bpp = depth[g->r.scmr & 3];
    if (!flags) return 0;
    g->px_flags = 0;
    if (s->sram) {
        uint32_t a = row_addr(s, g->px_x, g->px_y);
        uint64_t planes;
        memcpy(&planes, g->px, 8);
        planes = snes_turn_bits(__builtin_bswap64(planes)); /* byte p: plane p, bit 7 the left pixel */
        for (unsigned p = 0; p < bpp; p++, planes >>= 8) {
            uint8_t *m = &s->sram[plane_at(s, a, p)];
            *m = (uint8_t)((*m & ~flags) | (planes & flags));
        }
        s->save_dirty = true;
    }
    return flags == 0xFF ? bpp : bpp * 2; /* a whole row is written; a part of one is read first */
}

unsigned snes_gsu_plot(snes_t *s) {
    snes_gsu_t *g = &s->gsu;
    uint8_t x = (uint8_t)g->r.r[1], y = (uint8_t)g->r.r[2], c = g->r.colr, md = g->r.scmr & 3, por = g->r.por;
    unsigned bytes = 0;
    g->r.r[1]++;
    /* POR bit 0 clear: colour 0 is not drawn, by the depth's bits of the colour register (with freeze-high its low
     * nibble only). */
    if (!(por & 0x01) && !(md == 0 ? c & 0x03 : md != 3 || (por & 0x08) ? c & 0x0F : c)) return 0;
    /* POR bit 1 (not in 256 colours): where X + Y is odd the colour's high nibble is drawn. */
    if ((por & 0x02) && md != 3 && ((x ^ y) & 1)) c >>= 4;
    if (g->px_flags && ((x & 0xF8) != g->px_x || y != g->px_y)) bytes = snes_gsu_pixel_flush(s);
    g->px_x = x & 0xF8, g->px_y = y;
    g->px[x & 7] = c;
    g->px_flags |= (uint8_t)(0x80 >> (x & 7));
    if (g->px_flags == 0xFF) bytes += snes_gsu_pixel_flush(s);
    return bytes;
}

unsigned snes_gsu_rpix(snes_t *s, uint16_t *out) {
    const snes_gsu_t *g = &s->gsu;
    unsigned bytes = snes_gsu_pixel_flush(s), bpp = depth[g->r.scmr & 3];
    unsigned x = g->r.r[1] & 0xFF, y = g->r.r[2] & 0xFF, c = (1u << bpp) - 1; /* without RAM every plane reads 1 */
    if (s->sram) {
        uint32_t a = row_addr(s, x, y);
        c = 0;
        for (unsigned p = 0; p < bpp; p++) c |= (unsigned)(s->sram[plane_at(s, a, p)] >> (7 - (x & 7)) & 1) << p;
    }
    *out = (uint16_t)c;
    return bytes + bpp;
}
