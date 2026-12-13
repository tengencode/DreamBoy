#include "frame_pacer.h"

#include <math.h>

void pacer_init(frame_pacer_t *p, double fps) {
    double ns = 1e9 / fps;
    p->period_ns = (int64_t)floor(ns);
    p->frac_step = (uint32_t)llround((ns - floor(ns)) * PACER_FRAC_ONE);
    if (p->frac_step >= PACER_FRAC_ONE) { /* rounded up to a whole nanosecond */
        p->period_ns += 1;
        p->frac_step = 0;
    }
    p->started = false;
}

void pacer_reset(frame_pacer_t *p) {
    p->started = false;
}

int64_t pacer_next(frame_pacer_t *p, int64_t now_ns) {
    if (!p->started || now_ns - p->next_ns > (int64_t)PACER_MAX_LATE * p->period_ns) {
        p->next_ns = now_ns + p->period_ns; /* start over: no burst of catch-up frames */
        p->frac = p->frac_step; /* this first period's sub-nanosecond part */
        p->started = true;
        return p->next_ns;
    }
    p->next_ns += p->period_ns;
    p->frac += p->frac_step;
    if (p->frac >= PACER_FRAC_ONE) {
        p->frac -= PACER_FRAC_ONE;
        p->next_ns += 1;
    }
    return p->next_ns;
}
