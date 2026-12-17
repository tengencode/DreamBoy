#include <stdbool.h>
#include <string.h>

#include "test.h"
#include "w65816_flat.h"

/* The 65816's data opcodes (plan 21a Task 2), checked against the WDC 65C816 data sheet, gilyon's snes-tests README
 * and 6502.org's decimal-mode tutorial (appendices A and C). */

enum { NVZC = W65_N | W65_V | W65_Z | W65_C };

/* A machine in native mode (or emulation mode, where M and X are forced on) at $00:8000 with S = $01F0. */
static w65flat_t *mk(bool e, uint8_t p) {
    w65flat_t *m = w65flat_create();
    m->r.e = e;
    m->r.p = e ? (uint8_t)(p | W65_M | W65_X) : p;
    m->r.s = 0x01F0;
    m->r.pc = 0x8000;
    return m;
}

static void put(w65flat_t *m, uint32_t addr, const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        m->mem[(addr + i) & 0xFFFFFF] = b[i];
}

/* The program at PBR:PC. */
#define PROG(m, ...)                                                          \
    do {                                                                      \
        static const uint8_t prog_[] = {__VA_ARGS__};                         \
        put((m), ((uint32_t)(m)->r.pbr << 16) | (m)->r.pc, prog_, sizeof prog_); \
    } while (0)

static void put16(w65flat_t *m, uint32_t addr, uint16_t v) {
    m->mem[addr & 0xFFFFFF] = (uint8_t)v;
    m->mem[(addr + 1) & 0xFFFFFF] = (uint8_t)(v >> 8);
}

/* Every group-1 addressing mode (ORA AND EOR ADC STA LDA CMP SBC share them), by the opcode's low five bits. */
typedef struct {
    uint8_t low5, ops[3], nops;
    uint32_t at;              /* where the data is */
    uint8_t cyc_load, cyc_st; /* 8-bit M, 8-bit index, D low = 0, no page crossed */
} mode_case_t;

static const mode_case_t modes[] = {
    {0x01, {0x40}, 1, 0x7E1234, 6, 6},             /* (dp,X): pointer at D + $40 + X = $0350 */
    {0x03, {0x05}, 1, 0x0001F5, 4, 4},             /* sr,S */
    {0x05, {0x40}, 1, 0x000340, 3, 3},             /* dp */
    {0x07, {0x40}, 1, 0x059000, 6, 6},             /* [dp]: pointer at $0340 */
    {0x0D, {0x34, 0x12}, 2, 0x7E1234, 4, 4},       /* abs */
    {0x0F, {0x56, 0x34, 0x12}, 3, 0x123456, 5, 5}, /* long */
    {0x11, {0x40}, 1, 0x7E9020, 5, 6},             /* (dp),Y */
    {0x12, {0x40}, 1, 0x7E9000, 5, 5},             /* (dp) */
    {0x13, {0x05}, 1, 0x7E9020, 7, 7},             /* (sr,S),Y: pointer at S + 5 */
    {0x15, {0x40}, 1, 0x000350, 4, 4},             /* dp,X */
    {0x17, {0x40}, 1, 0x059020, 6, 6},             /* [dp],Y */
    {0x19, {0x34, 0x12}, 2, 0x7E1254, 4, 5},       /* abs,Y */
    {0x1D, {0x34, 0x12}, 2, 0x7E1244, 4, 5},       /* abs,X */
    {0x1F, {0x56, 0x34, 0x12}, 3, 0x123466, 5, 5}, /* long,X */
};

static w65flat_t *mode_machine(const mode_case_t *c, uint8_t op, bool m16) {
    w65flat_t *m = mk(false, (uint8_t)(W65_X | (m16 ? 0 : W65_M)));
    m->r.d = 0x0300;
    m->r.dbr = 0x7E;
    m->r.x = 0x10;
    m->r.y = 0x20;
    put16(m, 0x000350, 0x1234); /* (dp,X) */
    put(m, 0x000340, (const uint8_t[]){0x00, 0x90, 0x05}, 3);
    put16(m, 0x0001F5, 0x9000); /* (sr,S),Y */
    m->mem[0x8000] = op;
    put(m, 0x8001, c->ops, c->nops);
    return m;
}

