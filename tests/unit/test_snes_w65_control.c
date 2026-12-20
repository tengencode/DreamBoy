#include <stdbool.h>
#include <string.h>

#include "test.h"
#include "w65816_flat.h"

/* The 65816's control flow, interrupts and block moves (plan 21a Task 3), checked against the WDC 65C816 data sheet
 * (the opcode and cycle tables, the vectors, the interrupt sequence). */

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
#define PROG(m, ...)                                                             \
    do {                                                                         \
        const uint8_t prog_[] = {__VA_ARGS__};                                   \
        put((m), ((uint32_t)(m)->r.pbr << 16) | (m)->r.pc, prog_, sizeof prog_); \
    } while (0)

static void put16(w65flat_t *m, uint32_t addr, uint16_t v) {
    m->mem[addr & 0xFFFFFF] = (uint8_t)v;
    m->mem[(addr + 1) & 0xFFFFFF] = (uint8_t)(v >> 8);
}

static unsigned peek16(const w65flat_t *m, uint32_t addr) {
    return m->mem[addr & 0xFFFFFF] | m->mem[(addr + 1) & 0xFFFFFF] << 8;
}

static const struct {
    uint8_t op, flag;
    bool when_set;
} conds[] = {
    {0x10, W65_N, false}, {0x30, W65_N, true}, {0x50, W65_V, false}, {0x70, W65_V, true}, /* BPL BMI BVC BVS */
    {0x90, W65_C, false}, {0xB0, W65_C, true}, {0xD0, W65_Z, false}, {0xF0, W65_Z, true}, /* BCC BCS BNE BEQ */
};

TEST(snes_w65_branches) {
    for (size_t i = 0; i < sizeof conds / sizeof conds[0]; i++)
        for (int set = 0; set < 2; set++) {
            w65flat_t *m = mk(false, set ? conds[i].flag : 0);
            PROG(m, conds[i].op, 0x10);
            bool taken = (set != 0) == conds[i].when_set;
            CHECK_EQ(w65flat_step(m), taken ? 3 : 2);
            CHECK_EQ(m->r.pc, taken ? 0x8012 : 0x8002);
            w65flat_destroy(m);
        }

    /* BRA backwards over a page: + 1 cycle in emulation mode only. */
    for (int e = 0; e < 2; e++) {
        w65flat_t *m = mk(e, 0);
        m->r.pc = 0x8002;
        PROG(m, 0x80, 0xFA);
        CHECK_EQ(w65flat_step(m), e ? 4 : 3);
        CHECK_EQ(m->r.pc, 0x7FFE);
        w65flat_destroy(m);
    }

    /* The program counter wraps within its bank. */
    w65flat_t *m = mk(false, 0);
    m->r.pbr = 0x12;
    m->r.pc = 0xFFF0;
    PROG(m, 0x80, 0x20);
    CHECK_EQ(w65flat_step(m), 3);
    CHECK_EQ(m->r.pc, 0x0012);
    CHECK_EQ(m->r.pbr, 0x12);
    w65flat_destroy(m);

    /* BRL: a 16-bit offset, 4 cycles, wrapping within the bank; no page-cross cycle in emulation mode. */
    m = mk(true, 0);
    PROG(m, 0x82, 0xFD, 0x7F);
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.pc, 0x0000);
    w65flat_destroy(m);
    m = mk(false, 0);
    PROG(m, 0x82, 0x00, 0x80);
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.pc, 0x0003);
    w65flat_destroy(m);
}

