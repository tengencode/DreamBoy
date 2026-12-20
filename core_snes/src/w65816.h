/* The 65816 as a template (plan 21a, "Templates"): one source for the SNES CPU, the SA-1 and the test harnesses.
 * No include guard: each instance includes it once, in its own file. Before including it, define
 *   W65_FN(name)          the prefix of the functions made (e.g. snes_cpu_##name)
 *   W65_CTX               the context type
 *   W65_REGS(c)           an lvalue w65816_regs_t
 *   W65_READ(c, addr24)   one bus read (the includer counts its time); W65_WRITE(c, addr24, v) one bus write
 *   W65_IDLE(c)           one internal cycle
 *   W65_POLL(c)           called once at the end of every step: the chip samples its interrupt lines before an
 *                         instruction's last cycle, so the includer sets nmi_edge / irq_line as they were when its
 *                         last counted access began (may be empty)
 *   W65_VEC(c, vector, value)  optional: the address a hardware interrupt or reset jumps to, given the vector's
 *                         bank-0 address and the word read there (the two reads happen either way). Left out, it
 *                         is the word read. BRK and COP never ask. (The SA-1 replaces vectors on both processors.)
 * and #undef them after. It makes static int W65_FN(step)(W65_CTX *c): one instruction, one interrupt entry or one
 * byte of a block move, returning the bus and internal cycles it used (0 while stopped, or waiting with no line
 * raised), and static void W65_FN(reset)(W65_CTX *c). Interrupts enter between steps: a raised nmi_edge (cleared on
 * entry), or irq_line with I clear (the includer drops the line).
 *
 * Sources: the WDC W65C816S data sheet (opcodes, addressing modes, the cycle table and its notes: + 1 for 16-bit M or
 * X, + 1 when D low != 0, + 1 when an index crosses a page or is 16 bits, writes always), gilyon's snes-tests README
 * (PLB at S = $1FF, the (dp,X) quirk), 6502.org's decimal-mode tutorial (appendices A and C), and SingleStepTests'
 * 65816 data (tests/unit/test_snes_sst.c) where those leave a case open. */

#include <stdbool.h>
#include <stdint.h>

#include "w65816_regs.h"

#ifndef W65_VEC
#define W65_VEC(c, vector, value) (value)
#endif

/* An address with this bit set lies in bank 0 and its next byte wraps within bank 0 (direct page, stack); any other
 * address's next byte is the next of the 24-bit space. */
#define W65_B0 0x1000000u
#define W65RD(a) W65_FN(rd)(c, n, (a))
#define W65WR(a, v) W65_FN(wr)(c, n, (a), (uint8_t)(v))
#define W65IO() W65_FN(io)(c, n)

static inline uint8_t W65_FN(rd)(W65_CTX *c, int *n, uint32_t a) {
    ++*n;
    return W65_READ(c, a & 0xFFFFFF);
}

static inline void W65_FN(wr)(W65_CTX *c, int *n, uint32_t a, uint8_t v) {
    ++*n;
    W65_WRITE(c, a & 0xFFFFFF, v);
}

static inline void W65_FN(io)(W65_CTX *c, int *n) {
    ++*n;
    W65_IDLE(c);
}

static inline uint32_t W65_FN(next)(uint32_t a) {
    return (a & W65_B0) ? (W65_B0 | ((a + 1) & 0xFFFF)) : ((a + 1) & 0xFFFFFF);
}

static inline uint8_t W65_FN(fetch)(W65_CTX *c, int *n) {
    w65816_regs_t *r = &W65_REGS(c);
    uint8_t v = W65RD((uint32_t)r->pbr << 16 | r->pc);
    r->pc++;
    return v;
}

static inline uint16_t W65_FN(fetch16)(W65_CTX *c, int *n) {
    uint16_t lo = W65_FN(fetch)(c, n);
    return (uint16_t)(lo | W65_FN(fetch)(c, n) << 8);
}

static inline uint16_t W65_FN(load)(W65_CTX *c, int *n, uint32_t a, bool wide) {
    uint16_t v = W65RD(a);
    return wide ? (uint16_t)(v | W65RD(W65_FN(next)(a)) << 8) : v;
}

static inline void W65_FN(store)(W65_CTX *c, int *n, uint32_t a, uint16_t v, bool wide) {
    W65WR(a, v);
    if (wide)
        W65WR(W65_FN(next)(a), v >> 8);
}

static inline void W65_FN(nz)(w65816_regs_t *r, uint16_t v, bool wide) {
    r->p &= (uint8_t)~(W65_N | W65_Z);
    if (!wide)
        v = (uint16_t)((v & 0xFF) << 8);
    if (!v)
        r->p |= W65_Z;
    if (v & 0x8000)
        r->p |= W65_N;
}

/* A by M's width: an 8-bit write keeps B. */
static inline void W65_FN(seta)(w65816_regs_t *r, uint16_t v) {
    bool wide = !(r->p & W65_M);
    r->a = wide ? v : (uint16_t)((r->a & 0xFF00) | (v & 0xFF));
    W65_FN(nz)(r, v, wide);
}

