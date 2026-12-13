/* The 6502 (the NES's 2A03 / 2A07: no decimal mode). A plain interpreter in which every cycle is a bus access:
 * nes_cpu_read / nes_cpu_write tick the machine first, so each instruction takes exactly its cycles, with the dummy
 * reads and writes the real chip makes (NESdev wiki: "6502 cycle times", "CPU interrupts", "CPU unofficial
 * opcodes").
 *
 * Opcodes are read by their bit fields aaabbbcc: cc picks the column group, aaa the operation, bbb the addressing
 * mode. The odd ones out are cases of their own. */
#include "nes_internal.h"

enum { FC = NES_FLAG_C, FZ = NES_FLAG_Z, FI = NES_FLAG_I, FB = NES_FLAG_B, FU = NES_FLAG_U, FV = NES_FLAG_V,
       FN = NES_FLAG_N };
enum { INT_HW, INT_BRK, INT_RESET };

static void dma(nes_t *n, uint16_t addr);

/* A read cycle: where a waiting sample fetch halts the CPU (writes cannot be halted). */
static uint8_t rd(nes_t *n, uint16_t addr) {
    if (n->apu.dmc_dma && n->cycles + 1 >= n->apu.dmc_halt_at) dma(n, addr);
    return nes_cpu_read(n, addr);
}

static void wr(nes_t *n, uint16_t addr, uint8_t v) {
    nes_cpu_write(n, addr, v);
}

static uint8_t fetch(nes_t *n) {
    return rd(n, n->cpu.pc++);
}

static void push(nes_t *n, uint8_t v) {
    wr(n, (uint16_t)(0x100 | n->cpu.s--), v);
}

static uint8_t pull(nes_t *n) {
    return rd(n, (uint16_t)(0x100 | ++n->cpu.s));
}

static void nz(nes_cpu_t *c, uint8_t v) {
    c->p = (uint8_t)((c->p & ~(FN | FZ)) | (v & FN) | (v ? 0 : FZ));
}

static void set_carry(nes_cpu_t *c, int on) {
    c->p = (uint8_t)((c->p & ~FC) | (on ? FC : 0));
}

static void set_p(nes_cpu_t *c, uint8_t v) {
    c->p = (uint8_t)((v & ~FB) | FU);
}

/* --- Addresses ------------------------------------------------------------------------------------------------- */

static uint16_t absolute(nes_t *n) {
    uint8_t lo = fetch(n);
    return (uint16_t)(lo | fetch(n) << 8);
}

/* A pointer in zero page; its high byte wraps to $00. */
static uint16_t zp_pointer(nes_t *n, uint8_t p) {
    uint8_t lo = rd(n, p);
    return (uint16_t)(lo | rd(n, (uint8_t)(p + 1)) << 8);
}

/* Base + index. The chip first reads at the address without the carry into the high byte: only when the page changes
 * for a read, always for a write or read-modify-write. */
static uint16_t indexed(nes_t *n, uint16_t base, uint8_t i, bool write) {
    uint16_t a = (uint16_t)(base + i);
    if (write || (a ^ base) & 0xFF00) rd(n, (uint16_t)((base & 0xFF00) | (a & 0xFF)));
    return a;
}

/* The operand's address in the regular columns: bbb = (zp,X) or immediate, zp, immediate, abs, (zp),Y, zp,X,
 * abs,Y, abs,X. An immediate's address is the byte after the opcode. */
static uint16_t operand(nes_t *n, uint8_t op, bool write) {
    nes_cpu_t *c = &n->cpu;
    uint8_t i = (op & 0xC2) == 0x82 ? c->y : c->x; /* STX, LDX, SAX, LAX, SHX, SHA index with Y */
    uint8_t p;
    switch (op >> 2 & 7) {
    case 0:
        if (!(op & 1)) return c->pc++;
        p = fetch(n);
        rd(n, p);
        return zp_pointer(n, (uint8_t)(p + c->x));
    case 1: return fetch(n);
    case 2: return c->pc++;
    case 3: return absolute(n);
    case 4: p = fetch(n); return indexed(n, zp_pointer(n, p), c->y, write);
    case 5: p = fetch(n); rd(n, p); return (uint8_t)(p + i);
    case 6: return indexed(n, absolute(n), c->y, write);
    default: return indexed(n, absolute(n), i, write);
    }
}

