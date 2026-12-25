#ifndef SPC700_REGS_H
#define SPC700_REGS_H

#include <stdbool.h>
#include <stdint.h>

/* The SPC700's registers: shared by every instance of the template src/spc700.h and by snes_debug.h. */

enum { /* the PSW register's bits */
    SPC_C = 0x01, SPC_Z = 0x02, SPC_I = 0x04, SPC_H = 0x08, SPC_B = 0x10, SPC_P = 0x20, SPC_V = 0x40, SPC_N = 0x80
};

typedef struct {
    uint16_t pc;
    uint8_t a, x, y, sp, psw; /* psw: N V P B H I Z C */
    bool sleep, stop;         /* SLEEP / STOP ran: the chip does nothing more until reset */
} spc700_regs_t;

#endif
