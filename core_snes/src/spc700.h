/* The SPC700 as a template (plan 21a, "Templates"): one source for the sound CPU and the test harness. No include
 * guard: each instance includes it once, in its own file. Before including it, define
 *   SPC_FN(name)          the prefix of the functions made (e.g. snes_smp_##name)
 *   SPC_CTX               the context type
 *   SPC_REGS(c)           an lvalue spc700_regs_t
 *   SPC_READ(c, addr16)   one bus read (the includer counts its time); SPC_WRITE(c, addr16, v) one bus write
 *   SPC_IDLE(c)           one internal cycle
 * and #undef them after. It makes static int SPC_FN(step)(SPC_CTX *c): one instruction, returning the cycles it used
 * (every cycle is one access or one internal cycle; 0 once SLEEP or STOP has run), and static void
 * SPC_FN(reset)(SPC_CTX *c). The chip has no interrupts on the SNES.
 *
 * Sources: nocash's fullsnes ("SNES APU SPC700 CPU" chapters: the opcode and cycle tables, the flags, DIV's overflow
 * rule, DAA / DAS) and the SNESdev wiki's "SPC-700" page. Which cycles are dummy reads of the destination (MOV dp,A
 * reads dp first; MOV dp,dp and MOV (X)+,A do not) follows SingleStepTests' SPC700 data, which lists every cycle. */

#include <stdbool.h>
#include <stdint.h>

#include "spc700_regs.h"

#define SPCRD(a) SPC_FN(rd)(c, n, (a))
#define SPCWR(a, v) SPC_FN(wr)(c, n, (a), (uint8_t)(v))
#define SPCIO() SPC_FN(io)(c, n)

enum { /* addressing modes: the effective address of an operand in memory */
    SPCM_DP, SPCM_DPX, SPCM_DPY, SPCM_ABS, SPCM_ABSX, SPCM_ABSY, SPCM_IX, SPCM_IDPX, SPCM_IDPY
};

static inline uint8_t SPC_FN(rd)(SPC_CTX *c, int *n, uint16_t a) {
    ++*n;
    return SPC_READ(c, a);
}

static inline void SPC_FN(wr)(SPC_CTX *c, int *n, uint16_t a, uint8_t v) {
    ++*n;
    SPC_WRITE(c, a, v);
}

static inline void SPC_FN(io)(SPC_CTX *c, int *n) {
    ++*n;
    SPC_IDLE(c);
}

static inline uint8_t SPC_FN(fetch)(SPC_CTX *c, int *n) {
    spc700_regs_t *r = &SPC_REGS(c);
    return SPCRD(r->pc++);
}

static inline uint16_t SPC_FN(fetch16)(SPC_CTX *c, int *n) {
    uint16_t lo = SPC_FN(fetch)(c, n);
    return (uint16_t)(lo | SPC_FN(fetch)(c, n) << 8);
}

/* The direct page: $00xx, or $01xx with P set. Offsets wrap within it. */
static inline uint16_t SPC_FN(dp)(const spc700_regs_t *r, unsigned off) {
    return (uint16_t)((r->psw & SPC_P ? 0x100 : 0) | (off & 0xFF));
}

static inline void SPC_FN(nz)(spc700_regs_t *r, uint8_t v) {
    r->psw = (uint8_t)((r->psw & ~(SPC_N | SPC_Z)) | (v & SPC_N) | (v ? 0 : SPC_Z));
}

static inline void SPC_FN(flag)(spc700_regs_t *r, uint8_t f, bool on) {
    r->psw = (uint8_t)(on ? r->psw | f : r->psw & ~f);
}

static inline void SPC_FN(push)(SPC_CTX *c, int *n, uint8_t v) {
    spc700_regs_t *r = &SPC_REGS(c);
    SPCWR(0x100 | r->sp--, v);
}

static inline uint8_t SPC_FN(pull)(SPC_CTX *c, int *n) {
    spc700_regs_t *r = &SPC_REGS(c);
    return SPCRD(0x100 | ++r->sp);
}

