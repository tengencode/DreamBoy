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

/* A Super FX cartridge (21b): a LoROM snestu_rom with map $20 and the chip byte given ($13 / $14 / $15 / $1A); with
 * exp_ram >= 0 the extended header's $FFDA = $33 and $FFBD = exp_ram, without it no extended header. */
uint8_t *snestu_fx_rom(size_t kib, uint8_t chip, int exp_ram, size_t *size);

/* An SA-1 cartridge (21b): a LoROM snestu_rom with map $23, the chip byte ($32 / $34 / $35) and RAM byte given. */
uint8_t *snestu_sa1_rom(size_t kib, uint8_t chip, uint8_t ram_byte, size_t *size);

/* A machine with snestu_fx_rom(kib, chip, exp_ram) loaded (the ROM freed) and the CPU stopped by the reset code's
 * STP; NULL on any error. */
snes_t *snestu_fx_machine(size_t kib, uint8_t chip, int exp_ram);

/* A machine with snestu_sa1_rom(kib, chip, ram_byte) loaded (the ROM freed) and the CPU stopped by the reset code's
 * STP; the SA-1 is held in reset, as at power-on. NULL on any error. */
snes_t *snestu_sa1_machine(size_t kib, uint8_t chip, uint8_t ram_byte);

/* Copies GSU (or CPU) code into the loaded ROM image at bank $00's address `at` ($8000 + x is the file's x). */
void snestu_gsu_code(snes_t *s, uint16_t at, const uint8_t *code, size_t n);

/* Runs a GSU program: the CPU side writes SCMR with RON | RAN, PBR, then R15 low and high, and frames run until GO
 * clears. Fails the test after max_frames. */
void snestu_gsu_exec(snes_t *s, uint8_t pbr, uint16_t pc, int max_frames);

/* A machine with snestu_rom(map, kib, chip, ram_byte) loaded (the ROM freed); NULL on any error. */
snes_t *snestu_machine(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte);

/* A machine with tests/own_roms/<name> loaded; NULL on any error. */
snes_t *snestu_own_rom(const char *name);

/* Copies code into WRAM at addr24 (banks $7E-$7F) and points the CPU there (PBR and PC; the mode is left alone). */
void snestu_code(snes_t *s, uint32_t addr24, const uint8_t *code, size_t n);

/* Moves the clock forward to line v, offset off (the refresh pause of that line already taken when off > 538),
 * syncing on the way; the events at off itself are left for the next access. Offsets 539-577 cannot be reached. */
void snestu_go(snes_t *s, int v, uint32_t off);

/* The picture's pixel at (x, y): BGR555. */
uint16_t snestu_px(const snes_t *s, unsigned x, unsigned y);

/* Tile `index` of a bpp-deep character set at VRAM word 0, from its 64 colour numbers (row by row, left first). */
void snestu_tile(snes_t *s, int bpp, unsigned index, const uint8_t px[64]);

/* The map entry of layer bg (0-3) at map column col, row row, at BGnSC's address and size. */
void snestu_map(snes_t *s, int bg, unsigned col, unsigned row, uint16_t entry);

/* The bitwise CRC-32 (the reference the core's CRC is checked against). */
uint32_t snestu_crc32(const uint8_t *p, size_t n);

#endif