TEST(snes_w65_loads_stores) {
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++) {
        const mode_case_t *c = &modes[i];
        for (int m16 = 0; m16 < 2; m16++) {
            /* LDA */
            w65flat_t *m = mode_machine(c, (uint8_t)(0xA0 | c->low5), m16);
            put16(m, c->at, 0x5AA5);
            m->r.a = 0x1100;
            int cyc = w65flat_step(m);
            if (m->r.a != (m16 ? 0x5AA5 : 0x11A5) || cyc != c->cyc_load + m16)
                fprintf(stderr, "  LDA mode %02X m16=%d: A=%04X cycles %d\n", c->low5, m16, m->r.a, cyc);
            CHECK_EQ(m->r.a, m16 ? 0x5AA5 : 0x11A5);
            CHECK_EQ(cyc, c->cyc_load + m16);
            CHECK_EQ(m->r.p & W65_N, m16 ? 0 : W65_N);
            CHECK_EQ(m->r.pc, 0x8001 + c->nops);
            w65flat_destroy(m);
            /* STA */
            m = mode_machine(c, (uint8_t)(0x80 | c->low5), m16);
            uint8_t after = m->mem[(c->at + 1) & 0xFFFFFF];
            m->r.a = 0xBEEF;
            cyc = w65flat_step(m);
            if (m->mem[c->at] != 0xEF || cyc != c->cyc_st + m16)
                fprintf(stderr, "  STA mode %02X m16=%d: %02X cycles %d\n", c->low5, m16, m->mem[c->at], cyc);
            CHECK_EQ(m->mem[c->at], 0xEF);
            CHECK_EQ(m->mem[(c->at + 1) & 0xFFFFFF], m16 ? 0xBE : after);
            CHECK_EQ(cyc, c->cyc_st + m16);
            w65flat_destroy(m);
        }
    }

    /* Immediate: 8 and 16 bits. */
    w65flat_t *m = mk(false, W65_M | W65_X);
    m->r.a = 0x1234;
    PROG(m, 0xA9, 0x80);
    CHECK_EQ(w65flat_step(m), 2);
    CHECK_EQ(m->r.a, 0x1280);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_N);
    m->r.p = 0;
    PROG(m, 0xA9, 0x00, 0x00);
    CHECK_EQ(w65flat_step(m), 3);
    CHECK_EQ(m->r.a, 0);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_Z);
    CHECK_EQ(m->r.pc, 0x8005);

    /* abs,X runs into the next bank; a page crossed costs one cycle more, as does a 16-bit index. */
    m->r.pc = 0x8000;
    m->r.p = W65_M;
    m->r.dbr = 0x7E;
    m->r.x = 0x0020;
    m->mem[0x7F0010] = 0x77;
    PROG(m, 0xBD, 0xF0, 0xFF);
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.a & 0xFF, 0x77);
    m->r.pc = 0x8000;
    m->r.p = W65_M | W65_X;
    m->r.x = 0x20;
    PROG(m, 0xBD, 0xF0, 0x00); /* $7E00F0 + $20: page crossed */
    m->mem[0x7E0110] = 0x66;
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.a & 0xFF, 0x66);
    m->r.pc = 0x8000;
    PROG(m, 0xBD, 0x00, 0x01); /* $7E0100 + $20: same page */
    m->mem[0x7E0120] = 0x55;
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.a & 0xFF, 0x55);

    /* A 16-bit read at abs $FFFF takes its high byte from the next bank. */
    m->r.pc = 0x8000;
    m->r.p = 0;
    m->mem[0x7EFFFF] = 0x34;
    m->mem[0x7F0000] = 0x12;
    PROG(m, 0xAD, 0xFF, 0xFF);
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.a, 0x1234);

    /* long,X wraps at $FFFFFF. */
    m->r.pc = 0x8000;
    m->r.x = 0x20;
    put16(m, 0x000010, 0xCAFE);
    PROG(m, 0xBF, 0xF0, 0xFF, 0xFF);
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.a, 0xCAFE);

    /* A 16-bit direct-page read at D = $FFFF wraps in bank 0; D low != 0 costs one cycle. */
    m->r.pc = 0x8000;
    m->r.d = 0xFFFF;
    m->mem[0x00FFFF] = 0xEF;
    m->mem[0x000000] = 0xBE;
    m->mem[0x010000] = 0x11;
    PROG(m, 0xA5, 0x00);
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.a, 0xBEEF);
    w65flat_destroy(m);

    /* LDX / LDY / STX / STY / STZ. */
    m = mk(false, W65_M);
    m->r.dbr = 0x7E;
    PROG(m, 0xA2, 0x34, 0x12);
    CHECK_EQ(w65flat_step(m), 3);
    CHECK_EQ(m->r.x, 0x1234);
    m->r.pc = 0x8000;
    m->r.y = 0x0010;
    put16(m, 0x7E2010, 0x8001);
    PROG(m, 0xBE, 0x00, 0x20); /* LDX abs,Y, 16-bit index: 4 + 1 + 1 */
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.x, 0x8001);
    CHECK_EQ(m->r.p & W65_N, W65_N);
    m->r.pc = 0x8000;
    m->r.x = 0x0002;
    put16(m, 0x7E2002, 0x0000);
    PROG(m, 0xBC, 0x00, 0x20); /* LDY abs,X */
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.y, 0);
    CHECK_EQ(m->r.p & W65_Z, W65_Z);
    m->r.pc = 0x8000;
    m->r.x = 0xABCD;
    PROG(m, 0x8E, 0x00, 0x30); /* STX abs */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->mem[0x7E3000], 0xCD);
    CHECK_EQ(m->mem[0x7E3001], 0xAB);
    m->r.pc = 0x8000;
    m->r.y = 0x1357;
    m->r.x = 0x0001;
    PROG(m, 0x94, 0x10); /* STY dp,X */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->mem[0x000011], 0x57);
    CHECK_EQ(m->mem[0x000012], 0x13);
    m->r.pc = 0x8000;
    m->r.y = 0x0003;
    m->r.x = 0x2468;
    PROG(m, 0x96, 0x20); /* STX dp,Y */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->mem[0x000023], 0x68);
    m->r.pc = 0x8000;
    m->r.p = 0;
    put16(m, 0x7E3000, 0xFFFF);
    PROG(m, 0x9C, 0x00, 0x30); /* STZ abs, 16 bits */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->mem[0x7E3000], 0);
    CHECK_EQ(m->mem[0x7E3001], 0);
    m->r.pc = 0x8000;
    m->r.p = W65_M | W65_X;
    m->r.x = 0x01;
    m->mem[0x7E3001] = 0xFF;
    m->mem[0x7E3002] = 0xFF;
    PROG(m, 0x9E, 0x00, 0x30); /* STZ abs,X, 8 bits */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->mem[0x7E3001], 0);
    CHECK_EQ(m->mem[0x7E3002], 0xFF);
    w65flat_destroy(m);
}

/* Runs `op #imm` once in native mode at $00:8000 with the given A and P. */
static void imm_op(w65flat_t *m, uint8_t op, uint16_t a, uint8_t p, uint16_t imm) {
    m->r.e = false;
    m->r.p = p;
    m->r.a = a;
    m->r.pc = 0x8000;
    m->r.pbr = 0;
    m->mem[0x8000] = op;
    put16(m, 0x8001, imm);
    w65flat_step(m);
}

typedef struct {
    uint8_t op; /* 0x69 ADC # or 0xE9 SBC # */
    bool m16, c;
    uint16_t a, b, result;
    uint8_t flags; /* N V Z C after */
} alu_case_t;

