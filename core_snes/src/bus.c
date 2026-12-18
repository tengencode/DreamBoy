/* The CPU's bus: the memory map of each cartridge layout, WRAM and its port, the access speeds, open bus.
 * Sources: SNESdev wiki, "Memory map" and "Timing"; fullsnes, "SNES Memory Map", "SNES Cart LoROM Mapping" and
 * "SNES Cart HiROM Mapping". */
#include "snes_internal.h"

static void set_mem(snes_t *s, unsigned page, uint8_t kind, uint8_t *base, uint32_t lin, uint32_t mask) {
    uint32_t m = mask < 0x1FFF ? mask : 0x1FFF; /* RAM smaller than a page repeats inside it */
    s->page[page] = (snes_page_t){base + (lin & mask & ~m), (uint16_t)m, kind};
}

/* One page: bank b, offset off (a multiple of 8 KiB). */
static void map_page(snes_t *s, unsigned b, unsigned off) {
    unsigned page = b << 3 | off >> 13;
    bool system = !(b & 0x40), ram = s->sram != NULL;
    snes_map_t map = s->cart.map;
    bool lo = map == SNES_MAP_LOROM || map == SNES_MAP_EXLOROM;
    s->page[page] = (snes_page_t){NULL, 0, SNES_PG_OPEN};
    if (b == 0x7E || b == 0x7F) {
        set_mem(s, page, SNES_PG_RAM, s->wram, (b & 1) << 16 | off, 0x1FFFF);
    } else if (system && off < 0x2000) {
        set_mem(s, page, SNES_PG_RAM, s->wram, off, 0x1FFF);
    } else if (system && off < 0x6000) {
        s->page[page].kind = SNES_PG_IO;
    } else if (system && off < 0x8000) {
        /* HiROM's RAM at $20-$3F / $A0-$BF:$6000-$7FFF, ExHiROM's at $80-$BF; 8 KiB a bank. */
        bool here = map == SNES_MAP_HIROM ? (b & 0x7F) >= 0x20 : map == SNES_MAP_EXHIROM && b >= 0x80;
        if (ram && here) set_mem(s, page, SNES_PG_RAM, s->sram, b << 13 | (off & 0x1FFF), s->sram_mask);
    } else if (lo && off < 0x8000 && ram && (b & 0x7F) >= 0x70) {
        /* LoROM and ExLoROM's RAM: $70-$7D / $F0-$FF:$0000-$7FFF, 32 KiB a bank. */
        set_mem(s, page, SNES_PG_RAM, s->sram, (b & 0xF) << 15 | off, s->sram_mask);
    } else if (lo) {
        /* LoROM: 32 KiB banks at $8000; the lower halves of $40-$7D / $C0-$FF mirror them where no RAM sits.
         * ExLoROM: banks $80-$FF the first 4 MiB, $00-$7D the rest. */
        uint32_t lin = (b & 0x7F) << 15 | (off & 0x7FFF);
        if (map == SNES_MAP_EXLOROM && b < 0x80) lin += 0x400000;
        set_mem(s, page, SNES_PG_ROM, s->rom, lin, s->rom_mask);
    } else {
        /* HiROM: 64 KiB banks, whole at $40-$7D / $C0-$FF, upper halves at $00-$3F / $80-$BF. ExHiROM: banks
         * $80-$FF the first 4 MiB, $00-$7D the rest. */
        uint32_t lin = (b & 0x3F) << 16 | off;
        if (map == SNES_MAP_EXHIROM && b < 0x80) lin += 0x400000;
        set_mem(s, page, SNES_PG_ROM, s->rom, lin, s->rom_mask);
    }
}

void snes_bus_map(snes_t *s) {
    for (unsigned b = 0; b < 0x100; b++)
        for (unsigned off = 0; off < 0x10000; off += 0x2000) map_page(s, b, off);
}

/* Master clocks per access (SNESdev wiki, "Timing"): the system area by offset; ROM in banks $80-$FF at 6 with
 * MEMSEL, else 8. */
static inline int speed(const snes_t *s, uint32_t a) {
    unsigned b = a >> 16, off = a & 0xFFFF;
    if ((b & 0x40) || (off & 0x8000)) return (b & 0x80) && s->memsel ? 6 : 8;
    if (off < 0x2000) return 8;
    if (off < 0x4000) return 6;
    if (off < 0x4200) return 12;
    if (off < 0x6000) return 6;
    return 8;
}

static uint8_t io_read(snes_t *s, uint32_t off) {
    if (off == 0x2180) {
        uint8_t v = s->wram[s->wmadd];
        s->wmadd = (s->wmadd + 1) & 0x1FFFF;
        return v;
    }
    return s->mdr; /* shortcut: the $21xx, $40xx, $42xx and $43xx registers read open bus until Tasks 6, 7 and 9 */
}

static void io_write(snes_t *s, uint32_t off, uint8_t v) {
    switch (off) {
    case 0x2180:
        s->wram[s->wmadd] = v;
        s->wmadd = (s->wmadd + 1) & 0x1FFFF;
        break;
    case 0x2181: s->wmadd = (s->wmadd & 0x1FF00) | v; break;
    case 0x2182: s->wmadd = (s->wmadd & 0x100FF) | v << 8; break;
    case 0x2183: s->wmadd = (s->wmadd & 0x0FFFF) | (v & 1u) << 16; break;
    case 0x420D: s->memsel = v & 1; break;
    default: break;
    }
}

uint8_t snes_bus_read(snes_t *s, uint32_t a) {
    s->clock += speed(s, a);
    const snes_page_t *pg = &s->page[a >> 13];
    if (pg->p) return s->mdr = pg->p[a & pg->mask];
    if (pg->kind == SNES_PG_IO) return s->mdr = io_read(s, a & 0xFFFF);
    return s->mdr;
}

void snes_bus_write(snes_t *s, uint32_t a, uint8_t v) {
    s->clock += speed(s, a);
    s->mdr = v;
    const snes_page_t *pg = &s->page[a >> 13];
    if (pg->kind == SNES_PG_RAM) pg->p[a & pg->mask] = v;
    else if (pg->kind == SNES_PG_IO) io_write(s, a & 0xFFFF, v);
}

uint8_t snes_bus_peek(const snes_t *s, uint32_t a) {
    const snes_page_t *pg = &s->page[(a & 0xFFFFFF) >> 13];
    return pg->p ? pg->p[a & pg->mask] : s->mdr;
}