/* X or Y by X's width. */
static inline void W65_FN(setxy)(w65816_regs_t *r, uint16_t *reg, uint16_t v) {
    bool wide = !(r->p & W65_X);
    *reg = wide ? v : (uint16_t)(v & 0xFF);
    W65_FN(nz)(r, *reg, wide);
}

static inline void W65_FN(setp)(w65816_regs_t *r, uint8_t p) {
    if (r->e)
        p |= W65_M | W65_X;
    r->p = p;
    if (p & W65_X) {
        r->x &= 0xFF;
        r->y &= 0xFF;
    }
}

/* The direct page at D + off (bank 0). Emulation mode with D low = 0 wraps within the page (the 6502's modes). */
static inline uint32_t W65_FN(dp)(const w65816_regs_t *r, unsigned off) {
    if (r->e && !(r->d & 0xFF))
        return W65_B0 | r->d | (off & 0xFF);
    return W65_B0 | ((r->d + off) & 0xFFFF);
}

/* The direct-page operand byte, with the cycle D low != 0 costs. */
static inline uint8_t W65_FN(dpoff)(W65_CTX *c, int *n) {
    uint8_t o = W65_FN(fetch)(c, n);
    if (W65_REGS(c).d & 0xFF)
        W65IO();
    return o;
}

/* base + index in 24 bits; reads wait a cycle when a page is crossed or the index is 16 bits, writes always. */
static inline uint32_t W65_FN(indexed)(W65_CTX *c, int *n, uint32_t base, uint16_t idx, bool write) {
    uint32_t a = (base + idx) & 0xFFFFFF;
    if (write || !(W65_REGS(c).p & W65_X) || ((a ^ base) >> 8))
        W65IO();
    return a;
}

static inline uint32_t W65_FN(ptr24)(W65_CTX *c, int *n, uint32_t a) {
    uint32_t lo = W65RD(a), mid = W65RD(W65_FN(next)(a));
    return lo | mid << 8 | (uint32_t)W65RD(W65_FN(next)(W65_FN(next)(a))) << 16;
}

/* The effective address of a memory operand. `mode` is the group-1 opcodes' low five bits (01 (dp,X), 03 sr,S, 05 dp,
 * 07 [dp], 0D abs, 0F long, 11 (dp),Y, 12 (dp), 13 (sr,S),Y, 15 dp,X, 17 [dp],Y, 19 abs,Y, 1D abs,X, 1F long,X), and
 * 16 for dp,Y. */
static uint32_t W65_FN(ea)(W65_CTX *c, int *n, int mode, bool write) {
    w65816_regs_t *r = &W65_REGS(c);
    uint32_t dbr = (uint32_t)r->dbr << 16, a;
    uint8_t o;
    switch (mode) {
    case 0x01: { /* (dp,X) */
        o = W65_FN(dpoff)(c, n);
        W65IO();
        uint32_t lo = W65_FN(dp)(r, o + r->x);
        /* gilyon's README: emulation mode with D low != 0 reads the high byte at the low one + 1 within the page. */
        uint32_t hi = r->e && (r->d & 0xFF) ? ((lo & ~0xFFu) | ((lo + 1) & 0xFF)) : W65_FN(dp)(r, o + r->x + 1u);
        a = W65RD(lo);
        return dbr | a | (uint32_t)W65RD(hi) << 8;
    }
    case 0x03: /* sr,S */
        o = W65_FN(fetch)(c, n);
        W65IO();
        return W65_B0 | ((r->s + o) & 0xFFFF);
    case 0x05: /* dp */
        return W65_FN(dp)(r, W65_FN(dpoff)(c, n));
    case 0x07: /* [dp] */
        o = W65_FN(dpoff)(c, n);
        return W65_FN(ptr24)(c, n, W65_B0 | ((r->d + o) & 0xFFFF));
    case 0x0D: /* abs */
        return dbr | W65_FN(fetch16)(c, n);
    case 0x0F: /* long */
        a = W65_FN(fetch16)(c, n);
        return a | (uint32_t)W65_FN(fetch)(c, n) << 16;
    case 0x11: /* (dp),Y */
    case 0x12: /* (dp) */
        o = W65_FN(dpoff)(c, n);
        a = W65RD(W65_FN(dp)(r, o));
        a = dbr | a | (uint32_t)W65RD(W65_FN(dp)(r, o + 1u)) << 8;
        return mode == 0x12 ? a : W65_FN(indexed)(c, n, a, r->y, write);
    case 0x13: /* (sr,S),Y */
        o = W65_FN(fetch)(c, n);
        W65IO();
        a = W65_FN(load)(c, n, W65_B0 | ((r->s + o) & 0xFFFF), true);
        W65IO();
        return ((dbr | a) + r->y) & 0xFFFFFF;
    case 0x15: /* dp,X */
    case 0x16: /* dp,Y */
        o = W65_FN(dpoff)(c, n);
        W65IO();
        return W65_FN(dp)(r, o + (unsigned)(mode == 0x15 ? r->x : r->y));
    case 0x17: /* [dp],Y */
        o = W65_FN(dpoff)(c, n);
        return (W65_FN(ptr24)(c, n, W65_B0 | ((r->d + o) & 0xFFFF)) + r->y) & 0xFFFFFF;
    case 0x19: /* abs,Y */
    case 0x1D: /* abs,X */
        a = dbr | W65_FN(fetch16)(c, n);
        return W65_FN(indexed)(c, n, a, mode == 0x19 ? r->y : r->x, write);
    default: /* 0x1F long,X */
        a = W65_FN(fetch16)(c, n);
        a |= (uint32_t)W65_FN(fetch)(c, n) << 16;
        return (a + r->x) & 0xFFFFFF;
    }
}

