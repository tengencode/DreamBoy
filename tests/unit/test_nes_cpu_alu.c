/* The 6502's arithmetic and flags, and the stable unofficial opcodes instr_test-v5 checks. Each case is one
 * instruction run from RAM at $0700 (its bytes: op, arg, $00) with the zero-page byte at $10. */
#include <stdio.h>

#include "nestestutil.h"
#include "test.h"

enum { C = 0x01, Z = 0x02, D = 0x08, U = 0x20, V = 0x40, N = 0x80 };

typedef struct {
    uint8_t op, arg;
    uint8_t a, x, y, m, p; /* before: the registers, the byte at $10, P */
    uint8_t A, X, Y, M, P; /* after */
    uint8_t cycles, len;   /* 0: not checked */
} case_t;

static void run_cases(const case_t *t, size_t count) {
    static const uint8_t nop = 0xEA;
    nes_t *n = nestu_boot(&nop, 1);
    for (size_t i = 0; i < count; i++, t++) {
        nes_debug_set_reg(n, NES_REG_A, t->a);
        nes_debug_set_reg(n, NES_REG_X, t->x);
        nes_debug_set_reg(n, NES_REG_Y, t->y);
        nes_debug_set_reg(n, NES_REG_P, t->p);
        n->ram[0x10] = t->m;
        const uint8_t code[3] = {t->op, t->arg, 0x00};
        uint64_t cycles = nestu_exec(n, code, 3);
        uint16_t a = nes_debug_reg(n, NES_REG_A), x = nes_debug_reg(n, NES_REG_X), y = nes_debug_reg(n, NES_REG_Y);
        uint16_t p = nes_debug_reg(n, NES_REG_P), pc = nes_debug_reg(n, NES_REG_PC);
        if (a != t->A || x != t->X || y != t->Y || n->ram[0x10] != t->M || p != t->P ||
            (t->cycles && cycles != t->cycles) || (t->len && pc != 0x700 + t->len)) {
            fprintf(stderr, "  case %zu (%02X %02X): A %02X X %02X Y %02X $10 %02X P %02X, %llu cycles, PC %04X\n", i,
                    t->op, t->arg, a, x, y, n->ram[0x10], p, (unsigned long long)cycles, pc);
            test_fail();
        }
    }
    nes_destroy(n);
}

