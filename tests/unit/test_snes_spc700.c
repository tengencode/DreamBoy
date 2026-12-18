#include <stdbool.h>
#include <string.h>

#include "spc700_flat.h"
#include "test.h"

/* The SPC700 (plan 21a Task 4), checked against nocash's fullsnes ("SNES APU SPC700 CPU" chapters: the opcode and
 * cycle tables, the flags, DIV's overflow rule, DAA / DAS) and the SNESdev wiki's "SPC-700" page. */

/* A machine at $0200 with SP = $EF, PSW clear. */
static spcflat_t *mk(void) {
    spcflat_t *m = spcflat_create();
    m->r.pc = 0x0200;
    m->r.sp = 0xEF;
    return m;
}

/* The program at PC. */
#define PROG(m, ...)                                       \
    do {                                                   \
        const uint8_t prog_[] = {__VA_ARGS__};             \
        memcpy(&(m)->mem[(m)->r.pc], prog_, sizeof prog_); \
    } while (0)

/* Did this step touch `addr` with `kind`? */
static bool touched(const spcflat_t *m, uint16_t addr, char kind) {
    for (int i = 0; i < m->nlog; i++)
        if (m->log[i].kind == kind && m->log[i].addr == addr)
            return true;
    return false;
}

TEST(snes_spc_mov_forms) {
    spcflat_t *m = mk();

    /* MOV A,#imm sets N and Z; MOV X,A; MOV Y,#imm. */
    PROG(m, 0xE8, 0x80, 0x5D, 0x8D, 0x00);
    CHECK_EQ(spcflat_step(m), 2);
    CHECK_EQ(m->r.a, 0x80);
    CHECK_EQ(m->r.psw, SPC_N);
    CHECK_EQ(spcflat_step(m), 2);
    CHECK_EQ(m->r.x, 0x80);
    CHECK_EQ(spcflat_step(m), 2);
    CHECK_EQ(m->r.y, 0);
    CHECK_EQ(m->r.psw, SPC_Z);

    /* MOV SP,X leaves the flags; MOV X,SP sets them. */
    m->r.pc = 0x0300;
    m->r.x = 0x00;
    m->r.psw = 0;
    PROG(m, 0xBD, 0xCD, 0x7F, 0x9D);
    CHECK_EQ(spcflat_step(m), 2);
    CHECK_EQ(m->r.sp, 0);
    CHECK_EQ(m->r.psw, 0);
    spcflat_step(m);
    CHECK_EQ(spcflat_step(m), 2);
    CHECK_EQ(m->r.x, 0);
    CHECK_EQ(m->r.psw, SPC_Z);

    /* MOV dp,A reads the destination before writing it; stores set no flags. */
    m->r.pc = 0x0400;
    m->r.a = 0;
    m->r.psw = 0;
    PROG(m, 0xC4, 0x40);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK(touched(m, 0x0040, 'r'));
    CHECK(touched(m, 0x0040, 'w'));
    CHECK_EQ(m->r.psw, 0);

    /* MOV dp,dp copies without reading the destination. */
    m->mem[0x0010] = 0x5A;
    m->mem[0x0020] = 0x11;
    PROG(m, 0xFA, 0x10, 0x20);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x0020], 0x5A);
    CHECK(!touched(m, 0x0020, 'r'));

    /* MOV dp,#imm. */
    PROG(m, 0x8F, 0x77, 0x30);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x0030], 0x77);

    /* MOV (X)+,A writes at X without reading it, then X + 1; MOV A,(X)+ reads, then X + 1. */
    m->r.x = 0xFF;
    m->r.a = 0x42;
    PROG(m, 0xAF, 0xBF);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->mem[0x00FF], 0x42);
    CHECK(!touched(m, 0x00FF, 'r'));
    CHECK_EQ(m->r.x, 0x00);
    m->mem[0x0000] = 0x99;
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.a, 0x99);
    CHECK_EQ(m->r.x, 0x01);

    /* dp+X wraps within the direct page. */
    m->r.x = 0x20;
    m->mem[0x0010] = 0x33;
    PROG(m, 0xF4, 0xF0);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.a, 0x33);

    /* MOV A,[dp+X] and MOV A,[dp]+Y; MOV [dp]+Y,A. */
    m->r.x = 2;
    m->r.y = 3;
    m->mem[0x0052] = 0x00;
    m->mem[0x0053] = 0x12; /* pointer $1200 */
    m->mem[0x1200] = 0xAB;
    m->mem[0x1203] = 0xCD;
    PROG(m, 0xE7, 0x50, 0xF7, 0x52, 0xD7, 0x52);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->r.a, 0xAB);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->r.a, 0xCD);
    m->r.y = 4;
    CHECK_EQ(spcflat_step(m), 7);
    CHECK_EQ(m->mem[0x1204], 0xCD);

    /* abs+Y, MOV abs,X, MOV Y,abs. */
    m->r.y = 0x10;
    m->r.x = 0x66;
    m->mem[0x2010] = 0x21;
    PROG(m, 0xF6, 0x00, 0x20, 0xC9, 0x00, 0x30, 0xEC, 0x00, 0x30);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.a, 0x21);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x3000], 0x66);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.y, 0x66);
    spcflat_destroy(m);
}

