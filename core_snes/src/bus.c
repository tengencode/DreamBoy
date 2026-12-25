/* The CPU's bus: the memory map of each cartridge layout, WRAM and its port, the access speeds, open bus.
 * Sources: SNESdev wiki, "Memory map" and "Timing"; fullsnes, "SNES Memory Map", "SNES Cart LoROM Mapping" and
 * "SNES Cart HiROM Mapping". */
#include "snes_internal.h"

static void set_mem(snes_t *s, unsigned page, uint8_t kind, uint8_t *base, uint32_t lin, uint32_t mask) {
    uint32_t m = mask < 0x1FFF ? mask : 0x1FFF; /* RAM smaller than a page repeats inside it */
    s->page[page] = (snes_page_t){base + (lin & mask & ~m), (uint16_t)m, kind};
}

/* A Super FX board's cartridge page (fullsnes, "SNES Cart GSU-n Memory Map", the GSU-2's map for both generations):
 * banks $00-$3F / $80-$BF hold the RAM's first 8 KiB at $6000 and the ROM as LoROM at $8000; $40-$5F / $C0-$DF the
 * same ROM in 64 KiB banks (2 MiB at most); $70-$71 / $F0-$F1 the RAM. What the GSU owns now the CPU does not see:
 * ROM reads give the fixed vector bytes, RAM is open bus. */