TEST(nes_cpu_alu_flags) {
    static const case_t cases[] = {
        /* op   arg   a     x     y     m     p         A     X     Y     M     P             cyc len */
        {0x69, 0x01, 0x7F, 0, 0, 0, U, /**/ 0x80, 0, 0, 0, U | N | V, 2, 2}, /* ADC */
        {0x69, 0x01, 0xFF, 0, 0, 0, U, /**/ 0x00, 0, 0, 0, U | Z | C, 0, 0},
        {0x69, 0xFF, 0x80, 0, 0, 0, U, /**/ 0x7F, 0, 0, 0, U | V | C, 0, 0},
        {0x69, 0x00, 0x00, 0, 0, 0, U | C, /**/ 0x01, 0, 0, 0, U, 0, 0},
        {0x69, 0x00, 0x7F, 0, 0, 0, U | C, /**/ 0x80, 0, 0, 0, U | N | V, 0, 0},
        {0x69, 0x50, 0x50, 0, 0, 0, U | D, /**/ 0xA0, 0, 0, 0, U | D | N | V, 0, 0}, /* D does nothing */
        {0x65, 0x10, 0x01, 0, 0, 0x02, U, /**/ 0x03, 0, 0, 0x02, U, 3, 2},
        {0xE9, 0x01, 0x80, 0, 0, 0, U | C, /**/ 0x7F, 0, 0, 0, U | V | C, 2, 2}, /* SBC */
        {0xE9, 0x01, 0x00, 0, 0, 0, U | C, /**/ 0xFF, 0, 0, 0, U | N, 0, 0},
        {0xE9, 0x05, 0x05, 0, 0, 0, U | C, /**/ 0x00, 0, 0, 0, U | Z | C, 0, 0},
        {0xE9, 0x05, 0x05, 0, 0, 0, U, /**/ 0xFF, 0, 0, 0, U | N, 0, 0},
        {0xE9, 0xFF, 0x7F, 0, 0, 0, U | C, /**/ 0x80, 0, 0, 0, U | N | V, 0, 0},
        {0xE9, 0x10, 0x50, 0, 0, 0, U | D | C, /**/ 0x40, 0, 0, 0, U | D | C, 0, 0},
        {0x29, 0x0F, 0xF0, 0, 0, 0, U | V | C, /**/ 0x00, 0, 0, 0, U | V | C | Z, 2, 2}, /* AND */
        {0x29, 0x80, 0xF0, 0, 0, 0, U, /**/ 0x80, 0, 0, 0, U | N, 0, 0},
        {0x09, 0x00, 0x00, 0, 0, 0, U | N, /**/ 0x00, 0, 0, 0, U | Z, 2, 2}, /* ORA */
        {0x09, 0x80, 0x01, 0, 0, 0, U, /**/ 0x81, 0, 0, 0, U | N, 0, 0},
        {0x49, 0xFF, 0xFF, 0, 0, 0, U, /**/ 0x00, 0, 0, 0, U | Z, 2, 2}, /* EOR */
        {0x49, 0xF0, 0x0F, 0, 0, 0, U, /**/ 0xFF, 0, 0, 0, U | N, 0, 0},
        {0xC9, 0x40, 0x40, 0, 0, 0, U, /**/ 0x40, 0, 0, 0, U | Z | C, 2, 2}, /* CMP */
        {0xC9, 0x41, 0x40, 0, 0, 0, U, /**/ 0x40, 0, 0, 0, U | N, 0, 0},
        {0xC9, 0x40, 0x41, 0, 0, 0, U | N, /**/ 0x41, 0, 0, 0, U | C, 0, 0},
        {0xC9, 0x80, 0x00, 0, 0, 0, U | V, /**/ 0x00, 0, 0, 0, U | V | N, 0, 0},
        {0xE0, 0xFF, 0, 0xFF, 0, 0, U, /**/ 0, 0xFF, 0, 0, U | Z | C, 2, 2}, /* CPX */
        {0xE4, 0x10, 0, 0x10, 0, 0x20, U, /**/ 0, 0x10, 0, 0x20, U | N, 3, 2},
        {0xC0, 0x01, 0, 0, 0x00, 0, U, /**/ 0, 0, 0x00, 0, U | N, 2, 2}, /* CPY */
        {0xE8, 0, 0, 0xFF, 0, 0, U, /**/ 0, 0x00, 0, 0, U | Z, 2, 1},    /* INX */
        {0xCA, 0, 0, 0x00, 0, 0, U, /**/ 0, 0xFF, 0, 0, U | N, 2, 1},    /* DEX */
        {0xC8, 0, 0, 0, 0x7F, 0, U, /**/ 0, 0, 0x80, 0, U | N, 2, 1},    /* INY */
        {0x88, 0, 0, 0, 0x01, 0, U, /**/ 0, 0, 0x00, 0, U | Z, 2, 1},    /* DEY */
        {0xE6, 0x10, 0, 0, 0, 0xFF, U, /**/ 0, 0, 0, 0x00, U | Z, 5, 2}, /* INC */
        {0xC6, 0x10, 0, 0, 0, 0x00, U, /**/ 0, 0, 0, 0xFF, U | N, 5, 2}, /* DEC */
        {0x0A, 0, 0x80, 0, 0, 0, U, /**/ 0x00, 0, 0, 0, U | Z | C, 2, 1}, /* ASL A */
        {0x0A, 0, 0x40, 0, 0, 0, U | C, /**/ 0x80, 0, 0, 0, U | N, 0, 0},
        {0x4A, 0, 0x01, 0, 0, 0, U, /**/ 0x00, 0, 0, 0, U | Z | C, 2, 1}, /* LSR A */
        {0x4A, 0, 0x80, 0, 0, 0, U | C, /**/ 0x40, 0, 0, 0, U, 0, 0},
        {0x2A, 0, 0x80, 0, 0, 0, U, /**/ 0x00, 0, 0, 0, U | Z | C, 2, 1}, /* ROL A */
        {0x2A, 0, 0x40, 0, 0, 0, U | C, /**/ 0x81, 0, 0, 0, U | N, 0, 0},
        {0x6A, 0, 0x01, 0, 0, 0, U, /**/ 0x00, 0, 0, 0, U | Z | C, 2, 1}, /* ROR A */
        {0x6A, 0, 0x00, 0, 0, 0, U | C, /**/ 0x80, 0, 0, 0, U | N, 0, 0},
        {0x06, 0x10, 0, 0, 0, 0xC0, U, /**/ 0, 0, 0, 0x80, U | N | C, 5, 2}, /* ASL zp */
        {0x46, 0x10, 0, 0, 0, 0x01, U, /**/ 0, 0, 0, 0x00, U | Z | C, 5, 2}, /* LSR zp */
        {0x26, 0x10, 0, 0, 0, 0x80, U, /**/ 0, 0, 0, 0x00, U | Z | C, 5, 2}, /* ROL zp */
        {0x66, 0x10, 0, 0, 0, 0x02, U | C, /**/ 0, 0, 0, 0x81, U | N, 5, 2}, /* ROR zp */
        {0x24, 0x10, 0x01, 0, 0, 0xC0, U, /**/ 0x01, 0, 0, 0xC0, U | Z | N | V, 3, 2}, /* BIT */
        {0x24, 0x10, 0xC0, 0, 0, 0x40, U, /**/ 0xC0, 0, 0, 0x40, U | V, 0, 0},
        {0x24, 0x10, 0x00, 0, 0, 0x00, U | N | V, /**/ 0x00, 0, 0, 0x00, U | Z, 0, 0},
        {0xAA, 0, 0x80, 0, 0, 0, U, /**/ 0x80, 0x80, 0, 0, U | N, 2, 1}, /* TAX */
        {0x8A, 0, 0x80, 0x00, 0, 0, U, /**/ 0x00, 0x00, 0, 0, U | Z, 2, 1}, /* TXA */
        {0xA8, 0, 0x01, 0, 0, 0, U | Z, /**/ 0x01, 0, 0x01, 0, U, 2, 1},  /* TAY */
        {0x98, 0, 0x01, 0, 0x90, 0, U, /**/ 0x90, 0, 0x90, 0, U | N, 2, 1}, /* TYA */
        {0x18, 0, 0, 0, 0, 0, U | C, /**/ 0, 0, 0, 0, U, 2, 1},          /* CLC */
        {0x38, 0, 0, 0, 0, 0, U, /**/ 0, 0, 0, 0, U | C, 2, 1},          /* SEC */
        {0xB8, 0, 0, 0, 0, 0, U | V, /**/ 0, 0, 0, 0, U, 2, 1},          /* CLV */
        {0xF8, 0, 0, 0, 0, 0, U, /**/ 0, 0, 0, 0, U | D, 2, 1},          /* SED */
        {0xD8, 0, 0, 0, 0, 0, U | D, /**/ 0, 0, 0, 0, U, 2, 1},          /* CLD */
    };
    run_cases(cases, sizeof cases / sizeof cases[0]);
}