/* SHY, SHX, SHA, TAS: the value is ANDed with the base's high byte + 1, and a crossed page takes that as its high
 * byte. */
static void store_high(nes_t *n, uint16_t base, uint8_t i, uint8_t v) {
    uint16_t a = indexed(n, base, i, true);
    v &= (uint8_t)((base >> 8) + 1);
    if ((a ^ base) & 0xFF00) a = (uint16_t)(v << 8 | (a & 0xFF));
    wr(n, a, v);
}

/* --- Arithmetic ------------------------------------------------------------------------------------------------ */

static void adc(nes_cpu_t *c, uint8_t v) {
    unsigned sum = c->a + v + (c->p & FC);
    c->p = (uint8_t)((c->p & ~FV) | ((~(c->a ^ v) & (c->a ^ sum) & 0x80) ? FV : 0));
    set_carry(c, sum > 0xFF);
    c->a = (uint8_t)sum;
    nz(c, c->a);
}

static void compare(nes_cpu_t *c, uint8_t r, uint8_t v) {
    set_carry(c, r >= v);
    nz(c, (uint8_t)(r - v));
}

/* ORA AND EOR ADC - LDA CMP SBC (aaa of the cc = 01 column). */
static void alu(nes_cpu_t *c, int aaa, uint8_t v) {
    switch (aaa) {
    case 0: c->a |= v; nz(c, c->a); break;
    case 1: c->a &= v; nz(c, c->a); break;
    case 2: c->a ^= v; nz(c, c->a); break;
    case 3: adc(c, v); break;
    case 5: c->a = v; nz(c, c->a); break;
    case 6: compare(c, c->a, v); break;
    default: adc(c, (uint8_t)~v); break;
    }
}

/* ASL ROL LSR ROR (aaa 0-3), DEC (6), INC (7) on a value. */
static uint8_t modify(nes_cpu_t *c, int aaa, uint8_t v) {
    uint8_t carry = c->p & FC, r;
    switch (aaa) {
    case 0: r = (uint8_t)(v << 1); set_carry(c, v & 0x80); break;
    case 1: r = (uint8_t)(v << 1 | carry); set_carry(c, v & 0x80); break;
    case 2: r = v >> 1; set_carry(c, v & 1); break;
    case 3: r = (uint8_t)(v >> 1 | carry << 7); set_carry(c, v & 1); break;
    case 6: r = (uint8_t)(v - 1); break;
    default: r = (uint8_t)(v + 1); break;
    }
    nz(c, r);
    return r;
}

/* A read-modify-write: read, write the old value back, write the new. */
static uint8_t rmw(nes_t *n, uint16_t addr, int aaa) {
    uint8_t v = rd(n, addr);
    wr(n, addr, v);
    v = modify(&n->cpu, aaa, v);
    wr(n, addr, v);
    return v;
}

/* --- Control --------------------------------------------------------------------------------------------------- */

/* IRQ, NMI, BRK and reset share one sequence. The vector is chosen after the pushes, so an NMI arriving during a BRK
 * or an IRQ entry takes it over (BRK's pushes, the NMI's vector). Reset reads instead of writing. */
static void interrupt(nes_t *n, int kind) {
    nes_cpu_t *c = &n->cpu;
    if (kind == INT_BRK) {
        fetch(n); /* the byte after BRK is skipped */
    } else {
        rd(n, c->pc);
        rd(n, c->pc);
    }
    if (kind == INT_RESET) {
        for (int i = 0; i < 3; i++) rd(n, (uint16_t)(0x100 | c->s--));
    } else {
        push(n, (uint8_t)(c->pc >> 8));
        push(n, (uint8_t)c->pc);
        push(n, (uint8_t)(c->p | (kind == INT_BRK ? FB : 0)));
    }
    uint16_t vector = 0xFFFE;
    if (kind == INT_RESET) {
        vector = 0xFFFC;
    } else if (c->nmi_edge) {
        c->nmi_edge = false;
        vector = 0xFFFA;
    }
    c->p |= FI;
    uint8_t lo = rd(n, vector);
    c->pc = (uint16_t)(lo | rd(n, (uint16_t)(vector + 1)) << 8);
    c->poll = false; /* the handler's first instruction always runs */
}