/* A dp word: the high byte wraps within the page. */
static inline uint16_t SPC_FN(dpword)(SPC_CTX *c, int *n, uint8_t d, bool gap) {
    spc700_regs_t *r = &SPC_REGS(c);
    uint16_t lo = SPCRD(SPC_FN(dp)(r, d));
    if (gap)
        SPCIO();
    return (uint16_t)(lo | SPCRD(SPC_FN(dp)(r, d + 1u)) << 8);
}

/* The operand's address, with its fetch and internal cycles. `store`: MOV [dp]+Y,A waits after the pointer. */
static uint16_t SPC_FN(ea)(SPC_CTX *c, int *n, int mode, bool store) {
    spc700_regs_t *r = &SPC_REGS(c);
    switch (mode) {
    case SPCM_DP:
        return SPC_FN(dp)(r, SPC_FN(fetch)(c, n));
    case SPCM_DPX:
    case SPCM_DPY: {
        uint8_t d = SPC_FN(fetch)(c, n);
        SPCIO();
        return SPC_FN(dp)(r, d + (mode == SPCM_DPX ? r->x : r->y));
    }
    case SPCM_ABS:
        return SPC_FN(fetch16)(c, n);
    case SPCM_ABSX:
    case SPCM_ABSY: {
        uint16_t a = SPC_FN(fetch16)(c, n);
        SPCIO();
        return (uint16_t)(a + (mode == SPCM_ABSX ? r->x : r->y));
    }
    case SPCM_IX:
        SPCRD(r->pc); /* the next byte, read and dropped */
        return SPC_FN(dp)(r, r->x);
    case SPCM_IDPX: {
        uint8_t d = SPC_FN(fetch)(c, n);
        SPCIO();
        return SPC_FN(dpword)(c, n, (uint8_t)(d + r->x), false);
    }
    default: { /* SPCM_IDPY */
        uint8_t d = SPC_FN(fetch)(c, n);
        if (!store)
            SPCIO();
        uint16_t a = SPC_FN(dpword)(c, n, d, false);
        if (store)
            SPCIO();
        return (uint16_t)(a + r->y);
    }
    }
}

static inline uint8_t SPC_FN(adc)(spc700_regs_t *r, uint8_t a, uint8_t b) {
    unsigned s = a + b + (r->psw & SPC_C);
    SPC_FN(flag)(r, SPC_C, s > 0xFF);
    SPC_FN(flag)(r, SPC_H, (a ^ b ^ s) & 0x10);
    SPC_FN(flag)(r, SPC_V, ~(a ^ b) & (a ^ s) & 0x80);
    SPC_FN(nz)(r, (uint8_t)s);
    return (uint8_t)s;
}

/* The six ALU operations in opcode-row order: OR AND EOR CMP ADC SBC. Returns the result (CMP: a unchanged). */
static inline uint8_t SPC_FN(alu)(spc700_regs_t *r, int kind, uint8_t a, uint8_t b) {
    switch (kind) {
    case 0: a |= b; break;
    case 1: a &= b; break;
    case 2: a ^= b; break;
    case 3:
        SPC_FN(flag)(r, SPC_C, a >= b);
        SPC_FN(nz)(r, (uint8_t)(a - b));
        return a;
    case 4: return SPC_FN(adc)(r, a, b);
    default: return SPC_FN(adc)(r, a, (uint8_t)~b);
    }
    SPC_FN(nz)(r, a);
    return a;
}

/* Shifts and INC / DEC in opcode-row order: ASL ROL LSR ROR DEC INC. */
static inline uint8_t SPC_FN(shift)(spc700_regs_t *r, int kind, uint8_t v) {
    unsigned cin = r->psw & SPC_C;
    switch (kind) {
    case 0: SPC_FN(flag)(r, SPC_C, v & 0x80); v = (uint8_t)(v << 1); break;
    case 1: SPC_FN(flag)(r, SPC_C, v & 0x80); v = (uint8_t)(v << 1 | cin); break;
    case 2: SPC_FN(flag)(r, SPC_C, v & 1); v >>= 1; break;
    case 3: SPC_FN(flag)(r, SPC_C, v & 1); v = (uint8_t)(v >> 1 | cin << 7); break;
    case 4: v--; break;
    default: v++; break;
    }
    SPC_FN(nz)(r, v);
    return v;
}