TEST(snes_w65_jumps_calls) {
    w65flat_t *m = mk(false, 0);
    m->r.pbr = 0x12;
    PROG(m, 0x4C, 0x34, 0x12); /* JMP $1234 */
    CHECK_EQ(w65flat_step(m), 3);
    CHECK_EQ(m->r.pc, 0x1234);
    CHECK_EQ(m->r.pbr, 0x12);
    PROG(m, 0x5C, 0x78, 0x56, 0x34); /* JML $345678 */
    CHECK_EQ(w65flat_step(m), 4);
    CHECK_EQ(m->r.pc, 0x5678);
    CHECK_EQ(m->r.pbr, 0x34);
    w65flat_destroy(m);

    /* JMP ($1000): the pointer is in bank 0. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    put16(m, 0x001000, 0xABCD);
    put16(m, 0x121000, 0x1111);
    PROG(m, 0x6C, 0x00, 0x10);
    CHECK_EQ(w65flat_step(m), 5);
    CHECK_EQ(m->r.pc, 0xABCD);
    CHECK_EQ(m->r.pbr, 0x12);
    w65flat_destroy(m);

    /* JMP ($1000,X): the pointer is in the program bank. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    m->r.x = 4;
    put16(m, 0x121004, 0xBEEF);
    put16(m, 0x001004, 0x1111);
    PROG(m, 0x7C, 0x00, 0x10);
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.pc, 0xBEEF);
    CHECK_EQ(m->r.pbr, 0x12);
    w65flat_destroy(m);

    /* JML [$1000]: a 24-bit pointer in bank 0. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    put(m, 0x001000, (const uint8_t[]){0xCD, 0xAB, 0x56}, 3);
    PROG(m, 0xDC, 0x00, 0x10);
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.pc, 0xABCD);
    CHECK_EQ(m->r.pbr, 0x56);
    w65flat_destroy(m);

    /* JSR pushes the address of its last byte; RTS adds 1. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    PROG(m, 0x20, 0x00, 0x90);
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.pc, 0x9000);
    CHECK_EQ(m->r.pbr, 0x12);
    CHECK_EQ(m->r.s, 0x01EE);
    CHECK_EQ(peek16(m, 0x0001EF), 0x8002);
    PROG(m, 0x60);
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.pc, 0x8003);
    CHECK_EQ(m->r.s, 0x01F0);
    w65flat_destroy(m);

    /* JSR at the bank's end: RTS comes back to $0000 of the same bank. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    m->r.pc = 0xFFFD;
    PROG(m, 0x20, 0x00, 0x90);
    w65flat_step(m);
    CHECK_EQ(peek16(m, 0x0001EF), 0xFFFF);
    PROG(m, 0x60);
    w65flat_step(m);
    CHECK_EQ(m->r.pc, 0x0000);
    CHECK_EQ(m->r.pbr, 0x12);
    w65flat_destroy(m);

    /* JSR ($1000,X): the pointer is in the program bank. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    m->r.x = 2;
    put16(m, 0x121002, 0x9000);
    PROG(m, 0xFC, 0x00, 0x10);
    CHECK_EQ(w65flat_step(m), 8);
    CHECK_EQ(m->r.pc, 0x9000);
    CHECK_EQ(m->r.pbr, 0x12);
    CHECK_EQ(peek16(m, 0x0001EF), 0x8002);
    w65flat_destroy(m);

    /* JSL / RTL across banks. */
    m = mk(false, 0);
    m->r.pbr = 0x12;
    PROG(m, 0x22, 0x78, 0x56, 0x34);
    CHECK_EQ(w65flat_step(m), 8);
    CHECK_EQ(m->r.pc, 0x5678);
    CHECK_EQ(m->r.pbr, 0x34);
    CHECK_EQ(m->r.s, 0x01ED);
    CHECK_EQ(m->mem[0x0001F0], 0x12);
    CHECK_EQ(peek16(m, 0x0001EE), 0x8003);
    PROG(m, 0x6B);
    CHECK_EQ(w65flat_step(m), 6);
    CHECK_EQ(m->r.pc, 0x8004);
    CHECK_EQ(m->r.pbr, 0x12);
    CHECK_EQ(m->r.s, 0x01F0);
    w65flat_destroy(m);

    /* JSL in emulation mode runs S as 16 bits (below page 1) and lands back in page 1. */
    m = mk(true, 0);
    m->r.s = 0x0100;
    m->r.pbr = 0x12;
    PROG(m, 0x22, 0x78, 0x56, 0x34);
    w65flat_step(m);
    CHECK_EQ(m->mem[0x000100], 0x12);
    CHECK_EQ(peek16(m, 0x0000FE), 0x8003);
    CHECK_EQ(m->r.s, 0x01FD);
    w65flat_destroy(m);
}

