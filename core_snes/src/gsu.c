/* The Super FX (GSU): its registers at $3000-$34FF, its view of the cartridge, start and STOP, and the interpreter the
 * CPU's clock pulls along (the 21b plan's Task 2; the other opcodes, the code cache, the exact cycle counts and PLOT
 * come in Tasks 3-5).
 * Sources: fullsnes, "SNES Cart GSU-n Memory Map", "... I/O Map", "GSU CPU JMP and Prefix Opcodes", "GSU CPU MOV
 * Opcodes". Nothing here comes from another emulator's code. */
#include <string.h>

#include "snes_internal.h"

/* SFR's bits (fullsnes, "GSU I/O Map") and SCMR's bus bits. */
enum { F_GO = 0x0020, F_ALT1 = 0x0100, F_ALT2 = 0x0200, F_B = 0x1000, F_IRQ = 0x8000, F_PREFIX = F_ALT1 | F_ALT2 | F_B,
       SCMR_RAN = 0x08, SCMR_RON = 0x10 };

void snes_gsu_reset(snes_t *s) {
    memset(&s->gsu, 0, sizeof s->gsu);
    s->gsu.r.vcr = s->cart.gsu2 ? 0x04 : 0x01; /* fullsnes, VCR: 1 the first chip, 4 the GSU-2 */
    s->gsu.pipe = 0x01;                        /* NOP */
}

/* SCMR's RON and RAN bits while GO is set: the buses the GSU has now. With GO clear the CPU has both, whatever the
 * bits say (decided in the 21b plan). */
uint8_t snes_gsu_owns(const snes_t *s) {
    return s->gsu.r.sfr & F_GO ? s->gsu.r.scmr & (SCMR_RON | SCMR_RAN) : 0;
}

/* The bus a bank of the GSU's view is on: ROM in $00-$5F, RAM in $70-$71, none elsewhere. */
static inline uint8_t bank_bus(uint8_t bank) {
    return bank < 0x60 ? SCMR_RON : bank == 0x70 || bank == 0x71 ? SCMR_RAN : 0;
}

/* The GSU's view (fullsnes, "GSU Memory Map", the GSU-2's for both generations): $00-$3F the ROM as LoROM, its lower
 * halves the same; $40-$5F the ROM in 64 KiB banks; $70-$71 the RAM. 2 MiB of ROM at most. A bank outside them reads
 * $FF (decided in the plan). */
static uint8_t gsu_read(const snes_t *s, uint8_t bank, uint16_t a) {
    if (bank < 0x40) return s->rom[(bank << 15 | (a & 0x7FFF)) & s->rom_mask];
    if (bank < 0x60) return s->rom[((bank & 0x1Fu) << 16 | a) & s->rom_mask];
    if ((bank == 0x70 || bank == 0x71) && s->sram) return s->sram[((bank & 1u) << 16 | a) & s->sram_mask];
    return 0xFF;
}

/* One instruction, a prefix byte included: its GSU cycles. The byte behind it is already in the pipeline, so the byte
 * after a jump runs before the jump's target, and R15 is the address of the byte after the opcode (fullsnes, "GSU
 * CPU JMP and Prefix Opcodes"). Every byte fetched is a cycle here; Task 4 makes the counts exact. */
static unsigned step(snes_t *s) {
    snes_gsu_t *g = &s->gsu;
    uint16_t *r = g->r.r, target = 0;
    uint8_t op = g->pipe, pbr = g->r.pbr, n = op & 15;
    unsigned cycles = 1;
    bool jump = false, prefix = false;
#define OPERAND() (cycles++, gsu_read(s, pbr, r[15]++))
#define SET(reg, v) ((reg) == 15 ? (void)(jump = true, target = (v)) : (void)(r[reg] = (v)))
    switch (op >> 4) {
    case 0x0:
        if (op == 0x00) { /* STOP: the IRQ flag is set even when CFGR masks the line */
            g->r.sfr = (uint16_t)((g->r.sfr & ~F_GO) | F_IRQ);
            g->irq_at = g->clock;
        } else if (op >= 0x05) { /* BRA BGE BLT BNE BEQ BPL BMI BCC BCS BVC BVS: the prefixes stay */
            /* Each pair tests one bit, the even opcode for 0 and the odd one for 1: S ^ OV, Z, S, CY, OV. */
            static const uint8_t flag[8] = {0, 0, 0, 0, 0x02, 0x08, 0x04, 0x10};
            int8_t e = (int8_t)OPERAND();
            unsigned f = g->r.sfr, bit = op < 0x08 ? (f >> 3 ^ f >> 4) & 1 : !!(f & flag[op >> 1]);
            if (op == 0x05 || bit == (op & 1u)) jump = true, target = (uint16_t)(r[15] + e);
            prefix = true;
        }
        break; /* $01 NOP; $02-$04 are Task 3's */
    case 0x1: g->dreg = n, prefix = true; break;                         /* TO Rn */
    case 0x2: g->sreg = g->dreg = n, g->r.sfr |= F_B, prefix = true; break; /* WITH Rn */
    case 0xB: g->sreg = n, prefix = true; break;                         /* FROM Rn */
    case 0x3:
        if (op >= 0x3D) g->r.sfr |= (uint16_t)((op - 0x3C) << 8), prefix = true; /* ALT1, ALT2, ALT3 = both */
        break;
    case 0x9:
        if (n >= 8 && n <= 13) jump = true, target = r[n]; /* JMP Rn */
        break;
    case 0xA: SET(n, (uint16_t)(int8_t)OPERAND()); break; /* IBT Rn,#pp */
    case 0xF: {                                           /* IWT Rn,#yyxx */
        uint8_t lo = OPERAND();
        SET(n, (uint16_t)(lo | OPERAND() << 8));
        break;
    }
    default: break;
    }
#undef OPERAND
#undef SET
    if (!prefix) g->r.sfr &= ~F_PREFIX, g->sreg = g->dreg = 0; /* every opcode but a prefix or a branch */
    g->pipe = gsu_read(s, pbr, r[15]);
    r[15] = jump ? target : (uint16_t)(r[15] + 1);
    return cycles;
}

