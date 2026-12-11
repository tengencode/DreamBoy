#ifndef NES_DEBUG_H
#define NES_DEBUG_H

#include "nes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* For tests and tools. */

enum { NES_REG_A, NES_REG_X, NES_REG_Y, NES_REG_P, NES_REG_S, NES_REG_PC };
uint16_t nes_debug_reg(const nes_t *n, int which); /* P reads with bit 5 set and B clear (B lives on the stack only) */
void nes_debug_set_reg(nes_t *n, int which, uint16_t v);
/* A byte of the CPU's address space without side effects ($2000-$401F, the chips' registers, read 0). */
uint8_t nes_debug_peek(const nes_t *n, uint16_t addr);
void nes_debug_step(nes_t *n);              /* one instruction, one interrupt entry, or one cycle of a jammed CPU */
uint64_t nes_debug_cycles(const nes_t *n);  /* CPU cycles since power-on: 7 once the reset sequence ran */
void nes_debug_press_reset(nes_t *n);       /* the console's reset button (CPU and picture chip) */
/* The picture chip's next dot: line 0-239 visible, 241 VBlank starts, 261 (PAL 311) the pre-render line. */
void nes_debug_ppu_pos(const nes_t *n, int *line, int *dot);
uint64_t nes_debug_frames(const nes_t *n);  /* pictures finished (line 240 reached) since power-on */
uint8_t nes_debug_ppu_peek(const nes_t *n, uint16_t addr); /* the picture chip's space $0000-$3FFF, no side effects */
const uint8_t *nes_debug_oam(const nes_t *n); /* the 256 bytes of sprite memory */

#ifdef __cplusplus
}
#endif

#endif