static void run_alu(const alu_case_t *cases, size_t n, uint8_t d_flag) {
    w65flat_t *m = w65flat_create();
    for (size_t i = 0; i < n; i++) {
        const alu_case_t *k = &cases[i];
        uint16_t a = k->m16 ? k->a : (uint16_t)(0x1200 | k->a); /* an 8-bit op keeps the high byte */
        /* N, V and Z start set: the instruction must write all four. */
        uint8_t p = (uint8_t)(W65_X | d_flag | (k->m16 ? 0 : W65_M) | (k->c ? W65_C : 0) | W65_N | W65_V | W65_Z);
        imm_op(m, k->op, a, p, k->b);
        uint16_t want = k->m16 ? k->result : (uint16_t)(0x1200 | k->result);
        if (m->r.a != want || (m->r.p & NVZC) != k->flags)
            fprintf(stderr, "  case %zu: %s %04X %04X c=%d: got %04X p=%02X, want %04X flags %02X\n", i,
                    k->op == 0x69 ? "ADC" : "SBC", k->a, k->b, k->c, m->r.a, m->r.p & NVZC, want, k->flags);
        CHECK_EQ(m->r.a, want);
        CHECK_EQ(m->r.p & NVZC, k->flags);
        CHECK_EQ(m->r.p & (W65_D | W65_X), d_flag | W65_X);
    }
    w65flat_destroy(m);
}

TEST(snes_w65_adc_sbc_binary) {
    static const alu_case_t cases[] = {
        {0x69, false, false, 0x7F, 0x01, 0x80, W65_N | W65_V},
        {0x69, false, false, 0xFF, 0x01, 0x00, W65_Z | W65_C},
        {0x69, false, false, 0x80, 0xFF, 0x7F, W65_V | W65_C},
        {0x69, false, true, 0x00, 0x00, 0x01, 0},
        {0x69, true, false, 0x7FFF, 0x0001, 0x8000, W65_N | W65_V},
        {0x69, true, true, 0xFFFF, 0x0001, 0x0001, W65_C},
        {0x69, true, false, 0x8000, 0x8000, 0x0000, W65_V | W65_Z | W65_C},
        {0xE9, false, true, 0x00, 0x01, 0xFF, W65_N},
        {0xE9, false, true, 0x80, 0x01, 0x7F, W65_V | W65_C},
        {0xE9, false, true, 0x50, 0xB0, 0xA0, W65_N | W65_V},
        {0xE9, false, false, 0x05, 0x05, 0xFF, W65_N},
        {0xE9, true, true, 0x8000, 0x0001, 0x7FFF, W65_V | W65_C},
        {0xE9, true, true, 0x0000, 0x0000, 0x0000, W65_Z | W65_C},
    };
    run_alu(cases, sizeof cases / sizeof cases[0], 0);
}

/* 6502.org's decimal-mode tutorial: the 65816 takes A and C of ADC from its sequence 1 and V from sequence 2, A of
 * SBC from sequence 3 with C and V as in binary, N and Z from the result; 16 bits work as two chained 8-bit steps
 * (appendix C), Z from all 16 bits. Invalid digits included. */
TEST(snes_w65_decimal) {
    static const alu_case_t cases[] = {
        {0x69, false, false, 0x15, 0x27, 0x42, 0},
        {0x69, false, false, 0x99, 0x01, 0x00, W65_Z | W65_C},
        {0x69, false, false, 0x50, 0x50, 0x00, W65_V | W65_Z | W65_C},
        {0x69, false, true, 0x79, 0x00, 0x80, W65_N | W65_V},
        {0x69, false, false, 0x0F, 0x00, 0x15, 0},
        {0x69, false, true, 0xFF, 0xFF, 0x55, W65_C},
        {0x69, false, false, 0xA0, 0x00, 0x00, W65_Z | W65_C},
        {0xE9, false, true, 0x42, 0x15, 0x27, W65_C},
        {0xE9, false, true, 0x00, 0x01, 0x99, W65_N},
        {0xE9, false, false, 0x10, 0x00, 0x09, W65_C},
        {0xE9, false, true, 0x0A, 0x00, 0x0A, W65_C},
        {0xE9, false, true, 0x00, 0x0F, 0x9B, W65_N},
        {0xE9, false, true, 0x80, 0x01, 0x79, W65_V | W65_C},
        {0x69, true, false, 0x1999, 0x0001, 0x2000, 0},
        {0x69, true, false, 0x9999, 0x0001, 0x0000, W65_Z | W65_C},
        {0x69, true, false, 0x4999, 0x3001, 0x8000, W65_N | W65_V},
        {0x69, true, false, 0x0050, 0x0050, 0x0100, 0},
        {0xE9, true, true, 0x1000, 0x0001, 0x0999, W65_C},
        {0xE9, true, true, 0x0000, 0x0001, 0x9999, W65_N},
        {0xE9, true, true, 0x8000, 0x0001, 0x7999, W65_V | W65_C},
    };
    run_alu(cases, sizeof cases / sizeof cases[0], W65_D);
}

