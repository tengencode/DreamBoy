#ifndef GBAEMU_FRAME_PACER_H
#define GBAEMU_FRAME_PACER_H

#include <stdbool.h>
#include <stdint.h>

#define PACER_FRAC_ONE (1u << 24)
#define PACER_MAX_LATE 3 /* frames behind before the pacer stops trying to catch up */

typedef struct {
    int64_t period_ns;  /* one frame: period_ns + frac_step / 2^24 ns (a GBA frame: 16,742,706 + 5,013,504 / 2^24) */
    uint32_t frac_step;
    int64_t next_ns; /* the deadline handed out last */
    uint32_t frac;   /* sub-nanosecond remainder, in 1/2^24 ns */
    bool started;
} frame_pacer_t;

/* A pacer for a game running at fps frames a second (machine_fps); the first pacer_next starts from its 'now'. */
void pacer_init(frame_pacer_t *p, double fps);
/* The next pacer_next call starts again from its 'now' (first frame, or after a pause). */
void pacer_reset(frame_pacer_t *p);
/* Called after each frame: the absolute time (ns) to sleep until before the next frame. */
int64_t pacer_next(frame_pacer_t *p, int64_t now_ns);

#endif