/* A relative branch, its offset already fetched: 2 cycles more when taken. */
static inline void SPC_FN(branch)(SPC_CTX *c, int *n, int8_t rel, bool taken) {
    if (!taken)
        return;
    SPCIO();
    SPCIO();
    SPC_REGS(c).pc = (uint16_t)(SPC_REGS(c).pc + rel);
}

static inline void SPC_FN(call)(SPC_CTX *c, int *n, uint16_t to) {
    spc700_regs_t *r = &SPC_REGS(c);
    SPC_FN(push)(c, n, (uint8_t)(r->pc >> 8));
    SPC_FN(push)(c, n, (uint8_t)r->pc);
    r->pc = to;
}

static inline void SPC_FN(nz16)(spc700_regs_t *r, unsigned v) {
    r->psw = (uint8_t)((r->psw & ~(SPC_N | SPC_Z)) | (v & 0x8000 ? SPC_N : 0) | ((v & 0xFFFF) ? 0 : SPC_Z));
}

static inline void SPC_FN(setya)(spc700_regs_t *r, unsigned v) {
    r->a = (uint8_t)v;
    r->y = (uint8_t)(v >> 8);
    SPC_FN(nz16)(r, v);
}

/* Columns 4-7 of the ALU and MOV A rows: [odd row][column - 4]. */
static const int8_t SPC_FN(amode)[2][4] = {{SPCM_DP, SPCM_ABS, SPCM_IX, SPCM_IDPX},
                                          {SPCM_DPX, SPCM_ABSX, SPCM_ABSY, SPCM_IDPY}};

/* Rows 0-B, columns 4-9: the ALU with A, or with memory as the destination. */
static void SPC_FN(alu_group)(SPC_CTX *c, int *n, uint8_t op) {
    spc700_regs_t *r = &SPC_REGS(c);
    int kind = op >> 5, odd = (op >> 4) & 1;
    uint16_t dst;
    uint8_t a, b;
    switch (op & 0x0F) {
    case 0x8:
        if (!odd) { /* A,#imm */
            r->a = SPC_FN(alu)(r, kind, r->a, SPC_FN(fetch)(c, n));
            return;
        }
        b = SPC_FN(fetch)(c, n); /* dp,#imm */
        dst = SPC_FN(dp)(r, SPC_FN(fetch)(c, n));
        break;
    case 0x9:
        if (!odd) { /* dp,dp: the source first */
            b = SPCRD(SPC_FN(dp)(r, SPC_FN(fetch)(c, n)));
            dst = SPC_FN(dp)(r, SPC_FN(fetch)(c, n));
        } else { /* (X),(Y) */
            SPCRD(r->pc);
            b = SPCRD(SPC_FN(dp)(r, r->y));
            dst = SPC_FN(dp)(r, r->x);
        }
        break;
    default: /* A,<mode> */
        r->a = SPC_FN(alu)(r, kind, r->a, SPCRD(SPC_FN(ea)(c, n, SPC_FN(amode)[odd][(op & 0x0F) - 4], false)));
        return;
    }
    a = SPC_FN(alu)(r, kind, SPCRD(dst), b);
    if (kind == 3)
        SPCIO(); /* CMP writes nothing back */
    else
        SPCWR(dst, a);
}

/* The m.b operand: a 13-bit address and the bit number in the top 3 bits. */
static inline uint16_t SPC_FN(membit)(SPC_CTX *c, int *n, int *bit) {
    uint16_t w = SPC_FN(fetch16)(c, n);
    *bit = w >> 13;
    return w & 0x1FFF;
}