TEST(snes_spc_alu_flags) {
    spcflat_t *m = mk();

    /* ADC: carry in, half carry, overflow. $7F + $00 + C = $80: V, H, N. */
    m->r.a = 0x7F;
    m->r.psw = SPC_C;
    PROG(m, 0x88, 0x00);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x80);
    CHECK_EQ(m->r.psw, SPC_N | SPC_V | SPC_H);

    /* $FF + $01 = $00: C, Z, H. */
    m->r.a = 0xFF;
    m->r.psw = 0;
    PROG(m, 0x88, 0x01);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x00);
    CHECK_EQ(m->r.psw, SPC_C | SPC_Z | SPC_H);

    /* SBC: C set = no borrow. $10 - $01 with C = $0F: C, no H (a borrow from bit 4). */
    m->r.a = 0x10;
    m->r.psw = SPC_C;
    PROG(m, 0xA8, 0x01);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x0F);
    CHECK_EQ(m->r.psw, SPC_C);

    /* $80 - $01 = $7F: V. */
    m->r.a = 0x80;
    m->r.psw = SPC_C;
    PROG(m, 0xA8, 0x01);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x7F);
    CHECK_EQ(m->r.psw, SPC_C | SPC_V);

    /* CMP sets N Z C only and keeps A; AND / OR / EOR set N and Z. */
    m->r.a = 0x40;
    m->r.psw = SPC_V | SPC_H;
    PROG(m, 0x68, 0x40);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x40);
    CHECK_EQ(m->r.psw, SPC_V | SPC_H | SPC_Z | SPC_C);
    m->r.psw = 0;
    PROG(m, 0x28, 0x0F, 0x08, 0x81, 0x48, 0x81);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x00);
    CHECK_EQ(m->r.psw, SPC_Z);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x81);
    CHECK_EQ(m->r.psw, SPC_N);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x00);
    CHECK_EQ(m->r.psw, SPC_Z);

    /* The memory forms: OR dp,dp writes the destination; CMP dp,dp does not; ADC (X),(Y); EOR dp,#imm. */
    m->mem[0x0010] = 0x0F;
    m->mem[0x0020] = 0xF0;
    PROG(m, 0x09, 0x10, 0x20, 0x69, 0x10, 0x20);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->mem[0x0020], 0xFF);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK(!touched(m, 0x0020, 'w'));
    CHECK_EQ(m->r.psw & SPC_C, SPC_C);
    m->r.x = 0x30;
    m->r.y = 0x31;
    m->mem[0x0030] = 0x05;
    m->mem[0x0031] = 0x03;
    m->r.psw = 0;
    PROG(m, 0x99, 0x58, 0x55, 0x40);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x0030], 0x08);
    m->mem[0x0040] = 0xFF;
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x0040], 0xAA);

    /* CMP X,# / CMP Y,dp. */
    m->r.x = 0x10;
    m->r.y = 0x01;
    m->mem[0x0050] = 0x02;
    PROG(m, 0xC8, 0x20, 0x7E, 0x50);
    spcflat_step(m);
    CHECK_EQ(m->r.psw & (SPC_N | SPC_Z | SPC_C), SPC_N);
    spcflat_step(m);
    CHECK_EQ(m->r.psw & (SPC_N | SPC_Z | SPC_C), SPC_N);

    /* Shifts and rotates, INC / DEC on memory, A, X and Y. */
    m->r.a = 0x81;
    m->r.psw = 0;
    PROG(m, 0x1C, 0x7C, 0x3C, 0x5C);
    spcflat_step(m); /* ASL A: $02, C */
    CHECK_EQ(m->r.a, 0x02);
    CHECK_EQ(m->r.psw, SPC_C);
    spcflat_step(m); /* ROR A: $81, C clear */
    CHECK_EQ(m->r.a, 0x81);
    CHECK_EQ(m->r.psw, SPC_N);
    spcflat_step(m); /* ROL A: $02, C */
    CHECK_EQ(m->r.a, 0x02);
    CHECK_EQ(m->r.psw, SPC_C);
    spcflat_step(m); /* LSR A: $01 */
    CHECK_EQ(m->r.a, 0x01);
    CHECK_EQ(m->r.psw, 0);
    m->mem[0x1234] = 0xFF;
    m->r.x = 0;
    m->r.y = 0;
    PROG(m, 0xAC, 0x34, 0x12, 0x1D, 0xFC);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x1234], 0x00);
    CHECK_EQ(m->r.psw, SPC_Z);
    spcflat_step(m);
    CHECK_EQ(m->r.x, 0xFF);
    CHECK_EQ(m->r.psw, SPC_N);
    spcflat_step(m);
    CHECK_EQ(m->r.y, 0x01);

    /* XCN swaps A's nibbles. */
    m->r.a = 0x1F;
    PROG(m, 0x9F);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.a, 0xF1);
    CHECK_EQ(m->r.psw, SPC_N);
    spcflat_destroy(m);
}