TEST(snes_w65_brk_cop_rti) {
    static const struct {
        uint8_t op;
        uint16_t native, emulation;
    } kinds[] = {{0x00, 0xFFE6, 0xFFFE}, {0x02, 0xFFE4, 0xFFF4}}; /* BRK, COP */
    for (size_t k = 0; k < 2; k++) {
        /* Native: pushes PBR, the address after the signature byte and P; I set, D cleared, PBR 0. */
        w65flat_t *m = mk(false, W65_D | W65_C);
        m->r.pbr = 0x12;
        put16(m, kinds[k].native, 0xC000);
        PROG(m, kinds[k].op, 0xEE);
        CHECK_EQ(w65flat_step(m), 8);
        CHECK_EQ(m->r.pc, 0xC000);
        CHECK_EQ(m->r.pbr, 0);
        CHECK_EQ(m->r.p, W65_C | W65_I);
        CHECK_EQ(m->r.s, 0x01EC);
        CHECK_EQ(m->mem[0x0001F0], 0x12);
        CHECK_EQ(peek16(m, 0x0001EE), 0x8002);
        CHECK_EQ(m->mem[0x0001ED], W65_D | W65_C);
        PROG(m, 0x40); /* RTI pulls P, PC and PBR */
        CHECK_EQ(w65flat_step(m), 7);
        CHECK_EQ(m->r.p, W65_D | W65_C);
        CHECK_EQ(m->r.pc, 0x8002);
        CHECK_EQ(m->r.pbr, 0x12);
        CHECK_EQ(m->r.s, 0x01F0);
        w65flat_destroy(m);

        /* Emulation: no PBR pushed (PBR still becomes 0); P pushed with bit 4 (B) set. */
        m = mk(true, W65_D);
        m->r.pbr = 0x12;
        put16(m, kinds[k].emulation, 0xC000);
        PROG(m, kinds[k].op, 0xEE);
        CHECK_EQ(w65flat_step(m), 7);
        CHECK_EQ(m->r.pc, 0xC000);
        CHECK_EQ(m->r.pbr, 0);
        CHECK_EQ(m->r.p, W65_M | W65_X | W65_I);
        CHECK_EQ(m->r.s, 0x01ED);
        CHECK_EQ(peek16(m, 0x0001EF), 0x8002);
        CHECK_EQ(m->mem[0x0001EE], W65_M | W65_X | W65_D);
        PROG(m, 0x40); /* RTI pulls P and PC only */
        CHECK_EQ(w65flat_step(m), 6);
        CHECK_EQ(m->r.p, W65_M | W65_X | W65_D);
        CHECK_EQ(m->r.pc, 0x8002);
        CHECK_EQ(m->r.pbr, 0);
        CHECK_EQ(m->r.s, 0x01F0);
        w65flat_destroy(m);
    }

    /* RTI to emulation mode keeps M and X set; native RTI with X set drops the index high bytes. */
    w65flat_t *m = mk(true, 0);
    m->mem[0x0001F1] = 0x00;
    put16(m, 0x0001F2, 0x9000);
    PROG(m, 0x40);
    w65flat_step(m);
    CHECK_EQ(m->r.p, W65_M | W65_X);
    w65flat_destroy(m);
    m = mk(false, 0);
    m->r.x = 0x1234;
    m->mem[0x0001F1] = W65_X;
    PROG(m, 0x40);
    w65flat_step(m);
    CHECK_EQ(m->r.x, 0x34);
    w65flat_destroy(m);
}

TEST(snes_w65_xce) {
    w65flat_t *m = mk(false, W65_C); /* to emulation mode */
    m->r.x = 0x1234;
    m->r.y = 0x5678;
    m->r.s = 0x0234;
    PROG(m, 0xFB);
    CHECK_EQ(w65flat_step(m), 2);
    CHECK(m->r.e);
    CHECK_EQ(m->r.p, W65_M | W65_X);
    CHECK_EQ(m->r.x, 0x34);
    CHECK_EQ(m->r.y, 0x78);
    CHECK_EQ(m->r.s, 0x0134);
    w65flat_destroy(m);

    m = mk(true, 0); /* to native mode: C takes the old E; M and X stay set */
    PROG(m, 0xFB);
    CHECK_EQ(w65flat_step(m), 2);
    CHECK(!m->r.e);
    CHECK_EQ(m->r.p, W65_M | W65_X | W65_C);
    w65flat_destroy(m);
}

/* Steps until PC leaves the instruction at $8000; returns the steps. */
static int run_move(w65flat_t *m, int *cycles) {
    int steps = 0;
    *cycles = 0;
    while (m->r.pc == 0x8000 && steps < 70000) {
        *cycles += w65flat_step(m);
        steps++;
    }
    return steps;
}

