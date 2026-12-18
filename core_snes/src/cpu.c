/* The main CPU: the 65816 template's instance on the SNES bus (bus.c counts each access's master clocks). */
#include "snes_internal.h"

#define W65_FN(name) cpu65_##name
#define W65_CTX snes_t
#define W65_REGS(c) ((c)->cpu)
#define W65_READ(c, addr) snes_bus_read((c), (addr))
#define W65_WRITE(c, addr, v) snes_bus_write((c), (addr), (v))
#define W65_IDLE(c) ((c)->clock += 6)
#define W65_POLL(c) ((void)0) /* the interrupt lines come with Task 6 */
#include "w65816.h"
#undef W65_FN
#undef W65_CTX
#undef W65_REGS
#undef W65_READ
#undef W65_WRITE
#undef W65_IDLE
#undef W65_POLL

int snes_cpu_step(snes_t *s) {
    return cpu65_step(s);
}

void snes_cpu_reset(snes_t *s) {
    cpu65_reset(s);
}