TEST(snes_w65_logic_shifts) {
    w65flat_t *m = w65flat_create();
    imm_op(m, 0x29, 0x12F0, W65_M | W65_X, 0x0F); /* AND # */
    CHECK_EQ(m->r.a, 0x1200);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_Z);
    imm_op(m, 0x09, 0x0001, W65_X, 0x8000); /* ORA #, 16 bits */
    CHECK_EQ(m->r.a, 0x8001);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_N);
    imm_op(m, 0x49, 0xAB55, W65_M | W65_X, 0xFF); /* EOR # */
    CHECK_EQ(m->r.a, 0xABAA);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_N);

    /* BIT #: only Z. */
    imm_op(m, 0x89, 0x000F, W65_M | W65_X, 0xF0);
    CHECK_EQ(m->r.p & (W65_N | W65_V | W65_Z), W65_Z);
    imm_op(m, 0x89, 0x000F, W65_M | W65_X | W65_N | W65_V, 0xF0);
    CHECK_EQ(m->r.p & (W65_N | W65_V | W65_Z), W65_N | W65_V | W65_Z);
    imm_op(m, 0x89, 0x0F00, W65_X | W65_Z, 0x0100);
    CHECK_EQ(m->r.p & W65_Z, 0);
    /* BIT memory: N and V from the operand's top bits. */
    m->mem[0x000010] = 0xC0;
    imm_op(m, 0x24, 0x0000, W65_M | W65_X, 0x10);
    CHECK_EQ(m->r.p & (W65_N | W65_V | W65_Z), W65_N | W65_V | W65_Z);
    put16(m, 0x000010, 0x4000);
    imm_op(m, 0x2C, 0x4000, W65_X | W65_N, 0x0010);
    CHECK_EQ(m->r.p & (W65_N | W65_V | W65_Z), W65_V);

    /* Compares. */
    imm_op(m, 0xC9, 0x0050, W65_M | W65_X, 0x50);
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_Z | W65_C);
    imm_op(m, 0xC9, 0x0050, W65_M | W65_X, 0x60);
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_N);
    m->r.x = 0x1234;
    imm_op(m, 0xE0, 0, 0, 0x1234); /* CPX #, 16 bits */
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_Z | W65_C);
    m->r.y = 0x0001;
    put16(m, 0x000020, 0x0002);
    imm_op(m, 0xC4, 0, 0, 0x20); /* CPY dp */
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_N);

    /* Shifts and rotates on A. */
    imm_op(m, 0x0A, 0x1281, W65_M | W65_X, 0); /* ASL A */
    CHECK_EQ(m->r.a, 0x1202);
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_C);
    imm_op(m, 0x4A, 0x0001, W65_X, 0); /* LSR A, 16 bits */
    CHECK_EQ(m->r.a, 0);
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_Z | W65_C);
    imm_op(m, 0x2A, 0x0080, W65_M | W65_X | W65_C, 0); /* ROL A */
    CHECK_EQ(m->r.a, 0x0001);
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_C);
    imm_op(m, 0x6A, 0x0002, W65_X | W65_C, 0); /* ROR A, 16 bits */
    CHECK_EQ(m->r.a, 0x8001);
    CHECK_EQ(m->r.p & (W65_N | W65_Z | W65_C), W65_N);
    imm_op(m, 0x3A, 0x0000, W65_X, 0); /* DEC A, 16 bits */
    CHECK_EQ(m->r.a, 0xFFFF);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_N);
    imm_op(m, 0x1A, 0x12FF, W65_M | W65_X, 0); /* INC A, 8 bits */
    CHECK_EQ(m->r.a, 0x1200);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_Z);

    /* Read-modify-write on memory: native 8 bits read, idle, write; 16 bits two reads, idle, two writes. */
    m->mem[0x000030] = 0x40;
    imm_op(m, 0x06, 0, W65_M | W65_X, 0x30); /* ASL dp */
    CHECK_EQ(m->mem[0x000030], 0x80);
    CHECK_EQ(m->r.p & (W65_N | W65_C), W65_N);
    CHECK_EQ(m->nlog, 5);
    CHECK_EQ(m->log[3].kind, 'i');
    put16(m, 0x000030, 0x8001);
    imm_op(m, 0x46, 0, W65_X, 0x30); /* LSR dp, 16 bits */
    CHECK_EQ(m->mem[0x000030], 0x00);
    CHECK_EQ(m->mem[0x000031], 0x40);
    CHECK_EQ(m->r.p & W65_C, W65_C);
    CHECK_EQ(m->nlog, 7);
    CHECK_EQ(m->log[5].addr, 0x000031); /* high byte written first */
    m->mem[0x000030] = 0xFF;
    imm_op(m, 0xE6, 0, W65_M | W65_X, 0x30); /* INC dp */
    CHECK_EQ(m->mem[0x000030], 0x00);
    CHECK_EQ(m->r.p & W65_Z, W65_Z);
    m->r.x = 0x10;
    m->r.dbr = 0x7E;
    m->mem[0x7E1010] = 0x01;
    imm_op(m, 0xDE, 0, W65_M | W65_X, 0x1000); /* DEC abs,X */
    CHECK_EQ(m->mem[0x7E1010], 0x00);
    CHECK_EQ(m->nlog, 7);
    put16(m, 0x7E1010, 0x0001);
    imm_op(m, 0x7E, 0, W65_X | W65_C, 0x1000); /* ROR abs,X, 16 bits */
    CHECK_EQ(m->mem[0x7E1010], 0x00);
    CHECK_EQ(m->mem[0x7E1011], 0x80);
    CHECK_EQ(m->nlog, 9);
    CHECK_EQ(m->r.p & W65_C, W65_C);

    /* Emulation mode: the read-modify-write writes the old value back before the new one. */
    m->mem[0x000030] = 0x41;
    imm_op(m, 0x26, 0, W65_M | W65_X, 0x30); /* ROL dp */
    m->r.e = true;
    m->r.pc = 0x8000;
    m->mem[0x000030] = 0x41;
    w65flat_step(m);
    CHECK_EQ(m->mem[0x000030], 0x82);
    CHECK_EQ(m->nlog, 5);
    CHECK_EQ(m->log[3].kind, 'w');
    CHECK_EQ(m->log[3].val, 0x41);
    CHECK_EQ(m->log[4].val, 0x82);

    /* TSB / TRB: Z from A AND the old value. */
    m->mem[0x000030] = 0x30;
    imm_op(m, 0x04, 0x000F, W65_M | W65_X, 0x30);
    CHECK_EQ(m->mem[0x000030], 0x3F);
    CHECK_EQ(m->r.p & W65_Z, W65_Z);
    imm_op(m, 0x1C, 0x0030, W65_M | W65_X, 0x0030); /* TRB abs, DBR $7E: $7E0030 */
    CHECK_EQ(m->mem[0x7E0030], 0x00);
    imm_op(m, 0x14, 0x0030, W65_M | W65_X, 0x30); /* TRB dp */
    CHECK_EQ(m->mem[0x000030], 0x0F);
    CHECK_EQ(m->r.p & W65_Z, 0);

    /* INX / DEY. */
    m->r.x = 0xFF;
    imm_op(m, 0xE8, 0, W65_M | W65_X, 0);
    CHECK_EQ(m->r.x, 0x00);
    CHECK_EQ(m->r.p & W65_Z, W65_Z);
    m->r.y = 0;
    imm_op(m, 0x88, 0, 0, 0);
    CHECK_EQ(m->r.y, 0xFFFF);
    CHECK_EQ(m->r.p & W65_N, W65_N);
    w65flat_destroy(m);
}

