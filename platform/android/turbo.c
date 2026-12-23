#include "turbo.h"

void turbo_init(turbo_t *t, int frames) {
    t->frames = frames >= 1 && frames <= 3 ? frames : 2;
    t->count = 0;
}

uint32_t turbo_apply(turbo_t *t, unsigned keys) {
    unsigned out = keys & CONSOLE_BUTTONS;
    if (!(keys & TURBO_BITS)) {
        t->count = 0;
        return out;
    }
    if ((t->count++ / (unsigned)t->frames) % 2 == 0) {
        if (keys & TURBO_A_BIT) out |= 0x001u; /* GBA_KEY_A */
        if (keys & TURBO_B_BIT) out |= 0x002u; /* GBA_KEY_B */
        if (keys & TURBO_X_BIT) out |= 1u << 14; /* SNES_KEY_X */
        if (keys & TURBO_Y_BIT) out |= 1u << 15; /* SNES_KEY_Y */
    }
    return out;
}