TEST(snes_spc_word_ops) {
    spcflat_t *m = mk();

    /* ADDW: H is the carry out of bit 11; C ignores the old carry. $0FFF + $0001. */
    m->r.y = 0x0F;
    m->r.a = 0xFF;
    m->r.psw = SPC_C;
    m->mem[0x0010] = 0x01;
    m->mem[0x0011] = 0x00;
    PROG(m, 0x7A, 0x10);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.y << 8 | m->r.a, 0x1000);
    CHECK_EQ(m->r.psw, SPC_H);

    /* ADDW $7FFF + $0001 = $8000: V, N, H. */
    m->r.y = 0x7F;
    m->r.a = 0xFF;
    m->r.psw = 0;
    PROG(m, 0x7A, 0x10);
    spcflat_step(m);
    CHECK_EQ(m->r.y << 8 | m->r.a, 0x8000);
    CHECK_EQ(m->r.psw, SPC_N | SPC_V | SPC_H);

    /* SUBW: $1000 - $0001 = $0FFF: C (no borrow), H clear (borrow from bit 12). */
    m->r.y = 0x10;
    m->r.a = 0x00;
    m->r.psw = 0;
    PROG(m, 0x9A, 0x10);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.y << 8 | m->r.a, 0x0FFF);
    CHECK_EQ(m->r.psw, SPC_C);

    /* CMPW: N Z C only. */
    m->r.y = 0x00;
    m->r.a = 0x01;
    m->r.psw = SPC_V | SPC_H;
    PROG(m, 0x5A, 0x10);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.psw, SPC_V | SPC_H | SPC_Z | SPC_C);

    /* INCW / DECW carry across the bytes; N and Z on the word. */
    m->mem[0x0020] = 0xFF;
    m->mem[0x0021] = 0x7F;
    m->r.psw = 0;
    PROG(m, 0x3A, 0x20, 0x1A, 0x20);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->mem[0x0020], 0x00);
    CHECK_EQ(m->mem[0x0021], 0x80);
    CHECK_EQ(m->r.psw, SPC_N);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->mem[0x0021] << 8 | m->mem[0x0020], 0x7FFF);
    CHECK_EQ(m->r.psw, 0);

    /* MOVW YA,dp sets N and Z on the word; MOVW dp,YA stores both bytes. */
    m->mem[0x0030] = 0x00;
    m->mem[0x0031] = 0x00;
    PROG(m, 0xBA, 0x30, 0xDA, 0x40);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.psw, SPC_Z);
    m->r.y = 0x12;
    m->r.a = 0x34;
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x0040], 0x34);
    CHECK_EQ(m->mem[0x0041], 0x12);
    spcflat_destroy(m);
}