TEST(snes_w65_transfers) {
    w65flat_t *m = w65flat_create();
    /* TCS / TXS in emulation keep S high = $01; native takes all 16 bits. */
    imm_op(m, 0x1B, 0x1234, 0, 0);
    CHECK_EQ(m->r.s, 0x1234);
    m->r.e = true;
    m->r.p = W65_M | W65_X;
    m->r.pc = 0x8000;
    w65flat_step(m);
    CHECK_EQ(m->r.s, 0x0134);
    m->r.x = 0x56;
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x9A; /* TXS */
    w65flat_step(m);
    CHECK_EQ(m->r.s, 0x0156);

    /* X = 1 drops XH and YH. */
    m->r.x = 0x1234;
    m->r.y = 0x5678;
    imm_op(m, 0xE2, 0, 0, W65_X); /* SEP #$10 */
    CHECK_EQ(m->r.x, 0x34);
    CHECK_EQ(m->r.y, 0x78);
    CHECK_EQ(m->r.p, W65_X);

    /* TAX with a 16-bit index takes all of A whatever M; TXA with 8-bit M keeps B. */
    imm_op(m, 0xAA, 0x1234, W65_M, 0);
    CHECK_EQ(m->r.x, 0x1234);
    m->r.x = 0x5678;
    imm_op(m, 0x8A, 0xAB00, W65_M, 0);
    CHECK_EQ(m->r.a, 0xAB78);
    m->r.x = 0x0034;
    imm_op(m, 0x8A, 0xAB00, W65_X, 0);
    CHECK_EQ(m->r.a, 0x0034);
    m->r.y = 0x80;
    imm_op(m, 0xBB, 0, W65_M | W65_X, 0); /* TYX */
    CHECK_EQ(m->r.x, 0x80);
    CHECK_EQ(m->r.p & W65_N, W65_N);
    m->r.x = 0x8000;
    imm_op(m, 0x9B, 0, W65_M, 0); /* TXY */
    CHECK_EQ(m->r.y, 0x8000);

    /* TSC, TSX, TCD, TDC. */
    m->r.s = 0x01F0;
    imm_op(m, 0x3B, 0x1234, W65_M | W65_X, 0);
    CHECK_EQ(m->r.a, 0x01F0);
    m->r.s = 0x01FF;
    imm_op(m, 0xBA, 0, W65_M | W65_X, 0);
    CHECK_EQ(m->r.x, 0xFF);
    CHECK_EQ(m->r.p & W65_N, W65_N);
    imm_op(m, 0x5B, 0x8000, W65_M | W65_X, 0);
    CHECK_EQ(m->r.d, 0x8000);
    CHECK_EQ(m->r.p & W65_N, W65_N);
    m->r.d = 0;
    imm_op(m, 0x7B, 0xFFFF, W65_M | W65_X, 0);
    CHECK_EQ(m->r.a, 0);
    CHECK_EQ(m->r.p & W65_Z, W65_Z);

    /* XBA: N and Z from the new low byte. */
    imm_op(m, 0xEB, 0x8001, 0, 0);
    CHECK_EQ(m->r.a, 0x0180);
    CHECK_EQ(m->r.p & (W65_N | W65_Z), W65_N);
    CHECK_EQ(m->nlog, 3);

    /* REP / SEP, and the flag instructions. */
    imm_op(m, 0xC2, 0, 0xFF, 0xFF);
    CHECK_EQ(m->r.p, 0);
    CHECK_EQ(m->nlog, 3);
    m->r.e = true;
    m->r.p = 0xFF;
    m->r.pc = 0x8000;
    w65flat_step(m); /* REP #$FF in emulation: M and X stay */
    CHECK_EQ(m->r.p, W65_M | W65_X);
    static const struct {
        uint8_t op, before, after;
    } flags[] = {{0x18, 0xFF, 0xFE}, {0x38, 0x00, 0x01}, {0x58, 0xFF, 0xFB}, {0x78, 0x00, 0x04},
                 {0xD8, 0xFF, 0xF7}, {0xF8, 0x00, 0x08}, {0xB8, 0xFF, 0xBF}};
    for (size_t i = 0; i < sizeof flags / sizeof flags[0]; i++) {
        imm_op(m, flags[i].op, 0, flags[i].before, 0);
        CHECK_EQ(m->r.p, flags[i].after);
        CHECK_EQ(m->nlog, 2);
    }
    w65flat_destroy(m);
}

TEST(snes_w65_reset) {
    w65flat_t *m = w65flat_create();
    m->r = (w65816_regs_t){.a = 0x1234, .x = 0x5678, .y = 0x9ABC, .s = 0x0FF0, .d = 0x1111, .pbr = 0x12, .dbr = 0x34,
                           .p = W65_D, .wai = true, .stp = true};
    put16(m, 0x00FFFC, 0x8123);
    w65flat_reset(m);
    CHECK_EQ(m->r.pc, 0x8123);
    CHECK(m->r.e);
    CHECK_EQ(m->r.p & (W65_M | W65_X | W65_D | W65_I), W65_M | W65_X | W65_I);
    CHECK_EQ(m->r.d, 0);
    CHECK_EQ(m->r.pbr, 0);
    CHECK_EQ(m->r.dbr, 0);
    CHECK_EQ(m->r.s, 0x01F0);
    CHECK_EQ(m->r.x, 0x78);
    CHECK_EQ(m->r.y, 0xBC);
    CHECK_EQ(m->r.a, 0x1234);
    CHECK(!m->r.wai);
    CHECK(!m->r.stp);
    w65flat_destroy(m);
}

