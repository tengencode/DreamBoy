/* The sound processor's CPU side: the SPC700 template's instance with 64 KiB of sound RAM, the three timers, the
 * four ports and our start-up program (ipl.c). Sources: fullsnes, "SNES APU Memory and I/O Map", "SNES APU Timers",
 * "SNES APU Main CPU Communication Port"; the SNESdev wiki, "S-SMP". The SMP's clock (1,024,000 Hz) is kept against
 * the master clock in integers, so nothing drifts. */
#include <string.h>

#include "snes_internal.h"

enum { SMP_HZ = 1024000 };

/* One SMP cycle: the timers' dividers count it (timers 0 and 1 step every 128 cycles, 8 kHz; timer 2 every 16,
 * 64 kHz). A timer's stage counts to its target (0 = 256), then its 4-bit counter steps. */
static inline void smp_cycle(snes_apu_t *a) {
    a->cycles++;
    if (!(a->control & 7) || (a->cycles & 15)) return;
    for (int i = 0; i < 3; i++)
        if ((a->control & 1 << i) && (i == 2 || !(a->cycles & 127)) && ++a->stage[i] == a->target[i])
            a->stage[i] = 0, a->counter[i] = (a->counter[i] + 1) & 15;
}

uint8_t snes_smp_read(snes_t *s, uint16_t addr) {
    snes_apu_t *a = &s->apu;
    smp_cycle(a);
    if ((addr & 0xFFF0) == 0x00F0) {
        uint8_t v;
        switch (addr) {
        case 0xF2: return a->dsp_addr;
        case 0xF3: return snes_dsp_read(s, a->dsp_addr); /* $80-$FF read $00-$7F */
        case 0xF4: case 0xF5: case 0xF6: case 0xF7: return a->in[addr - 0xF4];
        case 0xF8: case 0xF9: return a->aram[addr];
        case 0xFD: case 0xFE: case 0xFF:
            v = a->counter[addr - 0xFD];
            a->counter[addr - 0xFD] = 0; /* cleared by reading */
            return v;
        default: return 0; /* TEST, CONTROL and the targets are write-only */
        }
    }
    if (addr >= 0xFFC0 && (a->control & 0x80)) return snes_ipl[addr - 0xFFC0];
    return a->aram[addr];
}

void snes_smp_write(snes_t *s, uint16_t addr, uint8_t v) {
    snes_apu_t *a = &s->apu;
    smp_cycle(a);
    switch (addr) {
    case 0xF0: a->test = v; break; /* shortcut: only the normal value ($0A) is modelled; others are kept, unused */
    case 0xF1:
        for (int i = 0; i < 3; i++)
            if ((v & 1 << i) && !(a->control & 1 << i)) a->stage[i] = 0, a->counter[i] = 0; /* 0 -> 1 restarts */
        if (v & 0x10) a->in[0] = a->in[1] = 0;
        if (v & 0x20) a->in[2] = a->in[3] = 0;
        a->control = v;
        break;
    case 0xF2: a->dsp_addr = v; break;
    case 0xF3: snes_dsp_write(s, a->dsp_addr, v); break;
    case 0xF4: case 0xF5: case 0xF6: case 0xF7: a->out[addr - 0xF4] = v; break;
    case 0xFA: case 0xFB: case 0xFC: a->target[addr - 0xFA] = v; break;
    default: break;
    }
    a->aram[addr] = v; /* every write reaches the RAM, the I/O area's and the start-up program's too */
}

#define SPC_FN(name) smp_##name
#define SPC_CTX snes_t
#define SPC_REGS(c) ((c)->apu.r)
#define SPC_READ(c, addr) snes_smp_read((c), (addr))
#define SPC_WRITE(c, addr, v) snes_smp_write((c), (addr), (v))
#define SPC_IDLE(c) smp_cycle(&(c)->apu)
#include "spc700.h"
#undef SPC_FN
#undef SPC_CTX
#undef SPC_REGS
#undef SPC_READ
#undef SPC_WRITE
#undef SPC_IDLE

void snes_apu_reset(snes_t *s) {
    snes_apu_t *a = &s->apu;
    memset(a, 0, sizeof *a); /* sound RAM powers on $00 (a fixed pattern, spec §5.2) */
    a->control = 0xB0;       /* the start-up program on, the ports cleared, the timers off */
    smp_reset(s);            /* PC from $FFFE: $FFC0 */
    snes_dsp_reset(s);
    memset(&s->audio, 0, sizeof s->audio);
}

int snes_apu_step(snes_t *s) {
    return smp_step(s);
}

void snes_apu_run(snes_t *s) {
    snes_apu_t *a = &s->apu;
    int64_t hz = s->tv == SNES_PAL ? SNES_PAL_MASTER_HZ : SNES_NTSC_MASTER_HZ;
    a->acc += (int64_t)(s->clock - a->last) * SMP_HZ;
    a->last = s->clock;
    /* Whole instructions while a cycle's time is there; the last one's overshoot stays as debt (acc < 0). */
    while (a->acc >= hz) {
        int n = smp_step(s);
        if (!n) { /* SLEEP / STOP: the timers still run, nothing else will until reset */
            for (int64_t k = a->acc / hz; k > 0; k--) smp_cycle(a);
            a->acc %= hz;
            break;
        }
        a->acc -= n * hz;
    }
    snes_dsp_run(s); /* the samples due by now */
}

uint8_t snes_apu_port_read(snes_t *s, unsigned port) {
    snes_apu_run(s);
    return s->apu.out[port & 3];
}

void snes_apu_port_write(snes_t *s, unsigned port, uint8_t v) {
    snes_apu_run(s);
    s->apu.in[port & 3] = v;
}
