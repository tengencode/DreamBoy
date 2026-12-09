#include "turbo.h"

#define CONSOLE_BUTTONS 0x3FFu /* GBA_KEY_* bits 0–9; above them only app bits (fast, rewind, turbo) */

void turbo_init(turbo_t *t, int frames) {
    t->frames = frames >= 1 && frames <= 3 ? frames : 2;
    t->count = 0;
}

uint16_t turbo_apply(turbo_t *t, unsigned keys) {
    unsigned out = keys & CONSOLE_BUTTONS;
    if (!(keys & (TURBO_A_BIT | TURBO_B_BIT))) {
        t->count = 0;
        return (uint16_t)out;
    }
    if ((t->count++ / (unsigned)t->frames) % 2 == 0) {
        if (keys & TURBO_A_BIT) out |= 0x001u; /* GBA_KEY_A */
        if (keys & TURBO_B_BIT) out |= 0x002u; /* GBA_KEY_B */
    }
    return (uint16_t)out;
}