/* Decimal mode (6502.org's decimal-mode tutorial, appendix A): ADC's result and carry by sequence 1 and V by
 * sequence 2; SBC's result by sequence 3. Returns the result with the carry in bit 8. */
static inline unsigned W65_FN(dadc8)(unsigned a, unsigned b, unsigned c, bool *v) {
    int al = (int)((a & 15) + (b & 15) + c);
    if (al >= 10)
        al = ((al + 6) & 15) + 0x10;
    int s = (int8_t)(a & 0xF0) + (int8_t)(b & 0xF0) + al;
    *v = s < -128 || s > 127;
    unsigned sum = (a & 0xF0) + (b & 0xF0) + (unsigned)al;
    return sum >= 0xA0 ? sum + 0x60 : sum;
}

static inline unsigned W65_FN(dsbc8)(unsigned a, unsigned b, unsigned c) {
    int al = (int)(a & 15) - (int)(b & 15) + (int)c - 1;
    if (al < 0)
        al = ((al - 6) & 15) - 0x10;
    int d = (int)(a & 0xF0) - (int)(b & 0xF0) + al;
    if (d < 0)
        d -= 0x60;
    return (unsigned)d & 0xFF;
}

/* ADC and SBC. 16-bit decimal works as two chained 8-bit steps (appendix C); SBC's C and V are binary's. */
static inline void W65_FN(addsub)(w65816_regs_t *r, uint16_t b, bool sub) {
    bool wide = !(r->p & W65_M);
    unsigned mask = wide ? 0xFFFF : 0xFF, top = wide ? 0x8000 : 0x80;
    unsigned a = r->a & mask, c = r->p & W65_C, nb = (sub ? ~b : b) & mask;
    unsigned s = a + nb + c, res = s & mask;
    bool carry = s > mask, v = (~(a ^ nb) & (a ^ s) & top) != 0;
    if ((r->p & W65_D) && !sub) {
        unsigned lo = W65_FN(dadc8)(a & 0xFF, nb & 0xFF, c, &v);
        res = lo & 0xFF;
        carry = lo > 0xFF;
        if (wide) {
            unsigned hi = W65_FN(dadc8)(a >> 8, nb >> 8, carry, &v);
            res |= (hi & 0xFF) << 8;
            carry = hi > 0xFF;
        }
    } else if (r->p & W65_D) {
        res = W65_FN(dsbc8)(a & 0xFF, b & 0xFF, c);
        if (wide) /* the high byte borrows as the low byte's binary subtraction did */
            res |= W65_FN(dsbc8)(a >> 8, (unsigned)b >> 8, ((a & 0xFF) + (nb & 0xFF) + c) > 0xFF) << 8;
    }
    r->p = (uint8_t)((r->p & ~(W65_C | W65_V)) | (carry ? W65_C : 0) | (v ? W65_V : 0));
    W65_FN(seta)(r, (uint16_t)res);
}

static inline void W65_FN(compare)(w65816_regs_t *r, uint16_t reg, uint16_t v, bool wide) {
    unsigned mask = wide ? 0xFFFF : 0xFF;
    r->p = (uint8_t)((r->p & ~W65_C) | ((reg & mask) >= (v & mask) ? W65_C : 0));
    W65_FN(nz)(r, (uint16_t)((reg - v) & mask), wide);
}

/* BIT: Z from A AND the operand; N and V from the operand's top bits, except with an immediate operand. */
static inline void W65_FN(bit)(w65816_regs_t *r, uint16_t v, bool imm) {
    bool wide = !(r->p & W65_M);
    uint16_t top = wide ? 0x8000 : 0x80;
    r->p &= (uint8_t)~W65_Z;
    if (!(r->a & v & (wide ? 0xFFFF : 0xFF)))
        r->p |= W65_Z;
    if (!imm)
        r->p = (uint8_t)((r->p & ~(W65_N | W65_V)) | (v & top ? W65_N : 0) | (v & (top >> 1) ? W65_V : 0));
}

