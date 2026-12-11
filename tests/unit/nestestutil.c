#include "nestestutil.h"

#include <stdlib.h>
#include <string.h>

uint8_t *nestu_rom(size_t prg_kib, size_t chr_kib, int mapper, uint8_t flags6, size_t *size) {
    size_t trainer = (flags6 & 0x04) ? 512 : 0;
    size_t prg = prg_kib * 1024, chr = chr_kib * 1024;
    *size = 16 + trainer + prg + chr;
    uint8_t *rom = calloc(1, *size);
    memcpy(rom, "NES\x1A", 4);
    rom[4] = (uint8_t)(prg_kib / 16);
    rom[5] = (uint8_t)(chr_kib / 8);
    rom[6] = (uint8_t)(flags6 | (mapper & 0x0F) << 4);
    rom[7] = (uint8_t)(mapper & 0xF0);
    uint8_t *p = rom + 16 + trainer;
    for (size_t i = 0; i < prg / 0x2000; i++) p[i * 0x2000] = (uint8_t)i;
    p[prg - 4] = 0x00; /* reset vector ($FFFC / $FFFD) = $8000 */
    p[prg - 3] = 0x80;
    for (size_t i = 0; i < chr / 0x400; i++) p[prg + i * 0x400] = (uint8_t)i;
    return rom;
}