TEST(snes_spc_mul_div) {
    spcflat_t *m = mk();

    /* MUL YA = Y * A; N and Z from Y. */
    m->r.y = 0x12;
    m->r.a = 0x34;
    PROG(m, 0xCF);
    CHECK_EQ(spcflat_step(m), 9);
    CHECK_EQ(m->r.y << 8 | m->r.a, 0x12 * 0x34);
    CHECK_EQ(m->r.psw, 0);

    /* DIV YA,X. fullsnes: with Y < 2X, A = YA / X and Y = YA % X; otherwise A = 255 - (YA - X * $200) / (256 - X) and
     * Y = X + (YA - X * $200) % (256 - X). V = Y >= X; H = (X & 15) <= (Y & 15); N and Z from A. Worked by hand. */
    static const struct {
        uint16_t ya;
        uint8_t x, a, y, vh;
    } div[] = {
        {0x1234, 0x56, 0x36, 0x10, 0},           /* 4660 / 86 = 54 rest 16 */
        {0x8000, 0x10, 0x99, 0x70, SPC_V | SPC_H}, /* overflow: 255 - 24576 / 240, 16 + 24576 % 240 */
        {0x1234, 0x00, 0xED, 0x34, SPC_V | SPC_H}, /* X = 0: 255 - $1234 / 256, $1234 % 256 */
    };
    for (size_t i = 0; i < sizeof div / sizeof div[0]; i++) {
        m->r.pc = 0x0300;
        m->r.y = (uint8_t)(div[i].ya >> 8);
        m->r.a = (uint8_t)div[i].ya;
        m->r.x = div[i].x;
        m->r.psw = 0;
        PROG(m, 0x9E);
        CHECK_EQ(spcflat_step(m), 12);
        CHECK_EQ(m->r.a, div[i].a);
        CHECK_EQ(m->r.y, div[i].y);
        CHECK_EQ(m->r.psw & (SPC_V | SPC_H), div[i].vh);
        CHECK_EQ(m->r.psw & SPC_N, div[i].a & 0x80);
    }
    spcflat_destroy(m);
}

TEST(snes_spc_daa_das) {
    spcflat_t *m = mk();
    static const struct {
        uint8_t op, a, psw, want_a, want_c;
    } cases[] = {
        {0xDF, 0x0A, 0, 0x10, 0},           /* DAA: low digit > 9 */
        {0xDF, 0x9A, 0, 0x00, SPC_C},       /* DAA: > $99 */
        {0xDF, 0x12, SPC_H, 0x18, 0},       /* DAA: H set */
        {0xDF, 0x12, SPC_C, 0x72, SPC_C},   /* DAA: C set */
        {0xBE, 0x0F, SPC_C | SPC_H, 0x09, SPC_C}, /* DAS: low digit > 9 */
        {0xBE, 0x20, SPC_H, 0xC0, 0},       /* DAS: C clear */
        {0xBE, 0x20, SPC_C, 0x1A, SPC_C},   /* DAS: H clear */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        m->r.pc = 0x0300;
        m->r.a = cases[i].a;
        m->r.psw = cases[i].psw;
        PROG(m, cases[i].op);
        CHECK_EQ(spcflat_step(m), 3);
        CHECK_EQ(m->r.a, cases[i].want_a);
        CHECK_EQ(m->r.psw & SPC_C, cases[i].want_c);
    }
    spcflat_destroy(m);
}