/* kind: 0 ASL, 1 ROL, 2 LSR, 3 ROR, 4 DEC, 5 INC. */
static inline uint16_t W65_FN(shift)(w65816_regs_t *r, int kind, uint16_t v, bool wide) {
    unsigned mask = wide ? 0xFFFF : 0xFF, top = wide ? 0x8000 : 0x80, c = r->p & W65_C, x = v & mask;
    switch (kind) {
    case 0: c = (x & top) != 0; x <<= 1; break;
    case 1: { unsigned out = x & top; x = x << 1 | c; c = out != 0; } break;
    case 2: c = x & 1; x >>= 1; break;
    case 3: { unsigned out = x & 1; x = x >> 1 | (c ? top : 0); c = out; } break;
    case 4: x--; break;
    default: x++; break;
    }
    x &= mask;
    if (kind < 4)
        r->p = (uint8_t)((r->p & ~W65_C) | (c ? W65_C : 0));
    W65_FN(nz)(r, (uint16_t)x, wide);
    return (uint16_t)x;
}

/* Read-modify-write on memory; kind 6 is TSB, 7 TRB. Emulation mode writes the old value back where native mode
 * takes an internal cycle; 16 bits write the high byte first. */
static void W65_FN(rmw)(W65_CTX *c, int *n, uint32_t a, int kind) {
    w65816_regs_t *r = &W65_REGS(c);
    bool wide = !(r->p & W65_M);
    uint16_t v = W65_FN(load)(c, n, a, wide), res;
    if (r->e)
        W65WR(a, v);
    else
        W65IO();
    if (kind >= 6) {
        r->p = (uint8_t)((r->p & ~W65_Z) | (r->a & v & (wide ? 0xFFFF : 0xFF) ? 0 : W65_Z));
        res = kind == 6 ? (uint16_t)(v | r->a) : (uint16_t)(v & ~r->a);
    } else {
        res = W65_FN(shift)(r, kind, v, wide);
    }
    if (wide)
        W65WR(W65_FN(next)(a), res >> 8);
    W65WR(a, res);
}

/* The 6502's pushes and pulls wrap within page 1 in emulation mode (`old`); the 65816's own run S as 16 bits and
 * land back in page 1 at the end (stack_fix). */
static inline void W65_FN(push)(W65_CTX *c, int *n, uint8_t v, bool old) {
    w65816_regs_t *r = &W65_REGS(c);
    W65WR(W65_B0 | r->s, v);
    r->s = old && r->e ? (uint16_t)(0x100 | ((r->s - 1) & 0xFF)) : (uint16_t)(r->s - 1);
}

static inline uint8_t W65_FN(pull)(W65_CTX *c, int *n, bool old) {
    w65816_regs_t *r = &W65_REGS(c);
    r->s = old && r->e ? (uint16_t)(0x100 | ((r->s + 1) & 0xFF)) : (uint16_t)(r->s + 1);
    return W65RD(W65_B0 | r->s);
}

static inline void W65_FN(push16)(W65_CTX *c, int *n, uint16_t v, bool old) {
    W65_FN(push)(c, n, (uint8_t)(v >> 8), old);
    W65_FN(push)(c, n, (uint8_t)v, old);
}

static inline uint16_t W65_FN(pull16)(W65_CTX *c, int *n, bool old) {
    uint16_t lo = W65_FN(pull)(c, n, old);
    return (uint16_t)(lo | W65_FN(pull)(c, n, old) << 8);
}

static inline void W65_FN(stack_fix)(w65816_regs_t *r) {
    if (r->e)
        r->s = (uint16_t)(0x100 | (r->s & 0xFF));
}

/* LDX / LDY / CPX / CPY / BIT / LDA-style reads: the operand by `mode` (09 immediate), `wide` bits. */
static inline uint16_t W65_FN(operand)(W65_CTX *c, int *n, int mode, bool wide) {
    if (mode == 0x09)
        return wide ? W65_FN(fetch16)(c, n) : W65_FN(fetch)(c, n);
    return W65_FN(load)(c, n, W65_FN(ea)(c, n, mode, false), wide);
}

/* Interrupt entry by the vector's address in bank 0. BRK and COP (`brk`) have fetched their opcode and signature byte;
 * a hardware interrupt takes two internal cycles instead, and in emulation mode pushes P with bit 4 (B) clear. */
static void W65_FN(enter)(W65_CTX *c, int *n, uint16_t vector, bool brk) {
    w65816_regs_t *r = &W65_REGS(c);
    if (!brk) {
        W65IO();
        W65IO();
    }
    if (!r->e)
        W65_FN(push)(c, n, r->pbr, true);
    W65_FN(push16)(c, n, r->pc, true);
    W65_FN(push)(c, n, r->e && !brk ? (uint8_t)(r->p & ~0x10) : r->p, true);
    r->p = (uint8_t)((r->p | W65_I) & ~W65_D);
    r->pbr = 0;
    uint16_t to = W65_FN(load)(c, n, vector, true);
    r->pc = brk ? to : W65_VEC(c, vector, to);
}

/* A relative branch: one more cycle when taken, and one more in emulation mode when it lands in another page. */
static inline void W65_FN(branch)(W65_CTX *c, int *n, bool taken) {
    w65816_regs_t *r = &W65_REGS(c);
    int8_t off = (int8_t)W65_FN(fetch)(c, n);
    if (!taken)
        return;
    uint16_t to = (uint16_t)(r->pc + off);
    W65IO();
    if (r->e && ((to ^ r->pc) & 0xFF00))
        W65IO();
    r->pc = to;
}