/* GO, RON or RAN changed: the CPU's ROM and RAM pages change hands. */
static void owner_changed(snes_t *s, uint8_t before) {
    if (snes_gsu_owns(s) != before) snes_bus_map(s);
}

/* Whole instructions while GO is set and its clock is behind `until`; a GSU cycle is 2 master clocks at 10.74 MHz,
 * 1 at 21.48 MHz (CLSR). Stopped, or waiting for a bus the CPU holds, its clock follows the CPU's. */
void snes_gsu_run(snes_t *s, uint64_t until) {
    snes_gsu_t *g = &s->gsu;
    uint8_t before = snes_gsu_owns(s);
    while ((g->r.sfr & F_GO) && g->clock < until) {
        uint8_t bus = bank_bus(g->r.pbr);
        if (bus & ~g->r.scmr) break;
        unsigned n = step(s);
        g->cycles += n;
        g->clock += g->r.clsr ? n : n * 2;
    }
    if (g->clock < until) g->clock = until;
    owner_changed(s, before);
}

uint8_t snes_gsu_vector_byte(uint32_t a) {
    /* fullsnes, "GSU Memory Map": with GO and RON set the CPU reads $0100 at every even address, but $0104 at $xxx4,
     * $0108 at $xxxA and $010C at $xxxE (the COP, NMI and IRQ vectors). */
    static const uint8_t low[8] = {0x00, 0x00, 0x04, 0x00, 0x00, 0x08, 0x00, 0x0C};
    return a & 1 ? 0x01 : low[a >> 1 & 7];
}

/* $3000-$34FF onto $00-$3F (the GSU-2's mirrors, fullsnes "GSU I/O Map"): $3020-$302F repeat $3030-$303F, every
 * 64 bytes repeat $3000-$303F, the cache's window $3100-$32FF (Task 4) apart; -1 for the window. */
static int reg_index(uint16_t off) {
    if (off >= 0x3100 && off < 0x3300) return -1;
    int i = off & 0x3F;
    return i >= 0x20 ? i | 0x10 : i;
}

/* The caller has caught the GSU up to the CPU's clock. Unused and write-only registers read $00. */
uint8_t snes_gsu_reg_read(snes_t *s, uint16_t off) {
    snes_gsu_t *g = &s->gsu;
    int i = reg_index(off);
    if (i < 0) return 0x00;
    if (i < 0x20) return (uint8_t)(g->r.r[i >> 1] >> (i & 1) * 8);
    switch (i) {
    case 0x30: return (uint8_t)g->r.sfr;
    case 0x31: {
        uint8_t v = (uint8_t)(g->r.sfr >> 8);
        g->r.sfr &= ~F_IRQ; /* reading it takes the IRQ back */
        return v;
    }
    case 0x34: return g->r.pbr;
    case 0x36: return g->r.rombr;
    case 0x3B: return g->r.vcr;
    case 0x3C: return g->r.rambr;
    case 0x3E: return (uint8_t)g->r.cbr;
    case 0x3F: return (uint8_t)(g->r.cbr >> 8);
    default: return 0x00;
    }
}

void snes_gsu_reg_write(snes_t *s, uint16_t off, uint8_t v) {
    snes_gsu_t *g = &s->gsu;
    int i = reg_index(off);
    uint8_t before = snes_gsu_owns(s);
    bool was_go = g->r.sfr & F_GO;
    if (i < 0) return;
    if (i < 0x20) {
        /* An even address only latches the byte; an odd one writes the word. R15's high byte also sets GO. */
        if (!(i & 1)) {
            g->latch = v;
            return;
        }
        g->r.r[i >> 1] = (uint16_t)(v << 8 | g->latch);
        if (i != 0x1F) return;
        /* The GSU goes on from R15 as after a jump with a NOP behind it: the NOP clears the prefixes. */
        g->pipe = 0x01;
        g->r.sfr |= F_GO;
    } else {
        switch (i) {
        case 0x30:
            /* Bits 1-5 can be written. GO = 0 stops the program and sets CBR = 0 (the cache emptied: Task 4). */
            g->r.sfr = (uint16_t)((g->r.sfr & ~0x3E) | (v & 0x3E));
            if (!(v & F_GO)) g->r.cbr = 0;
            break;
        case 0x34: g->r.pbr = v; break;
        case 0x37: g->r.cfgr = v & 0xA0; break; /* bit 7 masks the IRQ line, bit 5 MS0 */
        case 0x38: g->r.scbr = v; break;
        case 0x39: g->r.clsr = v & 1; break;
        case 0x3A: g->r.scmr = v & 0x3F; break;
        default: return; /* BRAMR ($3033) has nothing to switch on any board made; the rest is read-only */
        }
    }
    if (!was_go && (g->r.sfr & F_GO)) g->clock = s->clock; /* it starts at the CPU's clock */
    owner_changed(s, before);
}

/* The line to the CPU: SFR's IRQ flag unless CFGR bit 7 masks it; it rose at the STOP's clock. */
bool snes_gsu_irq(const snes_t *s, uint64_t *at) {
    *at = s->gsu.irq_at;
    return (s->gsu.r.sfr & F_IRQ) && !(s->gsu.r.cfgr & 0x80);
}
