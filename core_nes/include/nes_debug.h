#ifndef NES_DEBUG_H
#define NES_DEBUG_H

#include "nes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* For tests and tools. */

/* A byte of the CPU's address space without side effects ($2000-$401F, the chips' registers, read 0). */
uint8_t nes_debug_peek(const nes_t *n, uint16_t addr);

#ifdef __cplusplus
}
#endif

#endif
