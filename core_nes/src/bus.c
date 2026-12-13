/* The CPU's memory map: 2 KiB of RAM mirrored to $1FFF, the picture chip's 8 registers mirrored to $3FFF, the
 * sound chip's and the I/O registers at $4000-$401F, the cartridge from $4020.
 * Every access is one CPU cycle, and the machine ticks first. A read of nothing returns the last value on the data
 * bus (open bus). The picture and sound chips are lazy (nes.c): a register access catches its chip up to this cycle
 * first. An access that can move the next event (sync_at) has the next cycle look for it again: one that may clock or
 * set up the MMC3's line counter, and the sample channel's rate, start and stop and $4017. */
#include "nes_internal.h"

/* MMC3: $2006 / $2007 put v on the picture chip's bus (A12 may clock the line counter). */
static void counter_may_move(nes_t *n) {
    if (n->info.mapper == 4) n->sync_at = n->cycles + 1;
}

/* The standard controller: bit 0 the next button, bits 5-7 open bus, 1-4 zero. */
static uint8_t pad_read(nes_t *n) {
    uint8_t bit = n->pad_strobe ? n->keys & 1 : n->pad_shift & 1;
    if (!n->pad_strobe) n->pad_shift = (uint8_t)(n->pad_shift >> 1 | 0x80);
    return (uint8_t)((n->open_bus & 0xE0) | bit);
}

uint8_t nes_cpu_read(nes_t *n, uint16_t addr) {
    nes_tick_fast(n);
    uint8_t v;
    if (addr >= 0x8000 && n->info.prg) { /* (nes_cart_read's first case, the common one: code and data in ROM) */
        v = n->info.prg[n->prg_map[addr >> 13 & 3] + (addr & 0x1FFF)];
        if (n->ncheats) v = nes_cheat_read(n, addr, v); /* a Game Genie sits on the bus */
        n->open_bus = v;
        if (n->debug_hook) n->debug_hook(n, addr, v, false);
        return v;
    }
    if (addr == 0x4015) { /* inside the CPU chip: the data bus keeps its last value (bit 5 shows it) */
        nes_apu_run_to(n, n->cycles);
        v = nes_apu_read(n);
        if (n->debug_hook) n->debug_hook(n, addr, v, false);
        return v;
    }
    if (addr < 0x2000) v = n->ram[addr & 0x7FF];
    else if (addr < 0x4000) {
        nes_ppu_run_to(n, n->cycles);
        if ((addr & 7) == 7) counter_may_move(n);
        v = nes_ppu_read(n, addr);
    } else if (addr == 0x4016) v = pad_read(n);
    else if (addr == 0x4017) v = n->open_bus & 0xE0; /* port 2: nothing plugged in */
    else if (addr < 0x4020) v = n->open_bus;
    else {
        v = nes_cart_read(n, addr, n->open_bus);
        if (n->ncheats && addr >= 0x8000) v = nes_cheat_read(n, addr, v); /* a Game Genie sits on the bus */
    }
    n->open_bus = v;
    if (n->debug_hook) n->debug_hook(n, addr, v, false);
    return v;
}

void nes_cpu_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_tick_fast(n);
    n->open_bus = v;
    if (addr < 0x2000) {
        n->ram[addr & 0x7FF] = v;
    } else if (addr < 0x4000) {
        nes_ppu_run_to(n, n->cycles);
        if ((addr & 7) >= 6) counter_may_move(n);
        nes_ppu_write(n, addr, v);
    } else if (addr < 0x4014 || addr == 0x4015 || addr == 0x4017) {
        nes_apu_run_to(n, n->cycles);
        if (addr >= 0x4010 && addr != 0x4011) n->sync_at = n->cycles + 1;
        nes_apu_write(n, addr, v);
    } else if (addr == 0x4014) {
        n->dma_page = v; /* the sprite DMA: the CPU stops after this instruction (nes_cpu_step) */
        n->dma_pending = true;
    } else if (addr == 0x4016) {
        if (n->pad_strobe || (v & 1)) n->pad_shift = n->keys; /* latched while the strobe is on and as it ends */
        n->pad_strobe = v & 1;
    } else if (addr >= 0x4020) {
        if (addr >= 0x7FFD) { /* the cartridge chips' registers (NINA-001 from $7FFD): banks, mirroring, MMC3's IRQ */
            nes_ppu_run_to(n, n->cycles);
            counter_may_move(n);
        }
        nes_cart_write(n, addr, v);
    }
    if (n->debug_hook) n->debug_hook(n, addr, v, true);
}

uint8_t nes_bus_read(nes_t *n, uint16_t addr) {
    nes_sync_enter(n);
    return nes_cpu_read(n, addr);
}

void nes_bus_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_sync_enter(n);
    nes_cpu_write(n, addr, v);
}

uint8_t nes_bus_peek(const nes_t *n, uint16_t addr) {
    if (addr < 0x2000) return n->ram[addr & 0x7FF];
    if (addr < 0x4020) return 0;
    return nes_cart_read(n, addr, 0);
}
