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

/* A machine with snestu_rom(map, kib, chip, ram_byte) loaded (the ROM freed); NULL on any error. */
snes_t *snestu_machine(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte);

/* Copies code into WRAM at addr24 (banks $7E-$7F) and points the CPU there (PBR and PC; the mode is left alone). */
void snestu_code(snes_t *s, uint32_t addr24, const uint8_t *code, size_t n);

/* Moves the clock forward to line v, offset off (the refresh pause of that line already taken when off > 538),
 * syncing on the way; the events at off itself are left for the next access. Offsets 539-577 cannot be reached. */
void snestu_go(snes_t *s, int v, uint32_t off);

/* The bitwise CRC-32 (the reference the core's CRC is checked against). */
uint32_t snestu_crc32(const uint8_t *p, size_t n);

#endif
