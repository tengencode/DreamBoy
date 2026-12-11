#ifndef NESTESTUTIL_H
#define NESTESTUTIL_H

#include <stddef.h>
#include <stdint.h>

#include "nes_internal.h"

/* A zeroed iNES file: the header (prg_kib / 16 PRG banks, chr_kib / 8 CHR banks, the mapper's two nibbles, flags6
 * with the mapper's low nibble added), the 512-byte trainer when flags6 bit 2 asks for one, then PRG and CHR. The
 * first byte of each 8 KiB PRG bank and each 1 KiB CHR bank is its bank number; the reset vector is $8000. The
 * file's length goes to *size; the caller frees it. */
uint8_t *nestu_rom(size_t prg_kib, size_t chr_kib, int mapper, uint8_t flags6, size_t *size);

#endif