TEST(snes_w65_mvn_mvp) {
    int cyc;
    /* MVN dst=$56 src=$34, one byte (A = 0): 7 cycles, DBR = the destination bank, A ends at $FFFF. */
    w65flat_t *m = mk(false, 0);
    m->r.x = 0x1000;
    m->r.y = 0x2000;
    m->mem[0x341000] = 0xAA;
    PROG(m, 0x54, 0x56, 0x34);
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->mem[0x562000], 0xAA);
    CHECK_EQ(m->r.a, 0xFFFF);
    CHECK_EQ(m->r.x, 0x1001);
    CHECK_EQ(m->r.y, 0x2001);
    CHECK_EQ(m->r.dbr, 0x56);
    CHECK_EQ(m->r.pc, 0x8003);
    w65flat_destroy(m);

    /* Two bytes: the first step leaves PC on the instruction. MVP counts down. */
    m = mk(false, 0);
    m->r.a = 1;
    m->r.x = 0x1001;
    m->r.y = 0x2001;
    m->mem[0x341000] = 0x11;
    m->mem[0x341001] = 0x22;
    PROG(m, 0x44, 0x56, 0x34);
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->r.pc, 0x8000);
    CHECK_EQ(m->r.a, 0);
    CHECK_EQ(m->mem[0x562001], 0x22);
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->r.pc, 0x8003);
    CHECK_EQ(m->mem[0x562000], 0x11);
    CHECK_EQ(m->r.x, 0x0FFF);
    CHECK_EQ(m->r.y, 0x1FFF);
    w65flat_destroy(m);

    /* 8-bit index registers wrap at $FF. */
    m = mk(false, W65_X);
    m->r.a = 2;
    m->r.x = 0xFF;
    m->r.y = 0xFE;
    put(m, 0x3400FF, (const uint8_t[]){0x01}, 1);
    put(m, 0x340000, (const uint8_t[]){0x02, 0x03}, 2);
    PROG(m, 0x54, 0x56, 0x34);
    CHECK_EQ(run_move(m, &cyc), 3);
    CHECK_EQ(cyc, 21);
    CHECK_EQ(m->mem[0x5600FE], 0x01);
    CHECK_EQ(m->mem[0x5600FF], 0x02);
    CHECK_EQ(m->mem[0x560000], 0x03);
    CHECK_EQ(m->r.x, 0x02);
    CHECK_EQ(m->r.y, 0x01);
    w65flat_destroy(m);

    /* $10000 bytes (A = $FFFF): a whole bank, X and Y back where they started. */
    m = mk(false, 0);
    m->r.a = 0xFFFF;
    for (uint32_t i = 0; i < 0x10000; i++)
        m->mem[0x100000 + i] = (uint8_t)(i ^ i >> 8);
    PROG(m, 0x54, 0x20, 0x10);
    CHECK_EQ(run_move(m, &cyc), 0x10000);
    CHECK_EQ(cyc, 7 * 0x10000);
    CHECK(memcmp(m->mem + 0x200000, m->mem + 0x100000, 0x10000) == 0);
    CHECK_EQ(m->r.a, 0xFFFF);
    CHECK_EQ(m->r.x, 0);
    CHECK_EQ(m->r.y, 0);
    w65flat_destroy(m);
}

static w65flat_t *move4(void) {
    w65flat_t *m = mk(false, 0);
    m->r.a = 3;
    m->r.x = 0x1000;
    m->r.y = 0x2000;
    put(m, 0x341000, (const uint8_t[]){1, 2, 3, 4}, 4);
    PROG(m, 0x54, 0x56, 0x34);
    return m;
}

TEST(snes_w65_mvn_interruptible) {
    int cyc;
    w65flat_t *ref = move4();
    run_move(ref, &cyc);

    w65flat_t *m = move4();
    put16(m, 0x00FFEA, 0xC000);
    m->mem[0x00C000] = 0x40; /* RTI */
    w65flat_step(m);
    m->r.nmi_edge = true;
    CHECK_EQ(w65flat_step(m), 8); /* NMI entry, returning to the move */
    CHECK_EQ(m->r.pc, 0xC000);
    CHECK(!m->r.nmi_edge);
    CHECK_EQ(peek16(m, 0x0001EE), 0x8000);
    w65flat_step(m); /* RTI */
    CHECK_EQ(m->r.pc, 0x8000);
    run_move(m, &cyc);
    CHECK_EQ(m->r.pc, ref->r.pc);
    CHECK_EQ(m->r.a, ref->r.a);
    CHECK_EQ(m->r.x, ref->r.x);
    CHECK_EQ(m->r.y, ref->r.y);
    CHECK_EQ(m->r.dbr, ref->r.dbr);
    CHECK(memcmp(m->mem + 0x562000, ref->mem + 0x562000, 4) == 0);
    CHECK_EQ(m->mem[0x562003], 4);
    w65flat_destroy(m);
    w65flat_destroy(ref);
}