static void branch(nes_t *n, bool taken) {
    nes_cpu_t *c = &n->cpu;
    int8_t offset = (int8_t)fetch(n);
    if (!taken) return;
    bool poll = c->poll;
    rd(n, c->pc);
    uint16_t target = (uint16_t)(c->pc + offset);
    if ((target ^ c->pc) & 0xFF00) rd(n, (uint16_t)((c->pc & 0xFF00) | (target & 0xFF)));
    else c->poll = poll; /* no page crossed: the last cycle does not poll */
    c->pc = target;
}

static void execute(nes_t *n, uint8_t op) {
    nes_cpu_t *c = &n->cpu;
    int aaa = op >> 5, bbb = op >> 2 & 7;
    uint8_t v, lo;
    uint16_t a;
    switch (op) {
    case 0x00: interrupt(n, INT_BRK); return;
    case 0x20: /* JSR */
        lo = fetch(n);
        rd(n, (uint16_t)(0x100 | c->s));
        push(n, (uint8_t)(c->pc >> 8));
        push(n, (uint8_t)c->pc);
        c->pc = (uint16_t)(lo | rd(n, c->pc) << 8);
        return;
    case 0x40: /* RTI */
        rd(n, c->pc);
        rd(n, (uint16_t)(0x100 | c->s));
        set_p(c, pull(n));
        lo = pull(n);
        c->pc = (uint16_t)(lo | pull(n) << 8);
        return;
    case 0x60: /* RTS */
        rd(n, c->pc);
        rd(n, (uint16_t)(0x100 | c->s));
        lo = pull(n);
        c->pc = (uint16_t)(lo | pull(n) << 8);
        rd(n, c->pc++);
        return;
    case 0x4C: c->pc = absolute(n); return;
    case 0x6C: /* JMP (abs): the high byte comes from the same page */
        a = absolute(n);
        lo = rd(n, a);
        c->pc = (uint16_t)(lo | rd(n, (uint16_t)((a & 0xFF00) | ((a + 1) & 0xFF))) << 8);
        return;
    case 0x08: rd(n, c->pc); push(n, c->p | FB); return; /* PHP */
    case 0x28: rd(n, c->pc); rd(n, (uint16_t)(0x100 | c->s)); set_p(c, pull(n)); return; /* PLP */
    case 0x48: rd(n, c->pc); push(n, c->a); return; /* PHA */
    case 0x68: rd(n, c->pc); rd(n, (uint16_t)(0x100 | c->s)); c->a = pull(n); nz(c, c->a); return; /* PLA */
    /* The implied ones: a dummy read of the next byte. */
    case 0x18: rd(n, c->pc); c->p &= (uint8_t)~FC; return;
    case 0x38: rd(n, c->pc); c->p |= FC; return;
    case 0x58: rd(n, c->pc); c->p &= (uint8_t)~FI; return;
    case 0x78: rd(n, c->pc); c->p |= FI; return;
    case 0xB8: rd(n, c->pc); c->p &= (uint8_t)~FV; return;
    case 0xD8: rd(n, c->pc); c->p &= (uint8_t)~NES_FLAG_D; return;
    case 0xF8: rd(n, c->pc); c->p |= NES_FLAG_D; return;
    case 0x88: rd(n, c->pc); nz(c, --c->y); return;
    case 0xC8: rd(n, c->pc); nz(c, ++c->y); return;
    case 0xCA: rd(n, c->pc); nz(c, --c->x); return;
    case 0xE8: rd(n, c->pc); nz(c, ++c->x); return;
    case 0xA8: rd(n, c->pc); nz(c, c->y = c->a); return;
    case 0x98: rd(n, c->pc); nz(c, c->a = c->y); return;
    case 0xAA: rd(n, c->pc); nz(c, c->x = c->a); return;
    case 0x8A: rd(n, c->pc); nz(c, c->a = c->x); return;
    case 0xBA: rd(n, c->pc); nz(c, c->x = c->s); return;
    case 0x9A: rd(n, c->pc); c->s = c->x; return;
    case 0xEA: case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA: rd(n, c->pc); return;
    case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52:
    case 0x62: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2: c->jammed = true; return; /* KIL */
    /* The unofficial immediates. 8B and AB are unstable on the real chip; the usual "magic" constant is $FF. */
    case 0x0B: case 0x2B: c->a &= fetch(n); nz(c, c->a); set_carry(c, c->a & 0x80); return; /* ANC */
    case 0x4B: c->a = modify(c, 2, c->a & fetch(n)); return;                              /* ALR */
    case 0x6B:                                                                            /* ARR */
        c->a &= fetch(n);
        c->a = (uint8_t)(c->a >> 1 | (c->p & FC) << 7);
        nz(c, c->a);
        set_carry(c, c->a & 0x40);
        c->p = (uint8_t)((c->p & ~FV) | ((c->a ^ c->a << 1) & 0x40));
        return;
    case 0x8B: c->a = c->x & fetch(n); nz(c, c->a); return;  /* XAA */
    case 0xAB: c->a = c->x = fetch(n); nz(c, c->a); return;  /* LXA */
    case 0xCB:                                                /* AXS */
        v = fetch(n);
        set_carry(c, (c->a & c->x) >= v);
        c->x = (uint8_t)((c->a & c->x) - v);
        nz(c, c->x);
        return;
    case 0xEB: adc(c, (uint8_t)~fetch(n)); return; /* SBC # */
    case 0x9C: store_high(n, absolute(n), c->x, c->y); return;          /* SHY */
    case 0x9E: store_high(n, absolute(n), c->y, c->x); return;          /* SHX */
    case 0x9F: store_high(n, absolute(n), c->y, c->a & c->x); return;   /* SHA abs,Y */
    case 0x93: v = fetch(n); store_high(n, zp_pointer(n, v), c->y, c->a & c->x); return; /* SHA (zp),Y */
    case 0x9B: c->s = c->a & c->x; store_high(n, absolute(n), c->y, c->s); return;      /* TAS */
    case 0xBB: /* LAS */
        v = rd(n, indexed(n, absolute(n), c->y, false)) & c->s;
        c->a = c->x = c->s = v;
        nz(c, v);
        return;
    }
    if ((op & 0x1F) == 0x10) { /* branches: N V C Z, taken when the flag equals bit 5 */
        static const uint8_t flag[4] = {FN, FV, FC, FZ};
        branch(n, !(c->p & flag[aaa >> 1]) == !(op & 0x20));
        return;
    }
    switch (op & 3) {
    case 0: /* BIT STY LDY CPY CPX, and NOPs that read */
        if (aaa == 4 && bbb) {
            wr(n, operand(n, op, true), c->y);
            return;
        }
        v = rd(n, operand(n, op, false));
        if (aaa == 5) nz(c, c->y = v);
        else if (bbb & 4) return; /* zp,X and abs,X NOPs */
        else if (aaa == 1) c->p = (uint8_t)((c->p & ~(FN | FV | FZ)) | (v & (FN | FV)) | (c->a & v ? 0 : FZ));
        else if (aaa == 6) compare(c, c->y, v);
        else if (aaa == 7) compare(c, c->x, v);
        return;
    case 1: /* ORA AND EOR ADC STA LDA CMP SBC */
        if (aaa != 4) alu(c, aaa, rd(n, operand(n, op, false)));
        else if (bbb == 2) fetch(n); /* $89: a NOP with an immediate */
        else wr(n, operand(n, op, true), c->a);
        return;
    case 2: /* ASL ROL LSR ROR STX LDX DEC INC */
        if (bbb == 0) { /* LDX #, and the NOPs with an immediate */
            v = fetch(n);
            if (aaa == 5) nz(c, c->x = v);
        } else if (bbb == 2) { /* on A */
            rd(n, c->pc);
            c->a = modify(c, aaa, c->a);
        } else if (aaa == 4) {
            wr(n, operand(n, op, true), c->x);
        } else if (aaa == 5) {
            nz(c, c->x = rd(n, operand(n, op, false)));
        } else {
            rmw(n, operand(n, op, true), aaa);
        }
        return;
    default: /* unofficial: SLO RLA SRE RRA SAX LAX DCP ISC, a modify and then the cc = 01 operation */
        if (aaa == 4) wr(n, operand(n, op, true), c->a & c->x);
        else if (aaa == 5) nz(c, c->a = c->x = rd(n, operand(n, op, false)));
        else alu(c, aaa, rmw(n, operand(n, op, true), aaa));
        return;
    }
}

