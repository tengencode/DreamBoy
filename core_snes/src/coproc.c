/* The cartridge's processor beside the CPU: the dispatch the rest of the core calls when s->coproc is set. The Super
 * FX comes in the 21b plan's Task 2, the SA-1 in Task 7; until then nothing runs. */
#include "snes_internal.h"

static inline void entered(snes_t *s) {
#ifndef NDEBUG
    s->chip_entries++;
#endif
}

void snes_coproc_reset(snes_t *s) {
    entered(s);
}

void snes_coproc_run(snes_t *s, uint64_t until) {
    entered(s);
}

uint64_t snes_coproc_wait(snes_t *s, uint64_t until) {
    entered(s);
    return until;
}

bool snes_coproc_irq(const snes_t *s, uint64_t *at) {
    return false;
}