TEST(snes_w65_stack) {
    w65flat_t *m = w65flat_create();
    /* PHA 16 bits: high byte first. */
    m->r.s = 0x01FF;
    imm_op(m, 0x48, 0xBEEF, 0, 0);
    CHECK_EQ(m->mem[0x0001FF], 0xBE);
    CHECK_EQ(m->mem[0x0001FE], 0xEF);
    CHECK_EQ(m->r.s, 0x01FD);
    CHECK_EQ(m->nlog, 4);
    /* PLX 16 bits. */
    imm_op(m, 0xFA, 0, W65_M, 0);
    CHECK_EQ(m->r.x, 0xBEEF);
    CHECK_EQ(m->r.s, 0x01FF);
    CHECK_EQ(m->nlog, 5);

    /* Emulation mode: the old pushes and pulls wrap in page 1. */
    m->r.e = true;
    m->r.p = W65_M | W65_X;
    m->r.s = 0x0100;
    m->r.a = 0x0042;
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x48; /* PHA */
    w65flat_step(m);
    CHECK_EQ(m->mem[0x000100], 0x42);
    CHECK_EQ(m->r.s, 0x01FF);
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x68; /* PLA */
    m->r.a = 0;
    w65flat_step(m);
    CHECK_EQ(m->r.a, 0x42);
    CHECK_EQ(m->r.s, 0x0100);
    /* PLB at S = $1FF reads $200 (gilyon's README), then S is back in page 1. */
    m->r.s = 0x01FF;
    m->mem[0x000100] = 0x11;
    m->mem[0x000200] = 0x80;
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0xAB;
    w65flat_step(m);
    CHECK_EQ(m->r.dbr, 0x80);
    CHECK_EQ(m->r.s, 0x0100);
    CHECK_EQ(m->r.p & W65_N, W65_N);
    /* PHD / PLD / PEA run off page 1 for the instruction and land back in it. */
    m->r.s = 0x0100;
    m->r.d = 0x1234;
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x0B; /* PHD */
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->mem[0x000100], 0x12);
    CHECK_EQ(m->mem[0x0000FF], 0x34);
    CHECK_EQ(m->r.s, 0x01FE);
    m->r.s = 0x01FF;
    put16(m, 0x000200, 0x5678);
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x2B; /* PLD */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.d, 0x5678);
    CHECK_EQ(m->r.s, 0x0101);
    m->r.s = 0x0100;
    m->r.pc = 0x8000;
    PROG(m, 0xF4, 0xCD, 0xAB); /* PEA */
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->mem[0x000100], 0xAB);
    CHECK_EQ(m->mem[0x0000FF], 0xCD);
    CHECK_EQ(m->r.s, 0x01FE);
    /* PLP in emulation keeps M and X. */
    m->r.s = 0x01F0;
    m->mem[0x0001F1] = 0x00;
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x28;
    w65flat_step(m);
    CHECK_EQ(m->r.p, W65_M | W65_X);
    w65flat_destroy(m);

    /* Native: PLP setting X drops XH / YH; PHP, PHB, PHK; PEI; PER. */
    m = mk(false, 0);
    m->r.x = 0x1234;
    m->r.y = 0x5678;
    m->mem[0x0001F1] = W65_X | W65_C;
    m->mem[0x8000] = 0x28;
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.p, W65_X | W65_C);
    CHECK_EQ(m->r.x, 0x34);
    CHECK_EQ(m->r.y, 0x78);
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x08; /* PHP */
    CHECK_EQ(w65flat_step(m), 3);
    CHECK_EQ(m->mem[0x0001F1], W65_X | W65_C);
    m->r.dbr = 0x7E;
    m->r.s = 0x01F0;
    m->r.pc = 0x8000;
    m->mem[0x8000] = 0x8B; /* PHB */
    w65flat_step(m);
    CHECK_EQ(m->mem[0x0001F0], 0x7E);
    m->r.pbr = 0x05;
    m->r.s = 0x01F0;
    m->r.pc = 0x8000;
    m->mem[0x058000] = 0x4B; /* PHK */
    w65flat_step(m);
    CHECK_EQ(m->mem[0x0001F0], 0x05);
    m->r.pbr = 0;
    m->r.s = 0x01F0;
    m->r.d = 0x0301;
    put16(m, 0x000311, 0xA55A);
    m->r.pc = 0x8000;
    PROG(m, 0xD4, 0x10); /* PEI ($10): D low != 0 */
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->mem[0x0001F0], 0xA5);
    CHECK_EQ(m->mem[0x0001EF], 0x5A);
    CHECK_EQ(m->r.s, 0x01EE);
    m->r.pc = 0x8000;
    PROG(m, 0x62, 0x10, 0x00); /* PER: the PC after the instruction + $0010 */
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->mem[0x0001EE], 0x80);
    CHECK_EQ(m->mem[0x0001ED], 0x13);
    m->r.pc = 0x8000;
    PROG(m, 0x42, 0x99); /* WDM: two bytes, two cycles */
    CHECK_EQ(w65flat_step(m), 2);
    CHECK_EQ(m->r.pc, 0x8002);
    w65flat_destroy(m);
}

/* Emulation mode's direct page: the old addressing modes wrap in the page when D low = 0 (WDC data sheet); (dp,X)
 * with D low != 0 reads its high pointer byte with the +1 wrapped in the page (gilyon's README); [dp] never wraps. */
