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
/* A powered-on machine with a 32 KiB NROM game: `code` (n bytes) at $8000 (the reset vector), an RTI at $9000 (the
 * NMI vector) and at $9100 (the IRQ / BRK vector). */
nes_t *nestu_boot(const uint8_t *code, size_t n);
uint64_t nestu_step(nes_t *n); /* one nes_debug_step; returns its CPU cycles */
/* Copies `code` into RAM at $0700, sets PC there and runs one step; returns its cycles. */
uint64_t nestu_exec(nes_t *n, const uint8_t *code, size_t len);

/* Every bus access while the log is on (the first 32 kept). */
typedef struct {
    uint16_t addr;
    uint8_t v;
    bool write;
} nestu_access_t;
extern nestu_access_t nestu_log[32];
extern int nestu_logged;
void nestu_log_on(nes_t *n); /* empties the log and starts it; n->debug_hook = NULL stops it */

/* The shown picture's pixel (x 0-255, y 0-223: NES line y + 8), BGR555. */
uint16_t nestu_px(const nes_t *n, int x, int y);
/* Tile `index` of pattern table `table` (0 / 1) in CHR-RAM: eight rows of eight digits '0'-'3', left pixel first. */
void nestu_tile(nes_t *n, int table, int index, const char *rows[8]);

#endif
