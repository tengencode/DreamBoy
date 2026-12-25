#ifndef SPC700_FLAT_H
#define SPC700_FLAT_H

#include <stdint.h>

#include "spc700_regs.h"

/* The SPC700 template on 64 KiB of flat memory, for the unit tests. Each step logs its cycles (address, value and
 * kind: 'r' read, 'w' write, 'i' internal). */

#define SPCFLAT_LOG 16

typedef struct {
    uint16_t addr;
    uint8_t val;
    char kind;
} spcflat_cycle_t;

typedef struct {
    spc700_regs_t r;
    uint8_t mem[0x10000]; /* zeroed at create */
    spcflat_cycle_t log[SPCFLAT_LOG];
    int nlog;
} spcflat_t;

spcflat_t *spcflat_create(void); /* NULL: no memory */
void spcflat_destroy(spcflat_t *m);
int spcflat_step(spcflat_t *m); /* one instruction; returns its cycles (0 after SLEEP / STOP); the log holds this step's */
void spcflat_reset(spcflat_t *m);

#endif