TEST(snes_w65_dp_wrap) {
    w65flat_t *m = mk(true, 0);
    m->r.x = 0x20;
    m->mem[0x000010] = 0x11;
    PROG(m, 0xB5, 0xF0); /* LDA $F0,X */
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.a, 0x11);
    m->r.pc = 0x8000;
    m->r.d = 0x0100;
    m->mem[0x000110] = 0x22;
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.a, 0x22);
    m->r.pc = 0x8000;
    m->r.d = 0x0101;
    m->mem[0x000211] = 0x33;
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.a, 0x33);
    m->r.pc = 0x8000;
    m->r.d = 0x0000;
    m->r.y = 0x20;
    m->mem[0x000010] = 0x44;
    PROG(m, 0xB6, 0xF0); /* LDX $F0,Y */
    w65flat_step(m);
    CHECK_EQ(m->r.x, 0x44);

    /* (dp): the pointer's high byte wraps in the page. */
    m->r.pc = 0x8000;
    m->r.d = 0x0200;
    m->mem[0x0002FF] = 0x34;
    m->mem[0x000200] = 0x12;
    m->mem[0x000300] = 0x56;
    m->mem[0x001234] = 0x55;
    PROG(m, 0xB2, 0xFF);
    w65flat_step(m);
    CHECK_EQ(m->r.a, 0x55);
    /* (dp,X) with D low = 0 wraps both bytes in the page. */
    m->r.pc = 0x8000;
    m->r.d = 0x0300;
    m->r.x = 0x20;
    m->mem[0x0003FF] = 0x78;
    m->mem[0x000300] = 0x56;
    m->mem[0x005678] = 0x66;
    PROG(m, 0xA1, 0xDF);
    w65flat_step(m);
    CHECK_EQ(m->r.a, 0x66);
    /* (dp,X) with D low != 0: gilyon's example, D = $11A, X = $EE, LDA ($F7,X): low from $2FF, high from $200. */
    m->r.pc = 0x8000;
    m->r.d = 0x011A;
    m->r.x = 0xEE;
    m->mem[0x0002FF] = 0x9A;
    m->mem[0x000200] = 0x78;
    m->mem[0x000300] = 0x00;
    m->mem[0x00789A] = 0x77;
    PROG(m, 0xA1, 0xF7);
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->r.a, 0x77);
    /* [dp] does not wrap. */
    m->r.pc = 0x8000;
    m->r.d = 0x0200;
    put(m, 0x0002FF, (const uint8_t[]){0x00, 0x40, 0x03}, 3);
    m->mem[0x034000] = 0x88;
    PROG(m, 0xA7, 0xFF);
    w65flat_step(m);
    CHECK_EQ(m->r.a, 0x88);
    w65flat_destroy(m);

    /* Native mode never wraps in the page, only in bank 0. */
    m = mk(false, W65_M | W65_X);
    m->r.x = 0x20;
    m->mem[0x000110] = 0x99;
    PROG(m, 0xB5, 0xF0);
    w65flat_step(m);
    CHECK_EQ(m->r.a, 0x99);
    m->r.pc = 0x8000;
    m->r.d = 0xFFF0;
    m->mem[0x000020] = 0xAA;
    m->mem[0x010020] = 0x00;
    PROG(m, 0xB5, 0x10);
    w65flat_step(m);
    CHECK_EQ(m->r.a, 0xAA);
    w65flat_destroy(m);
}

/* The WDC data sheet's cycle table for this task's opcodes: base cycles with 8-bit M and X, D low = 0 and no page
 * crossed; + madd with 16-bit M, + xadd with 16-bit X, + 1 when `dl` and D low != 0, + 1 when `idx` and the index is
 * 16 bits (an indexed read crossing a page is checked in snes_w65_loads_stores). */
typedef struct {
    uint8_t op, base, madd, xadd;
    bool dl, idx;
} cyc_case_t;

static const cyc_case_t group1_modes[32] = {
    [0x01] = {0, 6, 1, 0, true, false}, [0x03] = {0, 4, 1, 0, false, false}, [0x05] = {0, 3, 1, 0, true, false},
    [0x07] = {0, 6, 1, 0, true, false}, [0x09] = {0, 2, 1, 0, false, false}, [0x0D] = {0, 4, 1, 0, false, false},
    [0x0F] = {0, 5, 1, 0, false, false}, [0x11] = {0, 5, 1, 0, true, true},  [0x12] = {0, 5, 1, 0, true, false},
    [0x13] = {0, 7, 1, 0, false, false}, [0x15] = {0, 4, 1, 0, true, false}, [0x17] = {0, 6, 1, 0, true, false},
    [0x19] = {0, 4, 1, 0, false, true},  [0x1D] = {0, 4, 1, 0, false, true}, [0x1F] = {0, 5, 1, 0, false, false},
};

