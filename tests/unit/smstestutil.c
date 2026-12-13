#include "smstestutil.h"

#include <stdlib.h>

uint8_t *smstu_rom(size_t kib, size_t *size) {
    *size = kib * 1024;
    uint8_t *rom = calloc(1, *size);
    for (size_t bank = 0; bank * 0x4000 + 0x2000 < *size; bank++) rom[bank * 0x4000 + 0x2000] = (uint8_t)bank;
    return rom;
}
