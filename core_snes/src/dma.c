/* DMA and HDMA. Sources: SNESdev wiki, "DMA registers" and "HDMA"; fullsnes, "SNES DMA and HDMA" and "SNES DMA
 * Timings"; anomie's register and timing notes (the 8-clock alignment, the per-line overhead, HDMA's set-up). */
#include "snes_internal.h"

/* The B-bus register each byte goes to, by transfer mode (DMAPx bits 0-2), and how many bytes an HDMA unit has. */
static const uint8_t pattern[8][4] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
                                      {0, 1, 2, 3}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1}};
static const uint8_t unit_len[8] = {1, 2, 2, 4, 4, 4, 2, 4};

/* An SA-1 cartridge's I-RAM at $3000-$37FF: memory for DMA, though it lies among the registers (the CPU's DMA takes
 * character conversion type 2's tiles from there: fullsnes, "SA-1 Character Conversion"). */
static inline bool sa1_iram(const snes_t *s, const snes_page_t *pg, uint32_t a) {
    return pg->kind == SNES_PG_IO && s->coproc == SNES_COPROC_SA1 && (a & 0xF800) == 0x3000;
}

/* The A bus as DMA sees it: memory only (with the cheats' read patches; an SA-1 cartridge's BW-RAM and I-RAM through
 * the chip); registers and nothing read the open bus. */
static uint8_t abus_mem(snes_t *s, const snes_page_t *pg, uint32_t a) {
    if (pg->kind == SNES_PG_SA1) return snes_sa1_cpu_read(s, a);
    if (sa1_iram(s, pg, a)) {
        snes_coproc_run(s, s->clock);
        return snes_sa1_reg_read(s, a & 0xFFFF);
    }
    return pg->p ? pg->p[a & pg->mask] : s->mdr;
}

static uint8_t abus_read(snes_t *s, uint32_t a) {
    const snes_page_t *pg = &s->page[a >> 13];
    if (pg->kind == SNES_PG_CHEAT) return s->mdr = snes_cheat_read(s, a, abus_mem(s, &s->cheat_page[a >> 13], a));
    return s->mdr = abus_mem(s, pg, a);
}

static void abus_write(snes_t *s, uint32_t a, uint8_t v) {
    const snes_page_t *pg = &s->cheat_page[a >> 13]; /* writes reach the memory under a cheat's mark */
    s->mdr = v;
    if (pg->kind >= SNES_PG_RAM) {
        pg->p[a & pg->mask] = v;
        if (pg->kind == SNES_PG_SRAM) s->save_dirty = true;
    } else if (pg->kind == SNES_PG_SA1) {
        snes_sa1_cpu_write(s, a, v);
    } else if (sa1_iram(s, pg, a)) {
        snes_coproc_run(s, s->clock);
        snes_sa1_reg_write(s, a & 0xFFFF, v);
    }
}

static void move(snes_t *s, const snes_dma_ch_t *c, uint32_t a, unsigned i) {
    uint32_t b = 0x2100 | (uint8_t)(c->bbad + pattern[c->dmap & 7][i & 3]);
    if (c->dmap & 0x80) abus_write(s, a, snes_reg_read(s, b));
    else snes_reg_write(s, b, abus_read(s, a));
}

void snes_dma_run(snes_t *s, uint64_t until) {
    snes_dma_t *d = &s->dma;
    if (!d->begun) { /* the start: aligned to 8 clocks, then 8 clocks of overhead */
        s->clock = ((s->clock + 7) & ~(uint64_t)7) + 8;
        d->begun = true;
    }
    while (d->active && s->clock < until) {
        int n = __builtin_ctz(d->active);
        snes_dma_ch_t *c = &d->ch[n];
        if (!d->ch_begun) {
            s->clock += 8;
            d->ch_begun = true;
            d->pos = 0;
            continue;
        }
        move(s, c, (uint32_t)c->a1b << 16 | c->a1t, d->pos++);
        if (!(c->dmap & 0x08)) c->a1t = (uint16_t)(c->a1t + ((c->dmap & 0x10) ? -1 : 1)); /* wraps in its bank */
        s->clock += 8;
        if (--c->das == 0) d->active &= (uint8_t)~(1u << n), d->ch_begun = false;
    }
    if (!d->active && d->begun) {
        d->begun = false;
        s->io.dma_end = s->clock;
        s->io.dma_cyc = d->start_cyc;
    }
}

