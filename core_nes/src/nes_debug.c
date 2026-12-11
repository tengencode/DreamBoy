#include "nes_internal.h"

uint8_t nes_debug_peek(const nes_t *n, uint16_t addr) {
    if (addr < 0x2000) return n->ram[addr & 0x7FF];
    if (addr < 0x4020) return 0;
    return nes_cart_read(n, addr);
}
