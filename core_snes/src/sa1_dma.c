/* The SA-1's DMA and its two character conversions (fullsnes, "SNES Cart SA-1 DMA Transfers" and "... Character
 * Conversion"; the SNES's planar tiles: SNESdev wiki, "Tiles").
 *
 * Normal DMA (DCNT bit 7 set, bit 5 clear): DTC bytes from ROM (an address of the SA-1's map), BW-RAM or I-RAM to
 * I-RAM or BW-RAM, started by the write of DDA's second byte (to I-RAM) or third (to BW-RAM). ROM to I-RAM takes 2
 * master clocks a byte, the others 4 (fullsnes's 10.74 and 5.37 MHz); the SA-1's processor waits meanwhile (decided
 * in the plan): the transfer is done at once and the chip's clock moves to its end. The end sets CFR bit 5. Decided
 * here where fullsnes is silent: DTC = 0 moves nothing and still ends; the registers keep their values; the write
 * protection is the processors', not the DMA's; the same memory on both ends, or the reserved source, does nothing.
 *
 * Character conversion type 1 (DCNT bits 5 and 4): the CPU has set SDA to a bitmap in BW-RAM (CDMA: its depth and
 * its width in characters), and its write of DDA's second byte makes the SA-1 say "ready" (SFR bit 5). From then
 * until CDMA bit 7 the CPU reads BW-RAM as that bitmap's tiles: the bytes of the characters row by row, in place of
 * the bitmap's own bytes (both are the same size). Each byte also goes through the two-character buffer at DDA in
 * I-RAM, as on the chip.
 *
 * Type 2 (DCNT bit 5 without bit 4, enabled): the SA-1 writes 8 pixels into one half of BRF, and the write of the
 * eighth makes them one row of a character at DDA in I-RAM; 8 rows a character, two characters in the buffer, round
 * and round. A write of DCNT or of DDA starts at the buffer's first row again (decided here).
 *
 * A pixel's bits in a packed byte: the first pixel lowest, as in the bitmap view (fullsnes). */
#include "snes_internal.h"

/* Bits a pixel by CDMA bits 0-1 (3 is reserved: taken as 2 bits, decided here). */
static inline unsigned depth(const snes_sa1_t *c) {
    static const uint8_t bpp[4] = {8, 4, 2, 2};
    return bpp[c->cdma & 3];
}

/* Plane `plane` of 8 pixels as a tile's byte: the left pixel in bit 7. */
static inline uint8_t plane_byte(const uint8_t px[8], unsigned plane) {
    uint8_t v = 0;
    for (unsigned x = 0; x < 8; x++) v |= (uint8_t)((px[x] >> plane & 1) << (7 - x));
    return v;
}

static void normal(snes_t *s) {
    snes_sa1_t *c = &s->sa1;
    unsigned src = c->dcnt & 3;
    bool to_bw = c->dcnt & 4;
    uint32_t bw = 0x3FFFF & s->sram_mask;
    if (src == 3 || src == (to_bw ? 1u : 2u)) return;
    for (uint32_t i = 0; i < c->dtc; i++) {
        uint8_t v = src == 0 ? snes_sa1_peek(s, c->sda + i) : src == 2 ? c->iram[(c->sda + i) & 0x7FF]
                    : s->sram ? s->sram[(c->sda + i) & bw] : 0;
        if (!to_bw) c->iram[(c->dda + i) & 0x7FF] = v;
        else if (s->sram) s->sram[(c->dda + i) & bw] = v, s->save_dirty = true;
    }
    c->clock += (uint64_t)c->dtc * (src == 0 && !to_bw ? 2 : 4);
    c->cfr |= 0x20;
    snes_sa1_irq_update(s);
}

void snes_sa1_dda_written(snes_t *s, bool high, uint64_t now) {
    snes_sa1_t *c = &s->sa1;
    if (c->dcnt & 0x20) { /* character conversion: DDA is the I-RAM buffer */
        if (high) return;
        c->cc2_row = 0;
        if (c->dcnt & 0x10) { /* type 1: ready for the CPU's DMA */
            c->cc1 = 1;
            c->sfr |= 0x20;
            snes_sa1_cpu_line(s, now);
        }
    } else if ((c->dcnt & 0x80) && high == ((c->dcnt & 4) != 0)) {
        /* The CPU can write DDA too: a start while the last transfer's time still runs is ignored (decided here), or
         * a loop of them would copy megabytes a frame and run the chip's clock away. */
        if (c->clock <= now + 4096) normal(s);
    }
}

void snes_sa1_brf_write(snes_t *s, unsigned i, uint8_t v) {
    snes_sa1_t *c = &s->sa1;
    c->brf[i] = v;
    if ((i & 7) != 7 || (c->dcnt & 0xB0) != 0xA0) return;
    unsigned bpp = depth(c), row = c->cc2_row & 7;
    uint32_t at = c->dda + (c->cc2_row >> 3) * bpp * 8 + row * 2;
    for (unsigned plane = 0; plane < bpp; plane++)
        c->iram[(at + (plane >> 1) * 16 + (plane & 1)) & 0x7FF] = plane_byte(&c->brf[i & 8], plane);
    c->cc2_row = (c->cc2_row + 1) & 15;
}

uint8_t snes_sa1_conv1(snes_t *s, uint32_t lin) {
    snes_sa1_t *c = &s->sa1;
    unsigned bpp = depth(c), bpc = bpp * 8, code = c->cdma >> 2 & 7;
    uint32_t wide = 1u << (code < 5 ? code : 5); /* 1-32 characters a line (6 and 7 are reserved: 32, decided here) */
    uint32_t rel = (lin - c->sda) & 0x3FFFF, tile = rel / bpc, k = rel % bpc, mask = 0x3FFFF & s->sram_mask;
    uint32_t first = ((tile / wide) * 8 + (k & 15) / 2) * wide * 8 + tile % wide * 8; /* the row's first pixel */
    uint8_t px[8];
    for (uint32_t x = 0; x < 8; x++) {
        uint32_t n = first + x;
        px[x] = bpp == 8   ? s->sram[(c->sda + n) & mask]
                : bpp == 4 ? s->sram[(c->sda + (n >> 1)) & mask] >> (n & 1) * 4 & 15
                           : s->sram[(c->sda + (n >> 2)) & mask] >> (n & 3) * 2 & 3;
    }
    uint8_t v = plane_byte(px, (k >> 4) * 2 + (k & 1));
    c->iram[(c->dda + rel % (bpc * 2)) & 0x7FF] = v;
    return v;
}
