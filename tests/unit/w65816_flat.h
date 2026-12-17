#ifndef W65816_FLAT_H
#define W65816_FLAT_H

#include <stdint.h>

#include "w65816_regs.h"

/* The 65816 template on 16 MiB of flat memory, for the unit tests: no access speeds, no interrupts. Each step logs
 * its bus cycles (address, value and kind: 'r' read, 'w' write, 'i' internal). */

#define W65FLAT_LOG 32

typedef struct {
    uint32_t addr;
    uint8_t val;
    char kind;
} w65flat_cycle_t;

typedef struct {
    w65816_regs_t r;
    uint8_t *mem; /* 16 MiB, zeroed at create */
    w65flat_cycle_t log[W65FLAT_LOG];
    int nlog;
} w65flat_t;

w65flat_t *w65flat_create(void); /* NULL: no memory */
void w65flat_destroy(w65flat_t *m);
int w65flat_step(w65flat_t *m); /* one instruction; returns its cycles; the log holds only this step's */
void w65flat_reset(w65flat_t *m);

#endif