TEST(snes_spc_bits) {
    spcflat_t *m = mk();

    /* SET1 dp.5, CLR1 dp.0. */
    m->mem[0x0010] = 0x01;
    PROG(m, 0xA2, 0x10, 0x12, 0x10);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->mem[0x0010], 0x21);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->mem[0x0010], 0x20);

    /* TSET1 / TCLR1: N and Z from A - mem; mem |= A / mem &= ~A. */
    m->r.a = 0x0F;
    m->mem[0x1234] = 0x0F;
    PROG(m, 0x0E, 0x34, 0x12, 0x4E, 0x34, 0x12);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->mem[0x1234], 0x0F);
    CHECK_EQ(m->r.psw, SPC_Z);
    m->mem[0x1234] = 0xFF;
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->mem[0x1234], 0xF0);
    CHECK_EQ(m->r.psw, 0);

    /* The m.b forms: a 13-bit address, the bit number in the top 3 bits. $1FFF.7 and $0123.0. */
    m->mem[0x1FFF] = 0x80;
    m->mem[0x0123] = 0x00;
    m->r.psw = 0;
    PROG(m, 0x0A, 0xFF, 0xFF, /* OR1 C,$1FFF.7: C = 1 */
         0x6A, 0x23, 0x01,    /* AND1 C,/$0123.0: C = 1 & !0 = 1 */
         0x4A, 0x23, 0x01,    /* AND1 C,$0123.0: C = 0 */
         0x2A, 0x23, 0x01,    /* OR1 C,/$0123.0: C = 1 */
         0x8A, 0xFF, 0xFF,    /* EOR1 C,$1FFF.7: C = 0 */
         0xAA, 0xFF, 0xFF,    /* MOV1 C,$1FFF.7: C = 1 */
         0xCA, 0x23, 0x01,    /* MOV1 $0123.0,C */
         0xEA, 0xFF, 0xFF);   /* NOT1 $1FFF.7 */
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.psw, SPC_C);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.psw, SPC_C);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.psw, 0);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.psw, SPC_C);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.psw, 0);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.psw, SPC_C);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->mem[0x0123], 0x01);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x1FFF], 0x00);

    /* The flag opcodes: SETC CLRC NOTC, EI DI, CLRV clears V and H. */
    m->r.psw = SPC_V | SPC_H;
    PROG(m, 0x80, 0xED, 0xA0, 0xE0, 0x60, 0xC0);
    spcflat_step(m);
    CHECK_EQ(m->r.psw, SPC_V | SPC_H | SPC_C);
    CHECK_EQ(spcflat_step(m), 3);
    CHECK_EQ(m->r.psw, SPC_V | SPC_H);
    CHECK_EQ(spcflat_step(m), 3);
    CHECK_EQ(m->r.psw, SPC_V | SPC_H | SPC_I);
    spcflat_step(m);
    CHECK_EQ(m->r.psw, SPC_I);
    m->r.psw |= SPC_C;
    spcflat_step(m);
    CHECK_EQ(m->r.psw, SPC_I);
    spcflat_step(m);
    CHECK_EQ(m->r.psw, 0);
    spcflat_destroy(m);
}

