/* The CPU's memory map: 2 KiB of RAM mirrored to $1FFF, the chips' registers at $2000-$401F (they come with the
 * picture and sound chips; open bus until then), the cartridge from $4020. Every access is one CPU cycle, and the
 * machine ticks first. A read of nothing returns the last value on the data bus (open bus). */
#include "nes_internal.h"

/* The standard controller: bit 0 the next button, bits 5-7 open bus, 1-4 zero. */
static uint8_t pad_read(nes_t *n) {
    uint8_t bit = n->pad_strobe ? n->keys & 1 : n->pad_shift & 1;
    if (!n->pad_strobe) n->pad_shift = (uint8_t)(n->pad_shift >> 1 | 0x80);
    return (uint8_t)((n->open_bus & 0xE0) | bit);
}

uint8_t nes_bus_read(nes_t *n, uint16_t addr) {
    nes_tick(n);
    uint8_t v;
    if (addr < 0x2000) v = n->ram[addr & 0x7FF];
    else if (addr == 0x4016) v = pad_read(n);
    else if (addr == 0x4017) v = n->open_bus & 0xE0; /* port 2: nothing plugged in */
    else if (addr < 0x4020) v = n->open_bus;
    else v = nes_cart_read(n, addr, n->open_bus);
    n->open_bus = v;
    if (n->debug_hook) n->debug_hook(n, addr, v, false);
    return v;
}

void nes_bus_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_tick(n);
    n->open_bus = v;
    if (addr < 0x2000) n->ram[addr & 0x7FF] = v;
    else if (addr == 0x4016) {
        if (n->pad_strobe || (v & 1)) n->pad_shift = n->keys; /* latched while the strobe is on and as it ends */
        n->pad_strobe = v & 1;
    } else if (addr >= 0x4020) nes_cart_write(n, addr, v);
    if (n->debug_hook) n->debug_hook(n, addr, v, true);
}

uint8_t nes_bus_peek(const nes_t *n, uint16_t addr) {
    if (addr < 0x2000) return n->ram[addr & 0x7FF];
    if (addr < 0x4020) return 0;
    return nes_cart_read(n, addr, 0);
}