TEST(snes_w65_wai) {
    w65flat_t *m = mk(false, 0);
    put16(m, 0x00FFEA, 0xC000);
    PROG(m, 0xCB, 0xEA);
    CHECK_EQ(w65flat_step(m), 3);
    CHECK(m->r.wai);
    CHECK_EQ(m->r.pc, 0x8001);
    CHECK_EQ(w65flat_step(m), 0); /* nothing pending: costs nothing */
    CHECK_EQ(m->r.pc, 0x8001);
    m->r.nmi_edge = true;
    CHECK_EQ(w65flat_step(m), 8);
    CHECK(!m->r.wai);
    CHECK_EQ(m->r.pc, 0xC000);
    CHECK_EQ(peek16(m, 0x0001EE), 0x8001);
    w65flat_destroy(m);

    m = mk(false, 0); /* an IRQ with I clear wakes and enters */
    put16(m, 0x00FFEE, 0xD000);
    PROG(m, 0xCB, 0xEA);
    w65flat_step(m);
    m->r.irq_line = true;
    CHECK_EQ(w65flat_step(m), 8);
    CHECK_EQ(m->r.pc, 0xD000);
    w65flat_destroy(m);

    m = mk(false, W65_I); /* an IRQ with I set wakes without entry: the next instruction runs */
    put16(m, 0x00FFEE, 0xD000);
    PROG(m, 0xCB, 0xEA);
    w65flat_step(m);
    m->r.irq_line = true;
    CHECK_EQ(w65flat_step(m), 2);
    CHECK(!m->r.wai);
    CHECK_EQ(m->r.pc, 0x8002);
    w65flat_destroy(m);
}

TEST(snes_w65_stp) {
    w65flat_t *m = mk(false, 0);
    put16(m, 0x00FFFC, 0x9000);
    PROG(m, 0xDB, 0xEA);
    CHECK_EQ(w65flat_step(m), 3);
    CHECK(m->r.stp);
    m->r.nmi_edge = true;
    m->r.irq_line = true;
    CHECK_EQ(w65flat_step(m), 0); /* stopped until reset */
    CHECK_EQ(m->r.pc, 0x8001);
    w65flat_reset(m);
    CHECK(!m->r.stp);
    CHECK_EQ(m->r.pc, 0x9000);
    w65flat_destroy(m);
}

TEST(snes_w65_irq_delay) {
    /* CLI with an IRQ pending: the next instruction runs, then the IRQ enters. So for REP #$04 and PLP. */
    static const uint8_t progs[3][3] = {{0x58, 0xEA}, {0xC2, 0x04, 0xEA}, {0x28, 0xEA}};
    static const uint16_t after[3] = {0x8002, 0x8003, 0x8002};
    for (int i = 0; i < 3; i++) {
        w65flat_t *m = mk(false, W65_I);
        put16(m, 0x00FFEE, 0xD000);
        put(m, 0x008000, progs[i], 3);
        m->mem[0x0001F1] = 0; /* for PLP */
        m->r.irq_line = true;
        int polls = m->polls;
        w65flat_step(m);
        CHECK(!(m->r.p & W65_I));
        w65flat_step(m);
        CHECK_EQ(m->r.pc, after[i]);
        CHECK_EQ(w65flat_step(m), 8);
        CHECK_EQ(m->r.pc, 0xD000);
        CHECK_EQ(m->polls - polls, 3); /* the lines are sampled once a step */
        w65flat_destroy(m);
    }

    /* SEI, then an IRQ: none. */
    w65flat_t *m = mk(false, 0);
    put16(m, 0x00FFEE, 0xD000);
    PROG(m, 0x78, 0xEA);
    w65flat_step(m);
    m->r.irq_line = true;
    CHECK_EQ(w65flat_step(m), 2);
    CHECK_EQ(m->r.pc, 0x8002);
    w65flat_destroy(m);

    /* NMI does not wait after CLI. */
    m = mk(false, W65_I);
    put16(m, 0x00FFEA, 0xC000);
    PROG(m, 0x58, 0xEA);
    w65flat_step(m);
    m->r.nmi_edge = true;
    CHECK_EQ(w65flat_step(m), 8);
    CHECK_EQ(m->r.pc, 0xC000);
    w65flat_destroy(m);

    /* An IRQ in emulation mode: vector $FFFE, P pushed with bit 4 (B) clear, 7 cycles. */
    m = mk(true, 0);
    put16(m, 0x00FFFE, 0xD000);
    m->r.irq_line = true;
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->r.pc, 0xD000);
    CHECK_EQ(peek16(m, 0x0001EF), 0x8000);
    CHECK_EQ(m->mem[0x0001EE], W65_M);
    CHECK_EQ(m->r.p, W65_M | W65_X | W65_I);
    w65flat_destroy(m);

    /* NMI in emulation mode: vector $FFFA. */
    m = mk(true, 0);
    put16(m, 0x00FFFA, 0xC000);
    m->r.nmi_edge = true;
    CHECK_EQ(w65flat_step(m), 7);
    CHECK_EQ(m->r.pc, 0xC000);
    w65flat_destroy(m);
}

