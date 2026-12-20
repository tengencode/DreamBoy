/* The main CPU: the 65816 template's instance on the SNES bus (bus.c counts each access's master clocks). */
#include "snes_internal.h"

/* The 65816 samples its interrupt lines before an instruction's last cycle (Task 3's ruling 1): an NMI edge or IRQ
 * raised by the time the step's last cycle began is taken after this step, a later one after the next. One raised
 * while a DMA ran is seen only from the third CPU cycle counted from the $420B write (Sour's dma_irq_test: two
 * 2-cycle instructions run after the DMA, one 3-cycle one). */
static inline bool cpu_sees(const snes_t *s, uint64_t at) {
    const snes_io_t *io = &s->io;
    return at <= io->last_access && (at > io->dma_end || s->cyc - io->dma_cyc >= 3);
}

static inline void cpu_poll(snes_t *s) {
    snes_io_t *io = &s->io;
    if (s->clock >= io->next_event) snes_sync(s);
    if (io->nmi_pending && cpu_sees(s, io->nmi_at)) s->cpu.nmi_edge = true, io->nmi_pending = false;
    uint64_t chip_at;
    s->cpu.irq_line = (io->timeup && (io->nmitimen & 0x30) && cpu_sees(s, io->irq_at)) ||
                      (s->coproc && snes_coproc_irq(s, &chip_at) && cpu_sees(s, chip_at));
}

/* An SA-1 cartridge can replace the CPU's NMI and IRQ vectors (fullsnes, "SA-1 Interrupt/Control": SCNT bits 4 and 6
 * choose SNV / SIV over the ROM's $FFEA / $FFEE; decided in the 21b plan: the emulation-mode vectors $FFFA / $FFFE
 * of a hardware interrupt likewise). */
static inline uint16_t cpu_vec(const snes_t *s, uint16_t vector, uint16_t value) {
    if (s->coproc != SNES_COPROC_SA1) return value;
    if ((vector | 0x10) == 0xFFFA) return s->sa1.scnt & 0x10 ? s->sa1.snv : value;
    if ((vector | 0x10) == 0xFFFE) return s->sa1.scnt & 0x40 ? s->sa1.siv : value;
    return value;
}

#define W65_FN(name) cpu65_##name
#define W65_CTX snes_t
#define W65_REGS(c) ((c)->cpu)
#define W65_READ(c, addr) snes_bus_read((c), (addr))
#define W65_WRITE(c, addr, v) snes_bus_write((c), (addr), (v))
#define W65_IDLE(c) ((c)->io.last_access = (c)->clock, (c)->clock += 6, (c)->cyc++)
#define W65_POLL(c) cpu_poll(c)
#define W65_VEC(c, vector, value) cpu_vec((c), (vector), (value))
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
    if (s->dma.active) {
        snes_dma_run(s, s->io.next_event); /* the CPU waits while DMA runs; line events come in between */
    } else if (!snes_cpu_step(s) && (s->cpu.stp || !(s->cpu.nmi_edge || s->cpu.irq_line)) &&
               s->clock < s->io.next_event) {
        /* stopped, or waiting for a line: nothing changes before the next event, or the chip's IRQ */
        s->clock = s->coproc ? snes_coproc_wait(s, s->io.next_event) : s->io.next_event;
        s->io.last_access = s->clock;
    }
    if (s->coproc) snes_coproc_run(s, s->clock); /* the chip catches up after every step and DMA slice */
    if (s->clock >= s->io.next_event) snes_sync(s);
}
