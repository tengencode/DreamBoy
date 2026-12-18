/* The main CPU: the 65816 template's instance on the SNES bus (bus.c counts each access's master clocks). */
#include "snes_internal.h"

/* The 65816 samples its interrupt lines before an instruction's last cycle (Task 3's ruling 1): an NMI edge or IRQ
 * raised by the time the step's last cycle began is taken after this step, a later one after the next. */
static inline void cpu_poll(snes_t *s) {
    snes_io_t *io = &s->io;
    if (s->clock >= io->next_event) snes_sync(s);
    if (io->nmi_pending && io->nmi_at <= io->last_access) s->cpu.nmi_edge = true, io->nmi_pending = false;
    s->cpu.irq_line = io->timeup && (io->nmitimen & 0x30) && io->irq_at <= io->last_access;
}

#define W65_FN(name) cpu65_##name
#define W65_CTX snes_t
#define W65_REGS(c) ((c)->cpu)
#define W65_READ(c, addr) snes_bus_read((c), (addr))
#define W65_WRITE(c, addr, v) snes_bus_write((c), (addr), (v))
#define W65_IDLE(c) ((c)->io.last_access = (c)->clock, (c)->clock += 6, (c)->cyc++)
#define W65_POLL(c) cpu_poll(c)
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

void snes_cpu_run(snes_t *s) {
    if (!snes_cpu_step(s) && (s->cpu.stp || !(s->cpu.nmi_edge || s->cpu.irq_line)) && s->clock < s->io.next_event) {
        s->clock = s->io.next_event; /* stopped, or waiting for a line: nothing changes before the next event */
        s->io.last_access = s->clock;
    }
    if (s->clock >= s->io.next_event) snes_sync(s);
}
