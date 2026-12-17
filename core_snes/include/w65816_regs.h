#ifndef W65816_REGS_H
#define W65816_REGS_H

#include <stdbool.h>
#include <stdint.h>

/* The 65816's registers: shared by every instance of the template src/w65816.h and by snes_debug.h. */

enum { /* the P register's bits */
    W65_C = 0x01, W65_Z = 0x02, W65_I = 0x04, W65_D = 0x08, W65_X = 0x10, W65_M = 0x20, W65_V = 0x40, W65_N = 0x80
};

typedef struct {
    uint16_t a, x, y, s, d, pc;
    uint8_t pbr, dbr, p;     /* p: N V M X D I Z C */
    bool e;                  /* emulation mode */
    bool wai, stp;           /* waiting for an interrupt; stopped until reset */
    bool nmi_edge, irq_line; /* set by the includer */
    bool irq_delayed;        /* the instruction just run was CLI / SEI / PLP / REP / SEP whose I change waits one instruction */
} w65816_regs_t;

#endif