TEST(snes_w65_cycles_control) {
    /* The data sheet's cycles for each opcode of this task, native and emulation, from $00:8000 with flags clear
     * (MVN / MVP: one byte). */
    static const struct {
        uint8_t prog[4];
        int native, emulation;
    } t[] = {
        {{0x80, 0x10}, 3, 3},             /* BRA, no page crossed */
        {{0x82, 0x00, 0x00}, 4, 4},       /* BRL */
        {{0x4C, 0x00, 0x90}, 3, 3},       /* JMP abs */
        {{0x5C, 0x00, 0x90, 0x00}, 4, 4}, /* JML long */
        {{0x6C, 0x00, 0x10}, 5, 5},       /* JMP (abs) */
        {{0x7C, 0x00, 0x10}, 6, 6},       /* JMP (abs,X) */
        {{0xDC, 0x00, 0x10}, 6, 6},       /* JML [abs] */
        {{0x20, 0x00, 0x90}, 6, 6},       /* JSR abs */
        {{0xFC, 0x00, 0x10}, 8, 8},       /* JSR (abs,X) */
        {{0x22, 0x00, 0x90, 0x00}, 8, 8}, /* JSL */
        {{0x60}, 6, 6},                   /* RTS */
        {{0x6B}, 6, 6},                   /* RTL */
        {{0x40}, 7, 6},                   /* RTI */
        {{0x00, 0x00}, 8, 7},             /* BRK */
        {{0x02, 0x00}, 8, 7},             /* COP */
        {{0xFB}, 2, 2},                   /* XCE */
        {{0xCB}, 3, 3},                   /* WAI */
        {{0xDB}, 3, 3},                   /* STP */
        {{0x54, 0x00, 0x00}, 7, 7},       /* MVN */
        {{0x44, 0x00, 0x00}, 7, 7},       /* MVP */
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        for (int e = 0; e < 2; e++) {
            w65flat_t *m = mk(e, 0);
            put(m, 0x008000, t[i].prog, 4);
            int cyc = w65flat_step(m);
            if (cyc != (e ? t[i].emulation : t[i].native))
                fprintf(stderr, "  opcode %02X e=%d: %d cycles\n", t[i].prog[0], e, cyc);
            CHECK_EQ(cyc, e ? t[i].emulation : t[i].native);
            w65flat_destroy(m);
        }

    /* Interrupt entry: 8 native, 7 emulation. */
    for (int e = 0; e < 2; e++) {
        w65flat_t *m = mk(e, 0);
        m->r.nmi_edge = true;
        CHECK_EQ(w65flat_step(m), e ? 7 : 8);
        w65flat_destroy(m);
    }
}

/* The template's W65_VEC hook is left out here: an interrupt entry and reset jump to the vector as read (21b). */
TEST(snes_w65_vec_default) {
    w65flat_t *m = mk(false, 0);
    put16(m, 0x00FFEA, 0xC123);
    put16(m, 0x00FFEE, 0xC456);
    put16(m, 0x00FFFC, 0xC789);
    PROG(m, 0xEA, 0xEA);
    m->r.nmi_edge = true;
    w65flat_step(m);
    CHECK_EQ(m->r.pc, 0xC123);
    m->r.p &= (uint8_t)~W65_I;
    m->r.irq_line = true;
    w65flat_step(m);
    CHECK_EQ(m->r.pc, 0xC456);
    w65flat_reset(m);
    CHECK_EQ(m->r.pc, 0xC789);
    w65flat_destroy(m);
}