/* A 16-bit pointer in the program bank (JMP / JSR (abs,X)). */
static inline uint16_t W65_FN(pbr16)(W65_CTX *c, int *n, uint16_t a) {
    uint32_t bank = (uint32_t)W65_REGS(c).pbr << 16;
    uint16_t lo = W65RD(bank | a);
    return (uint16_t)(lo | W65RD(bank | (uint16_t)(a + 1)) << 8);
}

static void W65_FN(exec)(W65_CTX *c, int *n, uint8_t op) {
    w65816_regs_t *r = &W65_REGS(c);
    bool m16 = !(r->p & W65_M), x16 = !(r->p & W65_X);

    /* Group 1 (ORA AND EOR ADC STA LDA CMP SBC): the mode in the low five bits, the operation in the top three. */
    if (((0xA2AEA2AAu >> (op & 0x1F)) & 1) && op != 0x89) {
        int g = op >> 5;
        if (g == 4) {
            W65_FN(store)(c, n, W65_FN(ea)(c, n, op & 0x1F, true), r->a, m16);
            return;
        }
        uint16_t v = W65_FN(operand)(c, n, op & 0x1F, m16);
        switch (g) {
        case 0: W65_FN(seta)(r, r->a | v); break;
        case 1: W65_FN(seta)(r, r->a & v); break;
        case 2: W65_FN(seta)(r, r->a ^ v); break;
        case 3: W65_FN(addsub)(r, v, false); break;
        case 5: W65_FN(seta)(r, v); break;
        case 6: W65_FN(compare)(r, r->a, v, m16); break;
        default: W65_FN(addsub)(r, v, true); break;
        }
        return;
    }

    /* ASL ROL LSR ROR DEC INC on memory: dp, dp,X, abs, abs,X (low five bits 06 16 0E 1E). */
    if ((op & 7) == 6 && (op & 0xC0) != 0x80) {
        W65_FN(rmw)(c, n, W65_FN(ea)(c, n, (op & 0x1F) - 1, true), op < 0x80 ? op >> 5 : (op >> 5) - 2);
        return;
    }

    switch (op) {
    /* On A. */
    case 0x0A: case 0x2A: case 0x4A: case 0x6A: case 0x1A: case 0x3A: { /* ASL ROL LSR ROR INC DEC */
        int kind = op == 0x1A ? 5 : op == 0x3A ? 4 : op >> 5;
        W65IO();
        r->a = m16 ? W65_FN(shift)(r, kind, r->a, true)
                   : (uint16_t)((r->a & 0xFF00) | W65_FN(shift)(r, kind, r->a, false));
    } break;
    case 0x04: W65_FN(rmw)(c, n, W65_FN(ea)(c, n, 0x05, true), 6); break; /* TSB */
    case 0x0C: W65_FN(rmw)(c, n, W65_FN(ea)(c, n, 0x0D, true), 6); break;
    case 0x14: W65_FN(rmw)(c, n, W65_FN(ea)(c, n, 0x05, true), 7); break; /* TRB */
    case 0x1C: W65_FN(rmw)(c, n, W65_FN(ea)(c, n, 0x0D, true), 7); break;

    case 0x89: W65_FN(bit)(r, W65_FN(operand)(c, n, 0x09, m16), true); break;
    case 0x24: W65_FN(bit)(r, W65_FN(operand)(c, n, 0x05, m16), false); break;
    case 0x34: W65_FN(bit)(r, W65_FN(operand)(c, n, 0x15, m16), false); break;
    case 0x2C: W65_FN(bit)(r, W65_FN(operand)(c, n, 0x0D, m16), false); break;
    case 0x3C: W65_FN(bit)(r, W65_FN(operand)(c, n, 0x1D, m16), false); break;

    case 0xA2: W65_FN(setxy)(r, &r->x, W65_FN(operand)(c, n, 0x09, x16)); break; /* LDX */
    case 0xA6: W65_FN(setxy)(r, &r->x, W65_FN(operand)(c, n, 0x05, x16)); break;
    case 0xB6: W65_FN(setxy)(r, &r->x, W65_FN(operand)(c, n, 0x16, x16)); break;
    case 0xAE: W65_FN(setxy)(r, &r->x, W65_FN(operand)(c, n, 0x0D, x16)); break;
    case 0xBE: W65_FN(setxy)(r, &r->x, W65_FN(operand)(c, n, 0x19, x16)); break;
    case 0xA0: W65_FN(setxy)(r, &r->y, W65_FN(operand)(c, n, 0x09, x16)); break; /* LDY */
    case 0xA4: W65_FN(setxy)(r, &r->y, W65_FN(operand)(c, n, 0x05, x16)); break;
    case 0xB4: W65_FN(setxy)(r, &r->y, W65_FN(operand)(c, n, 0x15, x16)); break;
    case 0xAC: W65_FN(setxy)(r, &r->y, W65_FN(operand)(c, n, 0x0D, x16)); break;
    case 0xBC: W65_FN(setxy)(r, &r->y, W65_FN(operand)(c, n, 0x1D, x16)); break;

    case 0x86: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x05, true), r->x, x16); break; /* STX */
    case 0x96: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x16, true), r->x, x16); break;
    case 0x8E: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x0D, true), r->x, x16); break;
    case 0x84: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x05, true), r->y, x16); break; /* STY */
    case 0x94: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x15, true), r->y, x16); break;
    case 0x8C: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x0D, true), r->y, x16); break;
    case 0x64: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x05, true), 0, m16); break; /* STZ */
    case 0x74: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x15, true), 0, m16); break;
    case 0x9C: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x0D, true), 0, m16); break;
    case 0x9E: W65_FN(store)(c, n, W65_FN(ea)(c, n, 0x1D, true), 0, m16); break;

    case 0xE0: W65_FN(compare)(r, r->x, W65_FN(operand)(c, n, 0x09, x16), x16); break; /* CPX */
    case 0xE4: W65_FN(compare)(r, r->x, W65_FN(operand)(c, n, 0x05, x16), x16); break;
    case 0xEC: W65_FN(compare)(r, r->x, W65_FN(operand)(c, n, 0x0D, x16), x16); break;
    case 0xC0: W65_FN(compare)(r, r->y, W65_FN(operand)(c, n, 0x09, x16), x16); break; /* CPY */
    case 0xC4: W65_FN(compare)(r, r->y, W65_FN(operand)(c, n, 0x05, x16), x16); break;
    case 0xCC: W65_FN(compare)(r, r->y, W65_FN(operand)(c, n, 0x0D, x16), x16); break;

    case 0xE8: W65IO(); W65_FN(setxy)(r, &r->x, (uint16_t)(r->x + 1)); break; /* INX */
    case 0xC8: W65IO(); W65_FN(setxy)(r, &r->y, (uint16_t)(r->y + 1)); break; /* INY */
    case 0xCA: W65IO(); W65_FN(setxy)(r, &r->x, (uint16_t)(r->x - 1)); break; /* DEX */
    case 0x88: W65IO(); W65_FN(setxy)(r, &r->y, (uint16_t)(r->y - 1)); break; /* DEY */

    /* Transfers. */
    case 0xAA: W65IO(); W65_FN(setxy)(r, &r->x, r->a); break; /* TAX */
    case 0xA8: W65IO(); W65_FN(setxy)(r, &r->y, r->a); break; /* TAY */
    case 0xBA: W65IO(); W65_FN(setxy)(r, &r->x, r->s); break; /* TSX */
    case 0x9B: W65IO(); W65_FN(setxy)(r, &r->y, r->x); break; /* TXY */
    case 0xBB: W65IO(); W65_FN(setxy)(r, &r->x, r->y); break; /* TYX */
    case 0x8A: W65IO(); W65_FN(seta)(r, r->x); break;         /* TXA */
    case 0x98: W65IO(); W65_FN(seta)(r, r->y); break;         /* TYA */
    case 0x9A: /* TXS */
        W65IO();
        r->s = r->e ? (uint16_t)(0x100 | (r->x & 0xFF)) : r->x;
        break;
    case 0x1B: /* TCS */
        W65IO();
        r->s = r->e ? (uint16_t)(0x100 | (r->a & 0xFF)) : r->a;
        break;
    case 0x3B: W65IO(); r->a = r->s; W65_FN(nz)(r, r->a, true); break; /* TSC */
    case 0x5B: W65IO(); r->d = r->a; W65_FN(nz)(r, r->d, true); break; /* TCD */
    case 0x7B: W65IO(); r->a = r->d; W65_FN(nz)(r, r->a, true); break; /* TDC */
    case 0xEB: /* XBA */
        W65IO();
        W65IO();
        r->a = (uint16_t)(r->a >> 8 | r->a << 8);
        W65_FN(nz)(r, r->a, false);
        break;

    /* Flags. */
    case 0x18: W65IO(); r->p &= (uint8_t)~W65_C; break;
    case 0x38: W65IO(); r->p |= W65_C; break;
    case 0x58: W65IO(); r->p &= (uint8_t)~W65_I; break;
    case 0x78: W65IO(); r->p |= W65_I; break;
    case 0xD8: W65IO(); r->p &= (uint8_t)~W65_D; break;
    case 0xF8: W65IO(); r->p |= W65_D; break;
    case 0xB8: W65IO(); r->p &= (uint8_t)~W65_V; break;
    case 0xC2: { uint8_t v = W65_FN(fetch)(c, n); W65IO(); W65_FN(setp)(r, (uint8_t)(r->p & ~v)); } break; /* REP */
    case 0xE2: { uint8_t v = W65_FN(fetch)(c, n); W65IO(); W65_FN(setp)(r, (uint8_t)(r->p | v)); } break;  /* SEP */
    case 0xEA: W65IO(); break;                  /* NOP */
    case 0x42: W65_FN(fetch)(c, n); break;      /* WDM: a second byte, nothing else */

    /* Pushes and pulls. */
    case 0x48: /* PHA */
        W65IO();
        if (m16)
            W65_FN(push16)(c, n, r->a, true);
        else
            W65_FN(push)(c, n, (uint8_t)r->a, true);
        break;
    case 0xDA: case 0x5A: { /* PHX PHY */
        uint16_t v = op == 0xDA ? r->x : r->y;
        W65IO();
        if (x16)
            W65_FN(push16)(c, n, v, true);
        else
            W65_FN(push)(c, n, (uint8_t)v, true);
    } break;
    case 0x08: W65IO(); W65_FN(push)(c, n, r->p, true); break;   /* PHP */
    case 0x8B: W65IO(); W65_FN(push)(c, n, r->dbr, true); break; /* PHB */
    case 0x4B: W65IO(); W65_FN(push)(c, n, r->pbr, true); break; /* PHK */
    case 0x0B: W65IO(); W65_FN(push16)(c, n, r->d, false); W65_FN(stack_fix)(r); break; /* PHD */
    case 0x68: /* PLA */
        W65IO();
        W65IO();
        W65_FN(seta)(r, m16 ? W65_FN(pull16)(c, n, true) : W65_FN(pull)(c, n, true));
        break;
    case 0xFA: case 0x7A: /* PLX PLY */
        W65IO();
        W65IO();
        W65_FN(setxy)(r, op == 0xFA ? &r->x : &r->y, x16 ? W65_FN(pull16)(c, n, true) : W65_FN(pull)(c, n, true));
        break;
    case 0x28: W65IO(); W65IO(); W65_FN(setp)(r, W65_FN(pull)(c, n, true)); break; /* PLP */
    case 0xAB: /* PLB (at S = $1FF in emulation mode it reads $200: gilyon's README) */
        W65IO();
        W65IO();
        r->dbr = W65_FN(pull)(c, n, false);
        W65_FN(stack_fix)(r);
        W65_FN(nz)(r, r->dbr, false);
        break;
    case 0x2B: /* PLD */
        W65IO();
        W65IO();
        r->d = W65_FN(pull16)(c, n, false);
        W65_FN(stack_fix)(r);
        W65_FN(nz)(r, r->d, true);
        break;
    case 0xF4: W65_FN(push16)(c, n, W65_FN(fetch16)(c, n), false); W65_FN(stack_fix)(r); break; /* PEA */
    case 0xD4: { /* PEI (dp): the 65816's own mode, no page wrap */
        uint8_t o = W65_FN(dpoff)(c, n);
        W65_FN(push16)(c, n, W65_FN(load)(c, n, W65_B0 | ((r->d + o) & 0xFFFF), true), false);
        W65_FN(stack_fix)(r);
    } break;
    case 0x62: { /* PER */
        uint16_t v = W65_FN(fetch16)(c, n);
        W65IO();
        W65_FN(push16)(c, n, (uint16_t)(v + r->pc), false);
        W65_FN(stack_fix)(r);
    } break;

    /* Branches: N V C Z by the top two bits, taken when the flag equals bit 5. */
    case 0x10: case 0x30: case 0x50: case 0x70: case 0x90: case 0xB0: case 0xD0: case 0xF0: {
        static const uint8_t flag[4] = {W65_N, W65_V, W65_C, W65_Z};
        W65_FN(branch)(c, n, !(r->p & flag[op >> 6]) == !(op & 0x20));
    } break;
    case 0x80: W65_FN(branch)(c, n, true); break; /* BRA */
    case 0x82: { uint16_t off = W65_FN(fetch16)(c, n); W65IO(); r->pc = (uint16_t)(r->pc + off); } break; /* BRL */

    /* Jumps, calls and returns. The 6502's (JSR RTS RTI BRK) wrap S in page 1 in emulation mode. */
    case 0x4C: r->pc = W65_FN(fetch16)(c, n); break; /* JMP abs */
    case 0x5C: { /* JML long */
        uint16_t a = W65_FN(fetch16)(c, n);
        r->pbr = W65_FN(fetch)(c, n);
        r->pc = a;
    } break;
    case 0x6C: r->pc = W65_FN(load)(c, n, W65_B0 | W65_FN(fetch16)(c, n), true); break; /* JMP (abs): bank 0 */
    case 0x7C: { /* JMP (abs,X) */
        uint16_t a = W65_FN(fetch16)(c, n);
        W65IO();
        r->pc = W65_FN(pbr16)(c, n, (uint16_t)(a + r->x));
    } break;
    case 0xDC: { /* JML [abs]: bank 0 */
        uint32_t a = W65_FN(ptr24)(c, n, W65_B0 | W65_FN(fetch16)(c, n));
        r->pc = (uint16_t)a;
        r->pbr = (uint8_t)(a >> 16);
    } break;
    case 0x20: { /* JSR abs: pushes the address of its last byte */
        uint16_t a = W65_FN(fetch16)(c, n);
        W65IO();
        W65_FN(push16)(c, n, (uint16_t)(r->pc - 1), true);
        r->pc = a;
    } break;
    case 0xFC: { /* JSR (abs,X): pushes between its operand bytes */
        uint16_t lo = W65_FN(fetch)(c, n);
        W65_FN(push16)(c, n, r->pc, false);
        uint16_t a = (uint16_t)(lo | W65_FN(fetch)(c, n) << 8);
        W65IO();
        r->pc = W65_FN(pbr16)(c, n, (uint16_t)(a + r->x));
        W65_FN(stack_fix)(r);
    } break;
    case 0x22: { /* JSL */
        uint16_t a = W65_FN(fetch16)(c, n);
        W65_FN(push)(c, n, r->pbr, false);
        W65IO();
        uint8_t bank = W65_FN(fetch)(c, n);
        W65_FN(push16)(c, n, (uint16_t)(r->pc - 1), false);
        W65_FN(stack_fix)(r);
        r->pc = a;
        r->pbr = bank;
    } break;
    case 0x60: /* RTS */
        W65IO();
        W65IO();
        r->pc = (uint16_t)(W65_FN(pull16)(c, n, true) + 1);
        W65IO();
        break;
    case 0x6B: /* RTL */
        W65IO();
        W65IO();
        r->pc = (uint16_t)(W65_FN(pull16)(c, n, false) + 1);
        r->pbr = W65_FN(pull)(c, n, false);
        W65_FN(stack_fix)(r);
        break;
    case 0x40: /* RTI: native mode also pulls PBR */
        W65IO();
        W65IO();
        W65_FN(setp)(r, W65_FN(pull)(c, n, true));
        r->pc = W65_FN(pull16)(c, n, true);
        if (!r->e)
            r->pbr = W65_FN(pull)(c, n, true);
        break;
    case 0x00: W65_FN(fetch)(c, n); W65_FN(enter)(c, n, r->e ? 0xFFFE : 0xFFE6, true); break; /* BRK */
    case 0x02: W65_FN(fetch)(c, n); W65_FN(enter)(c, n, r->e ? 0xFFF4 : 0xFFE4, true); break; /* COP */

    case 0xFB: { /* XCE: to emulation mode sets M and X and puts S in page 1 */
        bool carry = r->p & W65_C;
        W65IO();
        r->p = (uint8_t)((r->p & ~W65_C) | (r->e ? W65_C : 0));
        r->e = carry;
        W65_FN(setp)(r, r->p);
        W65_FN(stack_fix)(r);
    } break;
    case 0xCB: W65IO(); W65IO(); r->wai = true; break; /* WAI */
    case 0xDB: W65IO(); W65IO(); r->stp = true; break; /* STP */

    case 0x44: case 0x54: { /* MVP MVN: one byte a step; PC stays on the instruction until A passes 0 */
        uint8_t dst = W65_FN(fetch)(c, n), src = W65_FN(fetch)(c, n);
        r->dbr = dst;
        W65WR((uint32_t)dst << 16 | r->y, W65RD((uint32_t)src << 16 | r->x));
        W65IO();
        W65IO();
        uint16_t d = op == 0x54 ? 1 : 0xFFFF;
        r->x = (uint16_t)(r->x + d);
        r->y = (uint16_t)(r->y + d);
        if (!x16) {
            r->x &= 0xFF;
            r->y &= 0xFF;
        }
        if (r->a-- != 0)
            r->pc = (uint16_t)(r->pc - 3);
    } break;
    }
}

