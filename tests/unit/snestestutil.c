#include "snestestutil.h"

#include <stdlib.h>
#include <string.h>

uint8_t *snestu_rom(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte, size_t *size) {
    static const uint32_t places[] = {[SNES_MAP_LOROM] = 0x7FC0, [SNES_MAP_HIROM] = 0xFFC0,
                                      [SNES_MAP_EXLOROM] = 0x407FC0, [SNES_MAP_EXHIROM] = 0x40FFC0};
    static const uint8_t map_bytes[] = {[SNES_MAP_LOROM] = 0x20, [SNES_MAP_HIROM] = 0x21, [SNES_MAP_EXLOROM] = 0x22,
                                        [SNES_MAP_EXHIROM] = 0x25};
    *size = kib * 1024;
    uint8_t *rom = calloc(1, *size);
    size_t bank = map == SNES_MAP_LOROM || map == SNES_MAP_EXLOROM ? 0x8000 : 0x10000;
    for (size_t b = 0; b * bank < *size; b++) rom[b * bank] = (uint8_t)b;
    uint32_t at = places[map];
    uint8_t *h = rom + at;
    memcpy(h, "SNESTU TEST ROM      ", 21);
    h[0x15] = map_bytes[map];
    h[0x16] = chip;
    uint8_t n = 0;
    while ((size_t)0x400 << n < *size) n++;
    h[0x17] = n;
    h[0x18] = ram_byte;
    h[0x19] = 0x01;
    h[0x3C] = 0x10, h[0x3D] = 0x80;          /* reset vector $8010 */
    rom[(at & ~0x7FFFu) + 0x10] = 0xDB;      /* STP */
    h[0x1C] = h[0x1D] = 0xFF;                /* the pair's bytes add up to $1FE before and after */
    unsigned sum = 0;
    for (size_t i = 0; i < *size; i++) sum += rom[i];
    h[0x1E] = (uint8_t)sum, h[0x1F] = (uint8_t)(sum >> 8);
    h[0x1C] = (uint8_t)~sum, h[0x1D] = (uint8_t)(~sum >> 8);
    return rom;
}

uint32_t snestu_crc32(const uint8_t *p, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}