TEST(nes_cpu_unofficial) {
    static const case_t cases[] = {
        /* op   arg   a     x     y     m     p         A     X     Y     M     P             cyc len */
        {0xA7, 0x10, 0, 0, 0, 0x80, U, /**/ 0x80, 0x80, 0, 0x80, U | N, 3, 2},       /* LAX zp */
        {0xAF, 0x10, 0, 0, 0, 0x00, U, /**/ 0x00, 0x00, 0, 0x00, U | Z, 4, 3},       /* LAX abs ($0010) */
        {0x87, 0x10, 0xF0, 0x3C, 0, 0, U | N, /**/ 0xF0, 0x3C, 0, 0x30, U | N, 3, 2}, /* SAX zp */
        {0x8F, 0x10, 0xF0, 0x3C, 0, 0, U, /**/ 0xF0, 0x3C, 0, 0x30, U, 4, 3},         /* SAX abs */
        {0xC7, 0x10, 0x40, 0, 0, 0x41, U, /**/ 0x40, 0, 0, 0x40, U | Z | C, 5, 2},   /* DCP */
        {0xE7, 0x10, 0x20, 0, 0, 0x0F, U | C, /**/ 0x10, 0, 0, 0x10, U | C, 5, 2},   /* ISC */
        {0x07, 0x10, 0x02, 0, 0, 0x81, U, /**/ 0x02, 0, 0, 0x02, U | C, 5, 2},       /* SLO */
        {0x27, 0x10, 0xFF, 0, 0, 0x81, U, /**/ 0x02, 0, 0, 0x02, U | C, 5, 2},       /* RLA */
        {0x47, 0x10, 0x01, 0, 0, 0x03, U, /**/ 0x00, 0, 0, 0x01, U | Z | C, 5, 2},   /* SRE */
        {0x67, 0x10, 0x01, 0, 0, 0x02, U | C, /**/ 0x82, 0, 0, 0x81, U | N, 5, 2},   /* RRA */
        {0x0F, 0x10, 0x00, 0, 0, 0x40, U, /**/ 0x80, 0, 0, 0x80, U | N, 6, 3},       /* SLO abs */
        {0x0B, 0x80, 0xFF, 0, 0, 0, U, /**/ 0x80, 0, 0, 0, U | N | C, 2, 2},          /* ANC */
        {0x2B, 0x7F, 0xFF, 0, 0, 0, U | C, /**/ 0x7F, 0, 0, 0, U, 2, 2},
        {0x4B, 0x03, 0xFF, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U | C, 2, 2},              /* ALR */
        {0x6B, 0xFF, 0xFF, 0, 0, 0, U | C, /**/ 0xFF, 0, 0, 0, U | N | C, 2, 2},      /* ARR */
        {0x6B, 0xFF, 0x40, 0, 0, 0, U, /**/ 0x20, 0, 0, 0, U | V, 2, 2},
        {0xCB, 0x10, 0xF0, 0x3C, 0, 0, U, /**/ 0xF0, 0x20, 0, 0, U | C, 2, 2},        /* AXS */
        {0xCB, 0x31, 0xF0, 0x3C, 0, 0, U | C, /**/ 0xF0, 0xFF, 0, 0, U | N, 2, 2},
        {0xEB, 0x01, 0x80, 0, 0, 0, U | C, /**/ 0x7F, 0, 0, 0, U | V | C, 2, 2},      /* SBC #, the other one */
        {0x1A, 0x10, 0x01, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U, 2, 1},                  /* NOPs: 1, 2 and 3 bytes */
        {0x80, 0x10, 0x01, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U, 2, 2},
        {0x04, 0x10, 0x01, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U, 3, 2},
        {0x14, 0x10, 0x01, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U, 4, 2},
        {0x0C, 0x10, 0x01, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U, 4, 3},
        {0x1C, 0x10, 0x01, 0, 0, 0, U, /**/ 0x01, 0, 0, 0, U, 4, 3},
    };
    run_cases(cases, sizeof cases / sizeof cases[0]);

    /* The NOPs read their operand like the instructions they sit among. */
    static const uint8_t nop = 0xEA;
    nes_t *n = nestu_boot(&nop, 1);
    static const uint8_t nop_abs[] = {0x0C, 0x34, 0x02}, nop_abs_x[] = {0x1C, 0xF0, 0x02}, nop_zp[] = {0x44, 0x10};
    nestu_log_on(n);
    nestu_exec(n, nop_abs, 3);
    CHECK_EQ(nestu_logged, 4);
    CHECK_EQ(nestu_log[3].addr, 0x0234);
    nes_debug_set_reg(n, NES_REG_X, 0x20);
    nestu_log_on(n);
    CHECK_EQ(nestu_exec(n, nop_abs_x, 3), 5);
    CHECK_EQ(nestu_log[3].addr, 0x0210);
    CHECK_EQ(nestu_log[4].addr, 0x0310);
    nestu_log_on(n);
    nestu_exec(n, nop_zp, 2);
    CHECK_EQ(nestu_logged, 3);
    CHECK_EQ(nestu_log[2].addr, 0x0010);
    n->debug_hook = NULL;
    nes_destroy(n);
}