TEST(snes_spc_branches) {
    static const struct {
        uint8_t op, flag;
        bool when_set;
    } conds[] = {
        {0x10, SPC_N, false}, {0x30, SPC_N, true}, {0x50, SPC_V, false}, {0x70, SPC_V, true}, /* BPL BMI BVC BVS */
        {0x90, SPC_C, false}, {0xB0, SPC_C, true}, {0xD0, SPC_Z, false}, {0xF0, SPC_Z, true}, /* BCC BCS BNE BEQ */
    };
    for (size_t i = 0; i < sizeof conds / sizeof conds[0]; i++)
        for (int set = 0; set < 2; set++) {
            spcflat_t *m = mk();
            m->r.psw = set ? conds[i].flag : 0;
            PROG(m, conds[i].op, 0xFE); /* to itself */
            bool taken = (set != 0) == conds[i].when_set;
            CHECK_EQ(spcflat_step(m), taken ? 4 : 2);
            CHECK_EQ(m->r.pc, taken ? 0x0200 : 0x0202);
            spcflat_destroy(m);
        }

    spcflat_t *m = mk();
    /* BRA forward. */
    PROG(m, 0x2F, 0x10);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.pc, 0x0212);

    /* BBS dp.3 / BBC dp.3. */
    m->r.pc = 0x0300;
    m->mem[0x0040] = 0x08;
    PROG(m, 0x63, 0x40, 0x10);
    CHECK_EQ(spcflat_step(m), 7);
    CHECK_EQ(m->r.pc, 0x0313);
    m->r.pc = 0x0300;
    PROG(m, 0x73, 0x40, 0x10);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.pc, 0x0303);

    /* CBNE dp / CBNE dp+X: branch when A != mem; flags untouched. */
    m->r.pc = 0x0300;
    m->r.a = 0x08;
    m->r.psw = 0;
    PROG(m, 0x2E, 0x40, 0x10);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.pc, 0x0303);
    CHECK_EQ(m->r.psw, 0);
    m->r.x = 1;
    PROG(m, 0xDE, 0x40, 0x10);
    CHECK_EQ(spcflat_step(m), 8);
    CHECK_EQ(m->r.pc, 0x0316);

    /* DBNZ dp / DBNZ Y: decrement, branch when not zero; flags untouched. */
    m->r.pc = 0x0300;
    m->mem[0x0050] = 0x02;
    PROG(m, 0x6E, 0x50, 0xFD);
    CHECK_EQ(spcflat_step(m), 7);
    CHECK_EQ(m->mem[0x0050], 0x01);
    CHECK_EQ(m->r.pc, 0x0300);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->mem[0x0050], 0x00);
    CHECK_EQ(m->r.pc, 0x0303);
    CHECK_EQ(m->r.psw, 0);
    m->r.y = 0;
    PROG(m, 0xFE, 0x10);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->r.y, 0xFF);
    CHECK_EQ(m->r.pc, 0x0315);
    CHECK_EQ(m->r.psw, 0);
    spcflat_destroy(m);
}

