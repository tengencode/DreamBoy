/* The CPU's memory and ports. For now a flat map: the cartridge below $C000 through the Sega mapper's power-on banks
 * 0 / 1 / 2, 8 KiB of RAM at $C000 mirrored to $FFFF; every port reads $FF and writes go nowhere. */
#include "sms_internal.h"

uint8_t sms_mem_peek(const sms_t *s, uint16_t addr) {
    if (addr >= 0xC000) return s->ram[addr & (SMS_RAM_SIZE - 1)];
    return s->rom[(addr >> 14) % s->rom_banks * 0x4000 + (addr & 0x3FFF)];
}

uint8_t sms_mem_read(sms_t *s, uint16_t addr) {
    return sms_mem_peek(s, addr);
}

void sms_mem_write(sms_t *s, uint16_t addr, uint8_t v) {
    if (addr >= 0xC000) s->ram[addr & (SMS_RAM_SIZE - 1)] = v;
}

uint8_t sms_port_in(sms_t *s, uint8_t port) {
    return 0xFF;
}

void sms_port_out(sms_t *s, uint8_t port, uint8_t v) {
}
