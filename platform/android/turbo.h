#ifndef GBAEMU_TURBO_H
#define GBAEMU_TURBO_H

#include <stdint.h>

/* Turbo A / B (18) and Turbo X / Y (21d, for SNES games): app-only key bits from the UI thread (KeyMap.TURBO_*) that
 * the emulation thread turns into presses, counted in game frames so the repeat keeps pace with fast-forward. */
#define TURBO_A_BIT (1u << 12)
#define TURBO_B_BIT (1u << 13)
#define TURBO_X_BIT (1u << 16)
#define TURBO_Y_BIT (1u << 17)
#define TURBO_BITS (TURBO_A_BIT | TURBO_B_BIT | TURBO_X_BIT | TURBO_Y_BIT)
#define CONSOLE_BUTTONS 0xC3FFu /* what a game can get: GBA_KEY_* bits 0-9, the SNES's X and Y at bits 14 and 15 */

typedef struct {
    int frames;     /* frames on (= frames off): 1, 2 or 3 */
    unsigned count; /* game frames since a turbo bit went down; 0 while none is held */
} turbo_t;

/* frames 1–3, anything else is 2. */
void turbo_init(turbo_t *t, int frames);
/* Once per game frame: the CONSOLE_BUTTONS for this frame, with A, B, X and Y pressed on their turbo's "on" frames. The
 * four turbos share one counter, which starts "on" each time a turbo bit goes down. */
uint32_t turbo_apply(turbo_t *t, unsigned keys);

#endif