TEST(snes_spc_calls) {
    spcflat_t *m = mk();

    /* CALL pushes the return address high byte first; RET pulls it. */
    PROG(m, 0x3F, 0x00, 0x30);
    m->mem[0x3000] = 0x6F;
    CHECK_EQ(spcflat_step(m), 8);
    CHECK_EQ(m->r.pc, 0x3000);
    CHECK_EQ(m->r.sp, 0xED);
    CHECK_EQ(m->mem[0x01EF], 0x02);
    CHECK_EQ(m->mem[0x01EE], 0x03);
    CHECK_EQ(spcflat_step(m), 5);
    CHECK_EQ(m->r.pc, 0x0203);
    CHECK_EQ(m->r.sp, 0xEF);

    /* PCALL to $FFxx. */
    PROG(m, 0x4F, 0xC0);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->r.pc, 0xFFC0);
    CHECK_EQ(m->mem[0x01EE], 0x05);
    m->r.sp = 0xEF;

    /* TCALL n: the vector at $FFDE - 2n. */
    m->r.pc = 0x0400;
    m->mem[0xFFDE - 2 * 5] = 0x34;
    m->mem[0xFFDF - 2 * 5] = 0x12;
    PROG(m, 0x51);
    CHECK_EQ(spcflat_step(m), 8);
    CHECK_EQ(m->r.pc, 0x1234);
    CHECK_EQ(m->mem[0x01EE], 0x01);
    m->r.sp = 0xEF;

    /* BRK pushes PC and PSW, sets B, clears I, jumps through $FFDE; RETI pulls PSW and PC. */
    m->r.pc = 0x0500;
    m->r.psw = SPC_I | SPC_C;
    m->mem[0xFFDE] = 0x00;
    m->mem[0xFFDF] = 0x60;
    m->mem[0x6000] = 0x7F;
    PROG(m, 0x0F);
    CHECK_EQ(spcflat_step(m), 8);
    CHECK_EQ(m->r.pc, 0x6000);
    CHECK_EQ(m->r.psw, SPC_B | SPC_C);
    CHECK_EQ(m->mem[0x01ED], SPC_I | SPC_C);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->r.pc, 0x0501);
    CHECK_EQ(m->r.psw, SPC_I | SPC_C);
    CHECK_EQ(m->r.sp, 0xEF);

    /* JMP abs and JMP [abs+X]. */
    m->r.x = 4;
    m->mem[0x2004] = 0x78;
    m->mem[0x2005] = 0x56;
    PROG(m, 0x1F, 0x00, 0x20);
    CHECK_EQ(spcflat_step(m), 6);
    CHECK_EQ(m->r.pc, 0x5678);
    PROG(m, 0x5F, 0x00, 0x02);
    CHECK_EQ(spcflat_step(m), 3);
    CHECK_EQ(m->r.pc, 0x0200);

    /* PUSH and POP; the stack wraps within page 1. */
    m->r.sp = 0x00;
    m->r.a = 0xAA;
    PROG(m, 0x2D, 0xCE, 0x0D, 0x8E);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->mem[0x0100], 0xAA);
    CHECK_EQ(m->r.sp, 0xFF);
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.x, 0xAA);
    CHECK_EQ(m->r.sp, 0x00);
    m->r.psw = SPC_N | SPC_C;
    CHECK_EQ(spcflat_step(m), 4);
    m->r.psw = 0;
    CHECK_EQ(spcflat_step(m), 4);
    CHECK_EQ(m->r.psw, SPC_N | SPC_C);
    spcflat_destroy(m);
}

TEST(snes_spc_p_flag) {
    spcflat_t *m = mk();

    /* With P set, the direct page is $01xx; SETP / CLRP switch it. */
    m->r.pc = 0x0400;
    m->mem[0x0010] = 0x11;
    m->mem[0x0110] = 0x22;
    PROG(m, 0x40, 0xE4, 0x10, 0x20, 0xE4, 0x10);
    spcflat_step(m);
    CHECK_EQ(m->r.psw, SPC_P);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x22);
    spcflat_step(m);
    CHECK_EQ(m->r.psw, 0);
    spcflat_step(m);
    CHECK_EQ(m->r.a, 0x11);

    /* (X) and dp words follow P too: MOV (X),A, INCW wrapping within the page. */
    m->r.psw = SPC_P;
    m->r.x = 0x80;
    m->r.a = 0x5A;
    m->mem[0x01FF] = 0xFF;
    m->mem[0x0100] = 0x00;
    PROG(m, 0xC6, 0x3A, 0xFF);
    spcflat_step(m);
    CHECK_EQ(m->mem[0x0180], 0x5A);
    CHECK_EQ(m->mem[0x0080], 0x00);
    spcflat_step(m);
    CHECK_EQ(m->mem[0x01FF], 0x00);
    CHECK_EQ(m->mem[0x0100], 0x01);
    CHECK_EQ(m->mem[0x0200], 0x00);
    spcflat_destroy(m);
}

