#ifndef GBAEMU_TURBO_H
#define GBAEMU_TURBO_H

#include <stdint.h>

/* Turbo A / Turbo B (18): two app-only key bits from the UI thread (KeyMap.TURBO_A / TURBO_B) that the emulation
 * thread turns into A / B presses, counted in game frames so the repeat keeps pace with fast-forward. */
#define TURBO_A_BIT (1u << 12)
#define TURBO_B_BIT (1u << 13)

typedef struct {
    int frames;     /* frames on (= frames off): 1, 2 or 3 */
    unsigned count; /* game frames since a turbo bit went down; 0 while none is held */
} turbo_t;

/* frames 1–3, anything else is 2. */
void turbo_init(turbo_t *t, int frames);
/* Once per game frame: the console's buttons (bits 0–9) for this frame, with A / B pressed on the turbo's "on"
 * frames. Turbo A and Turbo B share one counter, which starts "on" each time a turbo bit goes down. */
uint16_t turbo_apply(turbo_t *t, unsigned keys);

#endif