static int W65_FN(step)(W65_CTX *c) {
    w65816_regs_t *r = &W65_REGS(c);
    int cycles = 0, *n = &cycles;
    if (r->stp)
        return 0;
    if (r->wai) {
        if (!r->nmi_edge && !r->irq_line) {
            W65_POLL(c);
            return 0;
        }
        r->wai = false; /* an IRQ with I set wakes without entry */
    }
    bool delayed = r->irq_delayed;
    r->irq_delayed = false;
    if (r->nmi_edge) {
        r->nmi_edge = false;
        W65_FN(enter)(c, n, r->e ? 0xFFFA : 0xFFEA, false);
    } else if (r->irq_line && !(r->p & W65_I) && !delayed) {
        W65_FN(enter)(c, n, r->e ? 0xFFFE : 0xFFEE, false);
    } else {
        bool masked = r->p & W65_I;
        uint8_t op = W65_FN(fetch)(c, n);
        W65_FN(exec)(c, n, op);
        /* CLI, REP and PLP that clear I let an IRQ in only after the next instruction. */
        r->irq_delayed = masked && !(r->p & W65_I) && (op == 0x58 || op == 0xC2 || op == 0x28);
    }
    W65_POLL(c);
    return cycles;
}

static void W65_FN(reset)(W65_CTX *c) {
    w65816_regs_t *r = &W65_REGS(c);
    int cycles = 0, *n = &cycles;
    r->e = true;
    r->p = (uint8_t)((r->p & ~W65_D) | W65_M | W65_X | W65_I);
    r->x &= 0xFF;
    r->y &= 0xFF;
    r->s = (uint16_t)(0x100 | (r->s & 0xFF));
    r->d = 0;
    r->pbr = r->dbr = 0;
    r->wai = r->stp = false;
    uint16_t to = W65_FN(load)(c, n, 0x00FFFC, true);
    r->pc = W65_VEC(c, 0xFFFC, to);
}

#undef W65_VEC
#undef W65_B0
#undef W65RD
#undef W65WR
#undef W65IO