/* The two DMAs (NESdev wiki, "DMA") while the CPU is halted on a read of addr, which it repeats on every cycle they
 * leave idle. Reads (gets) come on even cycles, writes (puts) on odd ones. The sprite DMA ($4014): a halt cycle, one
 * more to line up on a get, then 256 get / put pairs to $2004: 513 or 514 cycles. The sample fetch: its halt, a dummy
 * cycle, then the next get, which it takes before the sprite DMA (that then lines up again). Their idle cycles
 * overlap. The interrupt poll of the instruction before stands. */
static void dma(nes_t *n, uint16_t addr) {
    nes_apu_t *a = &n->apu;
    bool oam = n->dma_pending, started = false, have = false;
    int i = 0, dmc = -1, idle = 0; /* the sprite byte; cycles since the sample fetch halted (-1: not halted) */
    uint8_t v = 0;
    n->dma_pending = false;
    for (;;) {
        if (dmc < 0 && a->dmc_dma && n->cycles + 1 >= a->dmc_halt_at) dmc = 0;
        if (!oam && dmc < 0) return;
        bool get = !((n->cycles + 1) & 1);
        if (dmc >= 2 && get) {
            nes_apu_dmc_fill(n, nes_cpu_read(n, a->dmc_addr));
            dmc = -1;
            continue;
        }
        if (oam && started && get && !have) {
            v = nes_cpu_read(n, (uint16_t)(n->dma_page << 8 | i));
            have = true;
        } else if (oam && have && !get) {
            nes_cpu_write(n, 0x2004, v);
            have = false;
            oam = ++i < 256;
        } else if (idle++ && (addr == 0x4016 || addr == 0x4017)) {
            nes_tick_fast(n); /* the controllers see back-to-back reads as one (NES-001): no more clocks */
        } else {
            nes_cpu_read(n, addr);
        }
        started = true;
        if (dmc >= 0) dmc++;
    }
}

/* --- The outside ----------------------------------------------------------------------------------------------- */

void nes_cpu_step(nes_t *n) {
    nes_cpu_t *c = &n->cpu;
    if (c->jammed) {
        nes_tick_fast(n);
        return;
    }
    if (c->take_int) interrupt(n, INT_HW);
    else execute(n, fetch(n));
    c->take_int = c->poll;
    if (n->dma_pending) dma(n, c->pc); /* the next cycle reads at PC (an opcode or an interrupt's dummy read) */
}

void nes_cpu_reset(nes_t *n) {
    nes_cpu_t *c = &n->cpu;
    c->nmi_edge = c->jammed = false;
    interrupt(n, INT_RESET);
    c->take_int = false;
}

void nes_cpu_set_nmi(nes_t *n, int level) {
    n->cpu.nmi_line = level != 0; /* the edge is found by the CPU's look in nes_tick */
}

void nes_cpu_set_irq(nes_t *n, int source_bit, int level) {
    if (level) n->cpu.irq |= (uint8_t)source_bit;
    else n->cpu.irq &= (uint8_t)~source_bit;
}
