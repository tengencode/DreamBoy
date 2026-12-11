/* The CPU's memory map: 2 KiB of RAM mirrored to $1FFF, the chips' registers at $2000-$401F (they come with the
 * picture and sound chips; open bus until then), the cartridge from $4020. Every access is one CPU cycle, and the
 * machine ticks first. A read of nothing returns the last value on the data bus (open bus). */
#include "nes_internal.h"

uint8_t nes_bus_read(nes_t *n, uint16_t addr) {
    nes_tick(n);
    uint8_t v;
    if (addr < 0x2000) v = n->ram[addr & 0x7FF];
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
    else if (addr >= 0x4020) nes_cart_write(n, addr, v);
    if (n->debug_hook) n->debug_hook(n, addr, v, true);
}

uint8_t nes_bus_peek(const nes_t *n, uint16_t addr) {
    if (addr < 0x2000) return n->ram[addr & 0x7FF];
    if (addr < 0x4020) return 0;
    return nes_cart_read(n, addr, 0);
}