/* fullsnes's cycle column, each opcode not taken; the branches take 2 more when taken. */
static const uint8_t spc_cycles[256] = {
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 6, 8, /* 0x */
    2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 4, 6, /* 1x */
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 4, 5, 4, /* 2x */
    2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 6, 5, 2, 2, 3, 8, /* 3x */
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 6, 6, /* 4x */
    2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 4, 5, 2, 2, 4, 3, /* 5x */
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 4, 5, 5, /* 6x */
    2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 6, /* 7x */
    2, 8, 4, 5, 3, 4, 3, 6, 2, 6, 5, 4, 5, 2, 4, 5, /* 8x */
    2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 12, 5, /* 9x */
    3, 8, 4, 5, 3, 4, 3, 6, 2, 6, 4, 4, 5, 2, 4, 4, /* Ax */
    2, 8, 4, 5, 4, 5, 5, 6, 5, 5, 5, 5, 2, 2, 3, 4, /* Bx */
    3, 8, 4, 5, 4, 5, 4, 7, 2, 5, 6, 4, 5, 2, 4, 9, /* Cx */
    2, 8, 4, 5, 5, 6, 6, 7, 4, 5, 5, 5, 2, 2, 6, 3, /* Dx */
    2, 8, 4, 5, 3, 4, 3, 6, 2, 4, 5, 3, 4, 3, 4, 3, /* Ex */
    2, 8, 4, 5, 4, 5, 5, 6, 3, 4, 5, 4, 2, 2, 4, 3, /* Fx */
};

TEST(snes_spc_cycles) {
    for (int op = 0; op < 256; op++) {
        spcflat_t *m = mk();
        /* Not taken: flags set (BPL BVC BCC BNE fall through) or clear (BMI BVS BCS BEQ); BBS on a clear bit, BBC on
         * a set one; CBNE with A equal to memory; DBNZ reaching zero. */
        bool cond = (op & 0x1F) == 0x10, bbx = (op & 0x0F) == 0x03;
        m->r.psw = cond && !(op & 0x20) ? (SPC_N | SPC_V | SPC_C | SPC_Z) : 0;
        if (bbx && (op & 0x10))
            memset(&m->mem[0x0000], 0xFF, 0x100);
        if (op == 0x6E)
            m->mem[0x0000] = 1;
        if (op == 0xFE)
            m->r.y = 1;
        m->mem[0x0200] = (uint8_t)op;
        int got = spcflat_step(m);
        if (got != spc_cycles[op])
            fprintf(stderr, "  opcode %02x: %d cycles, want %d\n", op, got, spc_cycles[op]);
        CHECK_EQ(got, spc_cycles[op]);

        bool branch = cond || bbx || op == 0x2E || op == 0xDE || op == 0x6E || op == 0xFE;
        if (branch) { /* taken: the other way round */
            spcflat_destroy(m);
            m = mk();
            m->r.psw = cond && (op & 0x20) ? (SPC_N | SPC_V | SPC_C | SPC_Z) : 0;
            if (bbx && !(op & 0x10))
                memset(&m->mem[0x0000], 0xFF, 0x100);
            if (op == 0x2E || op == 0xDE)
                m->r.a = 1;
            m->mem[0x0200] = (uint8_t)op;
            got = spcflat_step(m);
            if (got != spc_cycles[op] + 2)
                fprintf(stderr, "  opcode %02x taken: %d cycles, want %d\n", op, got, spc_cycles[op] + 2);
            CHECK_EQ(got, spc_cycles[op] + 2);
        }
        spcflat_destroy(m);
    }

    /* SLEEP and STOP: 3 cycles, then the chip stays stopped (0 a step) until reset, which jumps through $FFFE. */
    for (int op = 0xEF; op <= 0xFF; op += 0x10) {
        spcflat_t *m = mk();
        PROG(m, (uint8_t)op, 0x00);
        m->mem[0xFFFE] = 0xC0;
        m->mem[0xFFFF] = 0xFF;
        CHECK_EQ(spcflat_step(m), 3);
        CHECK_EQ(m->r.pc, 0x0201);
        CHECK_EQ(spcflat_step(m), 0);
        CHECK_EQ(m->r.pc, 0x0201);
        CHECK_EQ(m->nlog, 0);
        spcflat_reset(m);
        CHECK(!m->r.sleep && !m->r.stop);
        CHECK_EQ(m->r.pc, 0xFFC0);
        CHECK_EQ(spcflat_step(m), 2);
        spcflat_destroy(m);
    }
}
