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

#endif
