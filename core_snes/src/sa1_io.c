/* The SA-1's registers at $2200-$23FF, from the CPU's side and from the SA-1's (fullsnes, "SNES Cart SA-1 I/O Map"
 * and the chapters after it). Each write register belongs to one side; the other side's write does nothing. */
#include "snes_internal.h"

static inline void lo(uint16_t *r, uint8_t v) {
    *r = (uint16_t)((*r & 0xFF00) | v);
}

static inline void hi(uint16_t *r, uint8_t v) {
    *r = (uint16_t)((*r & 0x00FF) | v << 8);
}

uint8_t snes_sa1_reg_read(snes_t *s, uint16_t off) {
    if (off >= 0x3000) return s->sa1.iram[off & 0x7FF];
    return s->mdr;
}

void snes_sa1_reg_write(snes_t *s, uint16_t off, uint8_t v) {
    snes_sa1_t *c = &s->sa1;
    if (off >= 0x3000) {
        c->iram[off & 0x7FF] = v;
        return;
    }
    switch (off) {
    case 0x2200: { /* CCNT: the message, NMI, reset, wait, IRQ */
        uint8_t old = c->ccnt;
        c->ccnt = v;
        c->cfr |= v & 0x90; /* the NMI and IRQ flags stay until CIC clears them */
        if ((old & 0x20) && !(v & 0x20)) snes_sa1_start(s);
        snes_sa1_irq_update(s);
    } break;
    case 0x2203: lo(&c->crv, v); break;
    case 0x2204: hi(&c->crv, v); break;
    case 0x2205: lo(&c->cnv, v); break;
    case 0x2206: hi(&c->cnv, v); break;
    case 0x2207: lo(&c->civ, v); break;
    case 0x2208: hi(&c->civ, v); break;
    case 0x2220: case 0x2221: case 0x2222: case 0x2223: /* CXB-FXB: both processors' ROM changes at once */
        c->mmc[off & 3] = v;
        snes_bus_map(s);
        break;
    case 0x2224: c->bmaps = v; break;
    default: break;
    }
}

uint8_t snes_sa1_io_read(snes_t *s, uint16_t off) {
    return s->sa1.mdr;
}

void snes_sa1_io_write(snes_t *s, uint16_t off, uint8_t v) {
    snes_sa1_t *c = &s->sa1;
    switch (off) {
    case 0x2209: c->scnt = v; break; /* SCNT: bits 4 and 6 choose the CPU's vectors (cpu.c) */
    case 0x220A:
        c->cie = v;
        snes_sa1_irq_update(s);
        break;
    case 0x220C: lo(&c->snv, v); break;
    case 0x220D: hi(&c->snv, v); break;
    case 0x220E: lo(&c->siv, v); break;
    case 0x220F: hi(&c->siv, v); break;
    case 0x2225: /* BMAP: the SA-1's block at $6000 */
        c->bmap = v;
        for (unsigned b = 0; b < 0x100; b += b == 0x3F ? 0x41 : 1)
            s->sa1_page[b << 3 | 3] = snes_sa1_page(s, b, 0x6000, true);
        break;
    default: break;
    }
}
