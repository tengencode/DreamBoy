#ifndef SMSTESTUTIL_H
#define SMSTESTUTIL_H

#include <stddef.h>
#include <stdint.h>

#include "sms_internal.h"

/* A zeroed ROM of `kib` KiB: the byte at offset $2000 of every 16 KiB bank is its bank number. The file's length
 * goes to *size; the caller frees it. */
uint8_t *smstu_rom(size_t kib, size_t *size);
/* A powered-on machine with a 32 KiB ROM: JP $0100 at $0000, EI; RETI at $0038, RETN at $0066, `code` (n bytes) at
 * $0100. */
sms_t *smstu_boot(sms_console_t c, const uint8_t *code, size_t n);
uint64_t smstu_step(sms_t *s); /* one sms_debug_step; returns its T-states */
/* Copies `code` into RAM at $D000, sets PC there (and leaves HALT) and runs one step; returns its T-states. */
uint64_t smstu_exec(sms_t *s, const uint8_t *code, size_t len);

/* The shown picture's pixel (sms_width x sms_height), BGR555. */
uint16_t smstu_px(const sms_t *s, int x, int y);
/* Mode 4 tile `index` in VRAM: eight rows of eight hex digits '0'-'f' (the colour), left pixel first. */
void smstu_tile(sms_t *s, int index, const char *const rows[8]);
/* The name table entry of column `col`, row `row` (the 192-line mode's table at register 2's address). */
void smstu_name(sms_t *s, int col, int row, uint16_t entry);

#endif