static const cyc_case_t other_ops[] = {
    /* ASL ROL LSR ROR DEC INC on memory: dp, dp,X, abs, abs,X */
    {0x06, 5, 2, 0, true, false}, {0x16, 6, 2, 0, true, false}, {0x0E, 6, 2, 0, false, false}, {0x1E, 7, 2, 0, false, false},
    {0x26, 5, 2, 0, true, false}, {0x36, 6, 2, 0, true, false}, {0x2E, 6, 2, 0, false, false}, {0x3E, 7, 2, 0, false, false},
    {0x46, 5, 2, 0, true, false}, {0x56, 6, 2, 0, true, false}, {0x4E, 6, 2, 0, false, false}, {0x5E, 7, 2, 0, false, false},
    {0x66, 5, 2, 0, true, false}, {0x76, 6, 2, 0, true, false}, {0x6E, 6, 2, 0, false, false}, {0x7E, 7, 2, 0, false, false},
    {0xC6, 5, 2, 0, true, false}, {0xD6, 6, 2, 0, true, false}, {0xCE, 6, 2, 0, false, false}, {0xDE, 7, 2, 0, false, false},
    {0xE6, 5, 2, 0, true, false}, {0xF6, 6, 2, 0, true, false}, {0xEE, 6, 2, 0, false, false}, {0xFE, 7, 2, 0, false, false},
    {0x04, 5, 2, 0, true, false}, {0x0C, 6, 2, 0, false, false}, {0x14, 5, 2, 0, true, false}, {0x1C, 6, 2, 0, false, false},
    {0x0A, 2, 0, 0, false, false}, {0x2A, 2, 0, 0, false, false}, {0x4A, 2, 0, 0, false, false}, {0x6A, 2, 0, 0, false, false},
    {0x1A, 2, 0, 0, false, false}, {0x3A, 2, 0, 0, false, false},
    /* BIT */
    {0x89, 2, 1, 0, false, false}, {0x24, 3, 1, 0, true, false}, {0x34, 4, 1, 0, true, false}, {0x2C, 4, 1, 0, false, false},
    {0x3C, 4, 1, 0, false, true},
    /* LDX LDY */
    {0xA2, 2, 0, 1, false, false}, {0xA6, 3, 0, 1, true, false}, {0xB6, 4, 0, 1, true, false}, {0xAE, 4, 0, 1, false, false},
    {0xBE, 4, 0, 1, false, true}, {0xA0, 2, 0, 1, false, false}, {0xA4, 3, 0, 1, true, false}, {0xB4, 4, 0, 1, true, false},
    {0xAC, 4, 0, 1, false, false}, {0xBC, 4, 0, 1, false, true},
    /* STX STY STZ */
    {0x86, 3, 0, 1, true, false}, {0x96, 4, 0, 1, true, false}, {0x8E, 4, 0, 1, false, false}, {0x84, 3, 0, 1, true, false},
    {0x94, 4, 0, 1, true, false}, {0x8C, 4, 0, 1, false, false}, {0x64, 3, 1, 0, true, false}, {0x74, 4, 1, 0, true, false},
    {0x9C, 4, 1, 0, false, false}, {0x9E, 5, 1, 0, false, false},
    /* CPX CPY */
    {0xE0, 2, 0, 1, false, false}, {0xE4, 3, 0, 1, true, false}, {0xEC, 4, 0, 1, false, false}, {0xC0, 2, 0, 1, false, false},
    {0xC4, 3, 0, 1, true, false}, {0xCC, 4, 0, 1, false, false},
    /* implied: INX INY DEX DEY, transfers, flags, NOP, WDM */
    {0xE8, 2, 0, 0, false, false}, {0xC8, 2, 0, 0, false, false}, {0xCA, 2, 0, 0, false, false}, {0x88, 2, 0, 0, false, false},
    {0xAA, 2, 0, 0, false, false}, {0xA8, 2, 0, 0, false, false}, {0x8A, 2, 0, 0, false, false}, {0x98, 2, 0, 0, false, false},
    {0xBA, 2, 0, 0, false, false}, {0x9A, 2, 0, 0, false, false}, {0x9B, 2, 0, 0, false, false}, {0xBB, 2, 0, 0, false, false},
    {0x5B, 2, 0, 0, false, false}, {0x7B, 2, 0, 0, false, false}, {0x1B, 2, 0, 0, false, false}, {0x3B, 2, 0, 0, false, false},
    {0x18, 2, 0, 0, false, false}, {0x38, 2, 0, 0, false, false}, {0x58, 2, 0, 0, false, false}, {0x78, 2, 0, 0, false, false},
    {0xD8, 2, 0, 0, false, false}, {0xF8, 2, 0, 0, false, false}, {0xB8, 2, 0, 0, false, false}, {0xEA, 2, 0, 0, false, false},
    {0x42, 2, 0, 0, false, false}, {0xEB, 3, 0, 0, false, false}, {0xC2, 3, 0, 0, false, false}, {0xE2, 3, 0, 0, false, false},
    /* pushes and pulls */
    {0x48, 3, 1, 0, false, false}, {0xDA, 3, 0, 1, false, false}, {0x5A, 3, 0, 1, false, false}, {0x08, 3, 0, 0, false, false},
    {0x8B, 3, 0, 0, false, false}, {0x4B, 3, 0, 0, false, false}, {0x0B, 4, 0, 0, false, false}, {0x68, 4, 1, 0, false, false},
    {0xFA, 4, 0, 1, false, false}, {0x7A, 4, 0, 1, false, false}, {0x28, 4, 0, 0, false, false}, {0xAB, 4, 0, 0, false, false},
    {0x2B, 5, 0, 0, false, false}, {0xF4, 5, 0, 0, false, false}, {0xD4, 6, 0, 0, true, false}, {0x62, 6, 0, 0, false, false},
};

static int run_cycles(w65flat_t *m, uint8_t op, bool m8, bool x8, uint16_t d) {
    m->r = (w65816_regs_t){.s = 0x01F0, .pc = 0x8000, .d = d,
                           .p = (uint8_t)((m8 ? W65_M : 0) | (x8 ? W65_X : 0))};
    m->mem[0x8000] = op;
    int cyc = w65flat_step(m);
    for (int i = 0; i < m->nlog; i++) /* memory back to zeros */
        if (m->log[i].kind == 'w')
            m->mem[m->log[i].addr & 0xFFFFFF] = 0;
    m->mem[0x8000] = 0;
    return cyc;
}

static void check_cycles(w65flat_t *m, const cyc_case_t *c) {
    for (int k = 0; k < 8; k++) {
        bool m8 = k & 1, x8 = k & 2;
        uint16_t d = (k & 4) ? 0x0012 : 0;
        int want = c->base + (m8 ? 0 : c->madd) + (x8 ? 0 : c->xadd) + (d && c->dl) + (c->idx && !x8);
        int got = run_cycles(m, c->op, m8, x8, d);
        if (got != want)
            fprintf(stderr, "  op %02X M%d X%d D=%04X: %d cycles, want %d\n", c->op, m8, x8, d, got, want);
        CHECK_EQ(got, want);
    }
}

TEST(snes_w65_cycles_data) {
    w65flat_t *m = w65flat_create();
    for (int low5 = 0; low5 < 32; low5++) {
        if (!group1_modes[low5].base)
            continue;
        for (int g = 0; g < 8; g++) {
            uint8_t op = (uint8_t)(g << 5 | low5);
            if (op == 0x89) /* BIT # sits in STA's place */
                continue;
            cyc_case_t c = group1_modes[low5];
            c.op = op;
            if (g == 4 && (low5 == 0x11 || low5 == 0x19 || low5 == 0x1D)) { /* STA: the indexed write always waits */
                c.base++;
                c.idx = false;
            }
            check_cycles(m, &c);
        }
    }
    for (size_t i = 0; i < sizeof other_ops / sizeof other_ops[0]; i++)
        check_cycles(m, &other_ops[i]);
    w65flat_destroy(m);
}