static void SPC_FN(exec)(SPC_CTX *c, int *n, uint8_t op) {
    spc700_regs_t *r = &SPC_REGS(c);
    uint8_t lo = op & 0x0F, row = op >> 4;

    if (op < 0xC0 && lo >= 4 && lo <= 9) {
        SPC_FN(alu_group)(c, n, op);
        return;
    }
    if (op < 0xC0 && (lo == 0x0B || (lo == 0x0C && !(row & 1)))) { /* shifts, INC, DEC on memory */
        static const int8_t modes[2][2] = {{SPCM_DP, SPCM_DPX}, {SPCM_ABS, SPCM_ABS}};
        uint16_t a = SPC_FN(ea)(c, n, modes[lo == 0x0C][row & 1], false);
        SPCWR(a, SPC_FN(shift)(r, row >> 1, SPCRD(a)));
        return;
    }
    switch (lo) {
    case 0x1: /* TCALL n */
        SPCRD(r->pc);
        SPCIO();
        SPC_FN(call)(c, n, 0);
        SPCIO();
        r->pc = SPCRD((uint16_t)(0xFFDE - 2 * row));
        r->pc |= (uint16_t)(SPCRD((uint16_t)(0xFFDF - 2 * row)) << 8);
        return;
    case 0x2: { /* SET1 / CLR1 dp.bit */
        uint16_t a = SPC_FN(dp)(r, SPC_FN(fetch)(c, n));
        uint8_t v = SPCRD(a), m = (uint8_t)(1u << (row >> 1));
        SPCWR(a, row & 1 ? v & ~m : v | m);
        return;
    }
    case 0x3: { /* BBS / BBC dp.bit,rel */
        uint8_t v = SPCRD(SPC_FN(dp)(r, SPC_FN(fetch)(c, n)));
        SPCIO();
        int8_t rel = (int8_t)SPC_FN(fetch)(c, n);
        SPC_FN(branch)(c, n, rel, ((v >> (row >> 1)) & 1) != (row & 1));
        return;
    }
    case 0x0:
        if (row & 1) { /* BPL BMI BVC BVS BCC BCS BNE BEQ */
            static const uint8_t flags[4] = {SPC_N, SPC_V, SPC_C, SPC_Z};
            int8_t rel = (int8_t)SPC_FN(fetch)(c, n);
            SPC_FN(branch)(c, n, rel, !(r->psw & flags[row >> 2]) == !(row & 2));
            return;
        }
        break;
    }

    switch (op) {
    case 0x00: /* NOP */
        SPCRD(r->pc);
        return;
    /* The flag opcodes. */
    case 0x20: case 0x40: case 0x60: case 0x80: case 0xE0: /* CLRP SETP CLRC SETC CLRV */
        SPCRD(r->pc);
        if (op == 0xE0)
            r->psw &= (uint8_t)~(SPC_V | SPC_H);
        else
            SPC_FN(flag)(r, op == 0x20 || op == 0x40 ? SPC_P : SPC_C, op == 0x40 || op == 0x80);
        return;
    case 0xA0: case 0xC0: case 0xED: /* EI DI NOTC */
        SPCRD(r->pc);
        SPCIO();
        if (op == 0xED)
            r->psw ^= SPC_C;
        else
            SPC_FN(flag)(r, SPC_I, op == 0xA0);
        return;

    /* Moves into registers. */
    case 0xE8: r->a = SPC_FN(fetch)(c, n); SPC_FN(nz)(r, r->a); return; /* MOV A,#imm */
    case 0xCD: r->x = SPC_FN(fetch)(c, n); SPC_FN(nz)(r, r->x); return; /* MOV X,#imm */
    case 0x8D: r->y = SPC_FN(fetch)(c, n); SPC_FN(nz)(r, r->y); return; /* MOV Y,#imm */
    case 0xE4: case 0xF4: case 0xE5: case 0xF5: case 0xF6: case 0xE6: case 0xE7: case 0xF7: /* MOV A,<mode> */
        r->a = SPCRD(SPC_FN(ea)(c, n, SPC_FN(amode)[row & 1][lo - 4], false));
        SPC_FN(nz)(r, r->a);
        return;
    case 0xF8: case 0xF9: case 0xE9: { /* MOV X,dp / dp+Y / abs */
        r->x = SPCRD(SPC_FN(ea)(c, n, op == 0xF8 ? SPCM_DP : op == 0xF9 ? SPCM_DPY : SPCM_ABS, false));
        SPC_FN(nz)(r, r->x);
        return;
    }
    case 0xEB: case 0xFB: case 0xEC: { /* MOV Y,dp / dp+X / abs */
        r->y = SPCRD(SPC_FN(ea)(c, n, op == 0xEB ? SPCM_DP : op == 0xFB ? SPCM_DPX : SPCM_ABS, false));
        SPC_FN(nz)(r, r->y);
        return;
    }
    case 0xBF: /* MOV A,(X)+ */
        SPCRD(r->pc);
        r->a = SPCRD(SPC_FN(dp)(r, r->x++));
        SPCIO();
        SPC_FN(nz)(r, r->a);
        return;
    case 0x7D: case 0xDD: case 0x5D: case 0xFD: case 0x9D: case 0xBD: { /* MOV A,X / A,Y / X,A / Y,A / X,SP / SP,X */
        SPCRD(r->pc);
        uint8_t *dst = op == 0x7D || op == 0xDD ? &r->a : op == 0x5D || op == 0x9D ? &r->x : op == 0xFD ? &r->y : &r->sp;
        *dst = op == 0x7D ? r->x : op == 0xDD ? r->y : op == 0x5D || op == 0xFD ? r->a : op == 0x9D ? r->sp : r->x;
        if (op != 0xBD)
            SPC_FN(nz)(r, *dst);
        return;
    }

    /* Stores: each reads its destination first, except MOV dp,dp and MOV (X)+,A. */
    case 0xC4: case 0xD4: case 0xC5: case 0xD5: case 0xD6: case 0xC6: case 0xC7: case 0xD7: { /* MOV <mode>,A */
        uint16_t a = SPC_FN(ea)(c, n, SPC_FN(amode)[row & 1][lo - 4], true);
        SPCRD(a);
        SPCWR(a, r->a);
        return;
    }
    case 0xD8: case 0xD9: case 0xC9: case 0xCB: case 0xDB: case 0xCC: { /* MOV dp/dp+Y/abs,X; MOV dp/dp+X/abs,Y */
        int mode = op == 0xD8 || op == 0xCB ? SPCM_DP : op == 0xD9 ? SPCM_DPY : op == 0xDB ? SPCM_DPX : SPCM_ABS;
        uint16_t a = SPC_FN(ea)(c, n, mode, true);
        SPCRD(a);
        SPCWR(a, op == 0xD8 || op == 0xD9 || op == 0xC9 ? r->x : r->y);
        return;
    }
    case 0xAF: /* MOV (X)+,A */
        SPCRD(r->pc);
        SPCIO();
        SPCWR(SPC_FN(dp)(r, r->x++), r->a);
        return;
    case 0xFA: { /* MOV dp,dp: the source first */
        uint8_t v = SPCRD(SPC_FN(dp)(r, SPC_FN(fetch)(c, n)));
        SPCWR(SPC_FN(dp)(r, SPC_FN(fetch)(c, n)), v);
        return;
    }
    case 0x8F: { /* MOV dp,#imm */
        uint8_t v = SPC_FN(fetch)(c, n);
        uint16_t a = SPC_FN(dp)(r, SPC_FN(fetch)(c, n));
        SPCRD(a);
        SPCWR(a, v);
        return;
    }

    /* Compares with X and Y. */
    case 0xC8: case 0x3E: case 0x1E: case 0xAD: case 0x7E: case 0x5E: { /* CMP X,#/dp/abs; CMP Y,#/dp/abs */
        uint8_t v = op == 0xC8 || op == 0xAD ? SPC_FN(fetch)(c, n)
                                             : SPCRD(SPC_FN(ea)(c, n, row & 2 ? SPCM_DP : SPCM_ABS, false));
        SPC_FN(alu)(r, 3, op == 0xC8 || op == 0x3E || op == 0x1E ? r->x : r->y, v);
        return;
    }

    /* A, X and Y: shifts, INC, DEC. */
    case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0x9C: case 0xBC: /* ASL ROL LSR ROR DEC INC A */
        SPCRD(r->pc);
        r->a = SPC_FN(shift)(r, row >> 1, r->a);
        return;
    case 0x1D: case 0x3D: /* DEC X / INC X */
        SPCRD(r->pc);
        r->x = SPC_FN(shift)(r, op == 0x1D ? 4 : 5, r->x);
        return;
    case 0xDC: case 0xFC: /* DEC Y / INC Y */
        SPCRD(r->pc);
        r->y = SPC_FN(shift)(r, op == 0xDC ? 4 : 5, r->y);
        return;

    /* Words on the direct page. */
    case 0x1A: case 0x3A: { /* DECW / INCW: low byte written before the high byte is read */
        uint8_t d = SPC_FN(fetch)(c, n);
        uint16_t lo_a = SPC_FN(dp)(r, d), hi_a = SPC_FN(dp)(r, d + 1u);
        unsigned v = SPCRD(lo_a) + (op == 0x3A ? 1u : 0xFFFFu);
        SPCWR(lo_a, v);
        v = (((unsigned)SPCRD(hi_a) << 8) + v) & 0xFFFF; /* v's bits above the low byte carry into the high byte */
        SPCWR(hi_a, v >> 8);
        SPC_FN(nz16)(r, v);
        return;
    }
    case 0x7A: case 0x9A: { /* ADDW / SUBW YA,dp: H from bit 11 */
        uint16_t ya = (uint16_t)(r->y << 8 | r->a), w = SPC_FN(dpword)(c, n, SPC_FN(fetch)(c, n), true);
        if (op == 0x9A)
            w = (uint16_t)~w;
        unsigned s = ya + w + (op == 0x9A);
        SPC_FN(flag)(r, SPC_C, s > 0xFFFF);
        SPC_FN(flag)(r, SPC_H, (ya ^ w ^ s) & 0x1000);
        SPC_FN(flag)(r, SPC_V, ~(ya ^ w) & (ya ^ s) & 0x8000);
        SPC_FN(setya)(r, s & 0xFFFF);
        return;
    }
    case 0x5A: { /* CMPW YA,dp */
        uint16_t ya = (uint16_t)(r->y << 8 | r->a), w = SPC_FN(dpword)(c, n, SPC_FN(fetch)(c, n), false);
        SPC_FN(flag)(r, SPC_C, ya >= w);
        SPC_FN(nz16)(r, (unsigned)(ya - w));
        return;
    }
    case 0xBA: /* MOVW YA,dp */
        SPC_FN(setya)(r, SPC_FN(dpword)(c, n, SPC_FN(fetch)(c, n), true));
        return;
    case 0xDA: { /* MOVW dp,YA: reads the low byte first */
        uint8_t d = SPC_FN(fetch)(c, n);
        SPCRD(SPC_FN(dp)(r, d));
        SPCWR(SPC_FN(dp)(r, d), r->a);
        SPCWR(SPC_FN(dp)(r, d + 1u), r->y);
        return;
    }

    /* Multiply, divide, decimal adjust, nibble swap. */
    case 0xCF: { /* MUL YA: N and Z from Y */
        SPCRD(r->pc);
        for (int i = 0; i < 7; i++)
            SPCIO();
        unsigned p = (unsigned)r->y * r->a;
        r->a = (uint8_t)p;
        r->y = (uint8_t)(p >> 8);
        SPC_FN(nz)(r, r->y);
        return;
    }
    case 0x9E: { /* DIV YA,X: fullsnes's formula, which covers the overflow (Y >= 2X, X = 0) without dividing by 0 */
        SPCRD(r->pc);
        for (int i = 0; i < 10; i++)
            SPCIO();
        unsigned ya = (unsigned)r->y << 8 | r->a, x = r->x;
        SPC_FN(flag)(r, SPC_H, (x & 15) <= (r->y & 15u));
        SPC_FN(flag)(r, SPC_V, r->y >= x);
        if (r->y < 2 * x) {
            r->a = (uint8_t)(ya / x);
            r->y = (uint8_t)(ya % x);
        } else {
            r->a = (uint8_t)(255 - (ya - x * 0x200) / (256 - x));
            r->y = (uint8_t)(x + (ya - x * 0x200) % (256 - x));
        }
        SPC_FN(nz)(r, r->a);
        return;
    }
    case 0xDF: case 0xBE: { /* DAA / DAS */
        SPCRD(r->pc);
        SPCIO();
        bool daa = op == 0xDF;
        if (daa ? (r->psw & SPC_C) || r->a > 0x99 : !(r->psw & SPC_C) || r->a > 0x99) {
            r->a = (uint8_t)(daa ? r->a + 0x60 : r->a - 0x60);
            SPC_FN(flag)(r, SPC_C, daa);
        }
        if (daa ? (r->psw & SPC_H) || (r->a & 15) > 9 : !(r->psw & SPC_H) || (r->a & 15) > 9)
            r->a = (uint8_t)(daa ? r->a + 6 : r->a - 6);
        SPC_FN(nz)(r, r->a);
        return;
    }
    case 0x9F: /* XCN */
        SPCRD(r->pc);
        SPCIO();
        SPCIO();
        SPCIO();
        r->a = (uint8_t)(r->a >> 4 | r->a << 4);
        SPC_FN(nz)(r, r->a);
        return;

    /* Single bits: m.b and TSET1 / TCLR1. */
    case 0x0A: case 0x2A: case 0x4A: case 0x6A: case 0x8A: case 0xAA: { /* OR1 OR1/ AND1 AND1/ EOR1 MOV1 C,m.b */
        int bit;
        bool v = (SPCRD(SPC_FN(membit)(c, n, &bit)) >> bit) & 1, cf = r->psw & SPC_C;
        if (op == 0x2A || op == 0x6A)
            v = !v;
        if (op == 0x0A || op == 0x2A || op == 0x8A)
            SPCIO();
        SPC_FN(flag)(r, SPC_C, op <= 0x2A ? cf || v : op <= 0x6A ? cf && v : op == 0x8A ? cf != v : v);
        return;
    }
    case 0xCA: case 0xEA: { /* MOV1 m.b,C / NOT1 m.b */
        int bit;
        uint16_t a = SPC_FN(membit)(c, n, &bit);
        uint8_t v = SPCRD(a), m = (uint8_t)(1u << bit);
        if (op == 0xCA) {
            SPCIO();
            v = (uint8_t)(r->psw & SPC_C ? v | m : v & ~m);
        } else {
            v ^= m;
        }
        SPCWR(a, v);
        return;
    }
    case 0x0E: case 0x4E: { /* TSET1 / TCLR1 abs: N and Z from A - mem */
        uint16_t a = SPC_FN(fetch16)(c, n);
        uint8_t v = SPCRD(a);
        SPCRD(a);
        SPC_FN(nz)(r, (uint8_t)(r->a - v));
        SPCWR(a, op == 0x0E ? v | r->a : v & ~r->a);
        return;
    }

    /* Branches and jumps. */
    case 0x2F: { /* BRA */
        int8_t rel = (int8_t)SPC_FN(fetch)(c, n);
        SPC_FN(branch)(c, n, rel, true);
        return;
    }
    case 0x2E: case 0xDE: { /* CBNE dp / dp+X,rel */
        uint8_t v = SPCRD(SPC_FN(ea)(c, n, op == 0x2E ? SPCM_DP : SPCM_DPX, false));
        SPCIO();
        int8_t rel = (int8_t)SPC_FN(fetch)(c, n);
        SPC_FN(branch)(c, n, rel, r->a != v);
        return;
    }
    case 0x6E: { /* DBNZ dp,rel */
        uint16_t a = SPC_FN(dp)(r, SPC_FN(fetch)(c, n));
        uint8_t v = (uint8_t)(SPCRD(a) - 1);
        SPCWR(a, v);
        int8_t rel = (int8_t)SPC_FN(fetch)(c, n);
        SPC_FN(branch)(c, n, rel, v != 0);
        return;
    }
    case 0xFE: { /* DBNZ Y,rel */
        SPCRD(r->pc);
        SPCIO();
        int8_t rel = (int8_t)SPC_FN(fetch)(c, n);
        SPC_FN(branch)(c, n, rel, --r->y != 0);
        return;
    }
    case 0x5F: /* JMP abs */
        r->pc = SPC_FN(fetch16)(c, n);
        return;
    case 0x1F: { /* JMP [abs+X] */
        uint16_t a = SPC_FN(ea)(c, n, SPCM_ABSX, false);
        uint16_t lo16 = SPCRD(a);
        r->pc = (uint16_t)(lo16 | SPCRD((uint16_t)(a + 1)) << 8);
        return;
    }
    case 0x3F: { /* CALL abs */
        uint16_t to = SPC_FN(fetch16)(c, n);
        SPCIO();
        SPC_FN(call)(c, n, to);
        SPCIO();
        SPCIO();
        return;
    }
    case 0x4F: { /* PCALL up */
        uint8_t u = SPC_FN(fetch)(c, n);
        SPCIO();
        SPC_FN(call)(c, n, (uint16_t)(0xFF00 | u));
        SPCIO();
        return;
    }
    case 0x0F: /* BRK: push PC and PSW, B set, I clear, through $FFDE */
        SPCRD(r->pc);
        SPC_FN(call)(c, n, 0);
        SPC_FN(push)(c, n, r->psw);
        SPCIO();
        r->psw = (uint8_t)((r->psw | SPC_B) & ~SPC_I);
        r->pc = SPCRD(0xFFDE);
        r->pc |= (uint16_t)(SPCRD(0xFFDF) << 8);
        return;
    case 0x6F: case 0x7F: { /* RET / RETI */
        SPCRD(r->pc);
        SPCIO();
        if (op == 0x7F)
            r->psw = SPC_FN(pull)(c, n);
        uint16_t lo16 = SPC_FN(pull)(c, n);
        r->pc = (uint16_t)(lo16 | SPC_FN(pull)(c, n) << 8);
        return;
    }

    /* The stack. */
    case 0x0D: case 0x2D: case 0x4D: case 0x6D: /* PUSH PSW A X Y */
        SPCRD(r->pc);
        SPC_FN(push)(c, n, op == 0x0D ? r->psw : op == 0x2D ? r->a : op == 0x4D ? r->x : r->y);
        SPCIO();
        return;
    case 0x8E: case 0xAE: case 0xCE: case 0xEE: { /* POP PSW A X Y: no flags but POP PSW's own */
        SPCRD(r->pc);
        SPCIO();
        uint8_t v = SPC_FN(pull)(c, n);
        *(op == 0x8E ? &r->psw : op == 0xAE ? &r->a : op == 0xCE ? &r->x : &r->y) = v;
        return;
    }

    case 0xEF: case 0xFF: /* SLEEP / STOP: stopped until reset (no interrupt reaches this chip on the SNES) */
        SPCRD(r->pc);
        SPCIO();
        if (op == 0xEF)
            r->sleep = true;
        else
            r->stop = true;
        return;
    }
}

static int SPC_FN(step)(SPC_CTX *c) {
    spc700_regs_t *r = &SPC_REGS(c);
    int cycles = 0, *n = &cycles;
    if (r->sleep || r->stop)
        return 0;
    uint8_t op = SPC_FN(fetch)(c, n);
    SPC_FN(exec)(c, n, op);
    return cycles;
}

/* Reset: the chip starts through the vector at $FFFE (the start-up program's). */
static void SPC_FN(reset)(SPC_CTX *c) {
    spc700_regs_t *r = &SPC_REGS(c);
    int cycles = 0, *n = &cycles;
    r->psw = 0;
    r->sleep = r->stop = false;
    r->pc = SPCRD(0xFFFE);
    r->pc |= (uint16_t)(SPCRD(0xFFFF) << 8);
}

#undef SPCRD
#undef SPCWR
#undef SPCIO
