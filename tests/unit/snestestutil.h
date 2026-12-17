#ifndef SNESTESTUTIL_H
#define SNESTESTUTIL_H

#include <stddef.h>
#include <stdint.h>

#include "snes_internal.h"

/* A zeroed ROM of `kib` KiB with a valid internal header at the layout's place: map byte $20 / $21 / $22 / $25
 * (LoROM / HiROM / ExLoROM / ExHiROM), the chip and RAM-size bytes given, the smallest ROM-size byte that covers the
 * file, country $01, the title "SNESTU TEST ROM", the checksum pair, and the reset vector $8010 pointing at `STP`.
 * The byte at offset $0000 of every 32 KiB (LoROM / ExLoROM) or 64 KiB (HiROM / ExHiROM) bank is its bank number
 * (the reset code sits at $8010, so bank 0 keeps its 0). The file's length goes to *size; the caller frees it. */
uint8_t *snestu_rom(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte, size_t *size);

/* The bitwise CRC-32 (the reference the core's CRC is checked against). */
uint32_t snestu_crc32(const uint8_t *p, size_t n);

#endif
