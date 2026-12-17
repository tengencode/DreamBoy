#ifndef SNES_INTERNAL_H
#define SNES_INTERNAL_H

#include "snes.h"
#include "snes_debug.h"

/* Every name seen outside its file starts with snes_: all the cores are linked into one program. */

struct snes {
    uint8_t *rom;       /* the file without a copier header, mirrored up to a power of two (rom_mask + 1 bytes) */
    uint32_t rom_size;  /* the file's bytes without a copier header */
    uint32_t rom_mask;
    uint8_t *sram;      /* cartridge RAM, sram_mask + 1 bytes; NULL when the cartridge has none */
    uint32_t sram_mask;
    uint32_t crc32;
    snes_cart_info_t cart;
    snes_tv_t tv;
    uint8_t wram[0x20000];
};

/* cart.c */
snes_err_t snes_cart_load(snes_t *s, const uint8_t *rom, size_t size);
void snes_cart_free(snes_t *s);
/* What the internal header of a whole file (a copier header skipped) says; true when that header is valid. */
bool snes_cart_header(const uint8_t *rom, size_t size, snes_cart_info_t *out);

#endif