/* A channel HDMA takes over stops its DMA. */
static void hdma_claims(snes_t *s, int n) {
    if (s->dma.active & 1u << n) {
        if (__builtin_ctz(s->dma.active) == n) s->dma.ch_begun = false;
        s->dma.active &= (uint8_t)~(1u << n);
    }
}

static uint8_t table_byte(snes_t *s, snes_dma_ch_t *c) {
    return abus_read(s, (uint32_t)c->a1b << 16 | c->a2a++);
}

/* The next entry: its line count, and for indirect tables the data's address. */
static void next_entry(snes_t *s, snes_dma_ch_t *c) {
    c->ntrl = table_byte(s, c);
    s->clock += 8;
    if (c->dmap & 0x40) {
        uint8_t lo = table_byte(s, c);
        c->das = (uint16_t)(lo | table_byte(s, c) << 8);
        s->clock += 16;
    }
    c->hdma_on = c->ntrl != 0;
    c->do_transfer = true;
}

void snes_hdma_init(snes_t *s) {
    snes_dma_t *d = &s->dma;
    if (d->hdmaen) s->clock += 18;
    for (int n = 0; n < 8; n++) {
        snes_dma_ch_t *c = &d->ch[n];
        c->hdma_on = false;
        if (!(d->hdmaen & 1u << n)) continue;
        hdma_claims(s, n);
        c->a2a = c->a1t;
        next_entry(s, c);
    }
}

void snes_hdma_line(snes_t *s) {
    snes_dma_t *d = &s->dma;
    uint8_t on = 0;
    for (int n = 0; n < 8; n++) on |= (uint8_t)(d->ch[n].hdma_on << n);
    if (!(on &= d->hdmaen)) return;
    s->clock += 18;
    for (int n = 0; n < 8; n++) {
        if (!(on & 1u << n)) continue;
        snes_dma_ch_t *c = &d->ch[n];
        hdma_claims(s, n);
        s->clock += 8;
        if (c->do_transfer) {
            for (unsigned i = 0; i < unit_len[c->dmap & 7]; i++) {
                uint32_t a = c->dmap & 0x40 ? (uint32_t)c->dasb << 16 | c->das++ : (uint32_t)c->a1b << 16 | c->a2a++;
                move(s, c, a, i);
                s->clock += 8;
            }
        }
        c->ntrl--;
        c->do_transfer = c->ntrl & 0x80; /* the repeat bit: every line of the entry transfers */
        if (!(c->ntrl & 0x7F)) next_entry(s, c);
    }
}

uint8_t snes_dma_reg_read(snes_t *s, uint8_t reg) {
    const snes_dma_ch_t *c = &s->dma.ch[reg >> 4 & 7];
    switch (reg & 0xF) {
    case 0x0: return c->dmap;
    case 0x1: return c->bbad;
    case 0x2: return (uint8_t)c->a1t;
    case 0x3: return c->a1t >> 8;
    case 0x4: return c->a1b;
    case 0x5: return (uint8_t)c->das;
    case 0x6: return c->das >> 8;
    case 0x7: return c->dasb;
    case 0x8: return (uint8_t)c->a2a;
    case 0x9: return c->a2a >> 8;
    case 0xA: return c->ntrl;
    case 0xB: case 0xF: return c->unused;
    default: return s->mdr;
    }
}

void snes_dma_reg_write(snes_t *s, uint8_t reg, uint8_t v) {
    snes_dma_ch_t *c = &s->dma.ch[reg >> 4 & 7];
    switch (reg & 0xF) {
    case 0x0: c->dmap = v; break;
    case 0x1: c->bbad = v; break;
    case 0x2: c->a1t = (uint16_t)((c->a1t & 0xFF00) | v); break;
    case 0x3: c->a1t = (uint16_t)((c->a1t & 0x00FF) | v << 8); break;
    case 0x4: c->a1b = v; break;
    case 0x5: c->das = (uint16_t)((c->das & 0xFF00) | v); break;
    case 0x6: c->das = (uint16_t)((c->das & 0x00FF) | v << 8); break;
    case 0x7: c->dasb = v; break;
    case 0x8: c->a2a = (uint16_t)((c->a2a & 0xFF00) | v); break;
    case 0x9: c->a2a = (uint16_t)((c->a2a & 0x00FF) | v << 8); break;
    case 0xA: c->ntrl = v; break;
    case 0xB: case 0xF: c->unused = v; break;
    default: break;
    }
}
