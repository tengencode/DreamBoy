#include "sms_internal.h"

uint8_t sms_debug_peek(const sms_t *s, uint16_t addr) {
    if (!s->rom) return 0xFF;
    if (addr >= 0xC000) return s->ram[addr & (SMS_RAM_SIZE - 1)];
    return s->rom[(addr >> 14) % s->rom_banks * 0x4000 + (addr & 0x3FFF)]; /* the power-on banks 0 / 1 / 2 */
}
