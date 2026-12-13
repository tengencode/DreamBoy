#ifndef SMSTESTUTIL_H
#define SMSTESTUTIL_H

#include <stddef.h>
#include <stdint.h>

#include "sms_internal.h"

/* A zeroed ROM of `kib` KiB: the byte at offset $2000 of every 16 KiB bank is its bank number. The file's length
 * goes to *size; the caller frees it. */
uint8_t *smstu_rom(size_t kib, size_t *size);

#endif