static void gsu_page(snes_t *s, unsigned page, unsigned lb, unsigned off) {
    uint8_t owns = snes_gsu_owns(s);
    if (lb < 0x40 ? off >= 0x8000 : lb < 0x60) {
        if (owns & 0x10) s->page[page].kind = SNES_PG_GSU;
        else set_mem(s, page, SNES_PG_ROM, s->rom, lb < 0x40 ? lb << 15 | (off & 0x7FFF) : (lb & 0x1F) << 16 | off,
                     snes_gsu_rom_mask(s));
    } else if ((lb < 0x40 || lb == 0x70 || lb == 0x71) && s->sram && !(owns & 0x08)) {
        set_mem(s, page, SNES_PG_SRAM, s->sram, lb < 0x40 ? off & 0x1FFF : (lb & 1) << 16 | off, s->sram_mask);
    }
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
    } else if (s->coproc == SNES_COPROC_GSU) {
        gsu_page(s, page, b & 0x7F, off);
    } else if (s->coproc == SNES_COPROC_SA1) {
        s->page[page] = snes_sa1_page(s, b, off, false);
    } else if (system && off < 0x8000) {
        /* HiROM's RAM at $20-$3F / $A0-$BF:$6000-$7FFF, ExHiROM's at $80-$BF; 8 KiB a bank. */
        bool here = map == SNES_MAP_HIROM ? (b & 0x7F) >= 0x20 : map == SNES_MAP_EXHIROM && b >= 0x80;
        if (ram && here) set_mem(s, page, SNES_PG_SRAM, s->sram, b << 13 | (off & 0x1FFF), s->sram_mask);
    } else if (lo && off < 0x8000 && ram && (b & 0x7F) >= 0x70) {
        /* LoROM and ExLoROM's RAM: $70-$7D / $F0-$FF:$0000-$7FFF, 32 KiB a bank. */
        set_mem(s, page, SNES_PG_SRAM, s->sram, (b & 0xF) << 15 | off, s->sram_mask);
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

/* The DSP-1's registers by board (fullsnes, "DSP Mapping"; the boards' banks chosen in the 21a plan): LoROM up to
 * 1 MiB at $30-$3F:$8000-$FFFF ($20-$3F with cartridge RAM), larger LoROM at $60-$6F:$0000-$7FFF, HiROM at
 * $00-$1F:$6000-$7FFF; each mirrored at $80-$FF. */
static bool dsp1_page(const snes_t *s, unsigned b, unsigned off) {
    unsigned lb = b & 0x7F;
    if (s->cart.chip != SNES_CHIP_DSP1) return false;
    if (s->cart.map == SNES_MAP_HIROM) return lb < 0x20 && off == 0x6000;
    if (s->cart.map != SNES_MAP_LOROM) return false;
    if (s->rom_size > 0x100000) return lb >= 0x60 && lb < 0x70 && off < 0x8000;
    return lb >= (s->sram ? 0x20u : 0x30u) && lb < 0x40 && off >= 0x8000;
}

void snes_bus_map(snes_t *s) {
    for (unsigned b = 0; b < 0x100; b++)
        for (unsigned off = 0; off < 0x10000; off += 0x2000) {
            map_page(s, b, off);
            if (dsp1_page(s, b, off)) s->page[b << 3 | off >> 13] = (snes_page_t){NULL, 0, SNES_PG_DSP1};
        }
    if (s->coproc == SNES_COPROC_SA1) snes_sa1_map(s);
    snes_cheats_map(s);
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

/* Multiply and divide (fullsnes, "SNES Maths Multiply/Divide"; Jonas Quinn's muldiv test ROMs): one step a CPU
 * cycle, the result whole after 8 or 16 cycles; a start while one runs only clears or reloads RDMPY. Multiply adds WRMPYB shifted for each bit of WRMPYA from the low one, so RDDIV ends as WRMPYB as fullsnes
 * says; divide takes one quotient bit from the high one, so dividing by 0 gives $FFFF and the dividend back. */
/* due: the steps that have had their cycle. */
static void math_run(snes_t *s, uint64_t due) {
    snes_io_t *io = &s->io;
    unsigned total = io->m_div ? 16 : 8;
    while (io->m_left && total - io->m_left < due) {
        if (io->m_div) {
            uint32_t d = (uint32_t)io->m_operand << (io->m_left - 1);
            io->rddiv = (uint16_t)(io->rddiv << 1);
            if (io->rdmpy >= d) io->rdmpy = (uint16_t)(io->rdmpy - d), io->rddiv |= 1;
        } else {
            if (io->rddiv & 1) io->rdmpy = (uint16_t)(io->rdmpy + io->m_operand);
            io->rddiv >>= 1;
            io->m_operand = (uint16_t)(io->m_operand << 1);
        }
        io->m_left--;
    }
}

static void math_start(snes_t *s, bool div, uint8_t v) {
    snes_io_t *io = &s->io;
    /* One is running (mul_behavior / div_behavior): it goes on and only the result so far changes; a division's step
     * in this very cycle comes before the reload. */
    math_run(s, s->cyc - io->m_cyc - !div);
    if (io->m_left) {
        io->rdmpy = div ? io->wrdiv : 0;
        return;
    }
    io->m_div = div;
    io->m_operand = v;
    io->m_left = div ? 16 : 8;
    io->m_cyc = s->cyc;
    io->rddiv = div ? 0 : (uint16_t)(v << 8 | io->wrmpya);
    io->rdmpy = div ? io->wrdiv : 0;
}

/* A shift register's next bit (fullsnes, "SNES Controllers I/O Ports - Manual Reading"): 1s after the 16th. */
static uint8_t serial(snes_t *s, int port, uint16_t reload) {
    uint16_t *sh = &s->io.shift[port];
    if (s->io.strobe) *sh = reload;
    uint8_t bit = *sh >> 15;
    if (!s->io.strobe) *sh = (uint16_t)(*sh << 1 | 1);
    return bit;
}

uint8_t snes_reg_read(snes_t *s, uint32_t off) {
    snes_io_t *io = &s->io;
    uint8_t v;
    if (off >= 0x2100 && off < 0x2140) return snes_ppu_read(s, (uint8_t)off);
    if (off >= 0x2140 && off < 0x2180) return snes_apu_port_read(s, off & 3); /* four ports, mirrored */
    switch (off) {
    case 0x2180:
        v = s->wram[s->wmadd];
        s->wmadd = (s->wmadd + 1) & 0x1FFFF;
        return v;
    case 0x4016: return (uint8_t)((s->mdr & 0xFC) | serial(s, 0, s->pad));
    case 0x4017: return (uint8_t)((s->mdr & 0xE0) | 0x1C | serial(s, 1, 0)); /* bits 2-4 are tied to ground: 1 */
    case 0x4210:
        v = (uint8_t)((s->mdr & 0x70) | io->rdnmi << 7 | 2); /* bits 0-3: the CPU's version, 2 */
        io->rdnmi = false;
        return v;
    case 0x4211:
        v = (uint8_t)((s->mdr & 0x7F) | io->timeup << 7);
        io->timeup = false;
        return v;
    case 0x4212: return (uint8_t)((s->mdr & 0x3E) | snes_hvbjoy(s));
    case 0x4213: return io->wrio;
    case 0x4214: math_run(s, s->cyc - 1 - io->m_cyc); return (uint8_t)io->rddiv;
    case 0x4215: math_run(s, s->cyc - 1 - io->m_cyc); return io->rddiv >> 8;
    case 0x4216: math_run(s, s->cyc - 1 - io->m_cyc); return (uint8_t)io->rdmpy;
    case 0x4217: math_run(s, s->cyc - 1 - io->m_cyc); return io->rdmpy >> 8;
    case 0x4218: case 0x4219: case 0x421A: case 0x421B: case 0x421C: case 0x421D: case 0x421E: case 0x421F:
        return (uint8_t)(io->joy[(off - 0x4218) >> 1] >> (off & 1) * 8);
    default:
        if (off >= 0x4300 && off < 0x4380) return snes_dma_reg_read(s, (uint8_t)off);
        if (s->coproc == SNES_COPROC_GSU && off >= 0x3000 && off < 0x3500) return snes_gsu_reg_read(s, (uint16_t)off);
        if (s->coproc == SNES_COPROC_SA1 && ((off >= 0x2200 && off < 0x2400) || (off >= 0x3000 && off < 0x3800)))
            return snes_sa1_reg_read(s, (uint16_t)off);
        return s->mdr;
    }
}

void snes_reg_write(snes_t *s, uint32_t off, uint8_t v) {
    snes_io_t *io = &s->io;
    if (off >= 0x2100 && off < 0x2140) {
        snes_ppu_write(s, (uint8_t)off, v);
        return;
    }
    if (off >= 0x2140 && off < 0x2180) {
        snes_apu_port_write(s, off & 3, v);
        return;
    }
    switch (off) {
    case 0x2180:
        s->wram[s->wmadd] = v;
        s->wmadd = (s->wmadd + 1) & 0x1FFFF;
        break;
    case 0x2181: s->wmadd = (s->wmadd & 0x1FF00) | v; break;
    case 0x2182: s->wmadd = (s->wmadd & 0x100FF) | v << 8; break;
    case 0x2183: s->wmadd = (s->wmadd & 0x0FFFF) | (v & 1u) << 16; break;
    case 0x4016:
        io->strobe = v & 1;
        if (io->strobe) io->shift[0] = s->pad, io->shift[1] = 0;
        break;
    case 0x4200:
        /* An NMI whenever enable AND the flag becomes 1; IRQs off also drop the IRQ flag. */
        if (!(io->nmitimen & 0x80) && (v & 0x80) && io->rdnmi) io->nmi_pending = true, io->nmi_at = s->clock;
        io->nmitimen = v;
        if (!(v & 0x30)) io->timeup = false;
        snes_timing_changed(s);
        break;
    case 0x4201:
        if ((io->wrio & 0x80) && !(v & 0x80)) snes_latch_counters(s);
        io->wrio = v;
        break;
    case 0x4202: io->wrmpya = v; break;
    case 0x4203: math_start(s, false, v); break;
    case 0x4204: io->wrdiv = (uint16_t)((io->wrdiv & 0xFF00) | v); break;
    case 0x4205: io->wrdiv = (uint16_t)((io->wrdiv & 0x00FF) | v << 8); break;
    case 0x4206: math_start(s, true, v); break;
    case 0x4207: io->htime = (uint16_t)((io->htime & 0x100) | v), snes_timing_changed(s); break;
    case 0x4208: io->htime = (uint16_t)((io->htime & 0xFF) | (v & 1) << 8), snes_timing_changed(s); break;
    case 0x4209: io->vtime = (uint16_t)((io->vtime & 0x100) | v), snes_timing_changed(s); break;
    case 0x420A: io->vtime = (uint16_t)((io->vtime & 0xFF) | (v & 1) << 8), snes_timing_changed(s); break;
    case 0x420B: /* MDMAEN: the DMA runs once the write cycle is over (snes_cpu_run) */
        s->dma.active = v;
        s->dma.start_cyc = s->cyc;
        break;
    case 0x420C:
        s->dma.hdmaen = v;
        snes_timing_changed(s); /* the HDMA points come and go */
        break;
    case 0x420D: s->memsel = v & 1; break;
    default:
        if (off >= 0x4300 && off < 0x4380) snes_dma_reg_write(s, (uint8_t)off, v);
        else if (s->coproc == SNES_COPROC_GSU && off >= 0x3000 && off < 0x3500) snes_gsu_reg_write(s, (uint16_t)off, v);
        else if (s->coproc == SNES_COPROC_SA1 && ((off >= 0x2200 && off < 0x2400) || (off >= 0x3000 && off < 0x3800)))
            snes_sa1_reg_write(s, (uint16_t)off, v);
        break;
    }
}

/* A register access from the CPU: the other units first catch up to its clock. */
static uint8_t io_read(snes_t *s, uint32_t off) {
    if (s->clock >= s->io.next_event) snes_sync(s);
    if (s->coproc) snes_coproc_run(s, s->clock);
    return snes_reg_read(s, off);
}

static void io_write(snes_t *s, uint32_t off, uint8_t v) {
    if (s->clock >= s->io.next_event) snes_sync(s);
    if (s->coproc) snes_coproc_run(s, s->clock);
    snes_reg_write(s, off, v);
}

static uint8_t page_read(snes_t *s, const snes_page_t *pg, uint32_t a) {
    if (pg->p) return pg->p[a & pg->mask];
    if (pg->kind == SNES_PG_IO) return io_read(s, a & 0xFFFF);
    if (pg->kind == SNES_PG_DSP1) return snes_dsp1_read(s, a);
    if (pg->kind == SNES_PG_GSU) return snes_gsu_vector_byte(a);
    if (pg->kind == SNES_PG_SA1) return snes_sa1_cpu_read(s, a);
    return s->mdr;
}

uint8_t snes_bus_read(snes_t *s, uint32_t a) {
    s->io.last_access = s->clock;
    s->clock += speed(s, a);
    s->cyc++;
    const snes_page_t *pg = &s->page[a >> 13];
    if (pg->p) return s->mdr = pg->p[a & pg->mask];
    if (pg->kind == SNES_PG_CHEAT) return s->mdr = snes_cheat_read(s, a, page_read(s, &s->cheat_page[a >> 13], a));
    return s->mdr = page_read(s, pg, a);
}

void snes_bus_write(snes_t *s, uint32_t a, uint8_t v) {
    s->io.last_access = s->clock;
    s->clock += speed(s, a);
    s->cyc++;
    s->mdr = v;
    const snes_page_t *pg = &s->page[a >> 13];
    if (pg->kind == SNES_PG_CHEAT) pg = &s->cheat_page[a >> 13]; /* writes reach the memory underneath */
    if (pg->kind >= SNES_PG_RAM) {
        pg->p[a & pg->mask] = v;
        if (pg->kind == SNES_PG_SRAM) s->save_dirty = true;
    } else if (pg->kind == SNES_PG_IO) {
        io_write(s, a & 0xFFFF, v);
    } else if (pg->kind == SNES_PG_DSP1) {
        snes_dsp1_write(s, a, v);
    } else if (pg->kind == SNES_PG_SA1) {
        snes_sa1_cpu_write(s, a, v);
    }
}

uint8_t snes_bus_peek(const snes_t *s, uint32_t a) {
    const snes_page_t *pg = &s->cheat_page[(a & 0xFFFFFF) >> 13]; /* the memory itself, without cheats */
    return pg->p ? pg->p[a & pg->mask] : s->mdr;
}
