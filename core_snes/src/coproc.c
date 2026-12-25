/* The cartridge's processor beside the CPU: the dispatch the rest of the core calls when s->coproc is set. The Super
 * FX is gsu.c; the SA-1 is sa1.c. */
#include "snes_internal.h"

static inline void entered(snes_t *s) {
#ifndef NDEBUG
    s->chip_entries++;
#endif
}

void snes_coproc_reset(snes_t *s) {
    entered(s);
    if (s->coproc == SNES_COPROC_GSU) snes_gsu_reset(s);
    else snes_sa1_reset(s);
}

void snes_coproc_run(snes_t *s, uint64_t until) {
    entered(s);
    if (s->coproc == SNES_COPROC_GSU) snes_gsu_run(s, until);
    else snes_sa1_run(s, until);
}

/* The CPU is stopped or waiting at s->clock: only an IRQ the chip raises on the way, one the CPU has not been shown
 * yet, ends the skip before `until`. */
uint64_t snes_coproc_wait(snes_t *s, uint64_t until) {
    uint64_t at;
    snes_coproc_run(s, until);
    if (snes_coproc_irq(s, &at) && at > s->io.last_access && at < until) return at > s->clock ? at : s->clock;
    return until;
}

bool snes_coproc_irq(const snes_t *s, uint64_t *at) {
    return s->coproc == SNES_COPROC_GSU ? snes_gsu_irq(s, at) : snes_sa1_irq(s, at);
}
