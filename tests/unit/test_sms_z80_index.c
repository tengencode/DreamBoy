/* The Z80's IX / IY tables (DD / FD), DDCB / FDCB, SLL and the undocumented ED I/O forms. */
#include <string.h>

#include "smstestutil.h"
#include "test.h"

#define REG(s, r) sms_debug_reg(s, SMS_REG_##r)
#define SET(s, r, v) sms_debug_set_reg(s, SMS_REG_##r, v)
#define EXEC(s, ...) smstu_exec(s, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static sms_t *boot(void) {
    static const uint8_t nop = 0;
    return smstu_boot(SMS_CONSOLE_SMS, &nop, 1);
}

static void seed(sms_t *s, uint16_t hl) {
    SET(s, AF, 0x5A93), SET(s, BC, 0x1357), SET(s, DE, 0x2468), SET(s, HL, hl), SET(s, SP, 0xDF00);
    SET(s, IX, 0), SET(s, IY, 0);
}

/* The (HL) forms: LD r,(HL), LD (HL),r, LD (HL),n, INC / DEC (HL), the ALU on (HL). */
static bool mem_form(int op) {
    int x = op >> 6, y = op >> 3 & 7, z = op & 7;
    if (op == 0x76) return false;
    if (x == 1) return z == 6 || y == 6;
    if (x == 2) return z == 6;
    return x == 0 && y == 6 && (z == 4 || z == 5 || z == 6);
}

TEST(sms_z80_ix_iy) {
    static const int8_t disp[] = {-128, -1, 0, 127};
    static const uint8_t prefix[] = {0xDD, 0xFD};
    sms_t *a = boot(), *b = boot();
    for (int op = 0; op < 256; op++) {
        if (!mem_form(op)) continue;
        for (int pi = 0; pi < 2; pi++)
            for (int di = 0; di < 4; di++) {
                uint16_t addr = 0xC800;
                int8_t d = disp[di];
                a->ram[0x800] = b->ram[0x800] = 0x3C;
                seed(a, addr);
                seed(b, addr);
                SET(b, IX, 0x1111), SET(b, IY, 0x2222);
                if (pi == 0) SET(b, IX, (uint16_t)(addr - d));
                else SET(b, IY, (uint16_t)(addr - d));
                uint8_t ca[2] = {(uint8_t)op, 0x77}, cb[4] = {prefix[pi], (uint8_t)op, (uint8_t)d, 0x77};
                uint64_t ta = smstu_exec(a, ca, 2), tb = smstu_exec(b, cb, 4);
                if (REG(a, AF) != REG(b, AF) || REG(a, BC) != REG(b, BC) || REG(a, DE) != REG(b, DE) ||
                    REG(a, HL) != REG(b, HL) || a->ram[0x800] != b->ram[0x800])
                    fprintf(stderr, "  %02X %02X d=%d differs\n", prefix[pi], op, d);
                CHECK_EQ(REG(b, AF), REG(a, AF));
                CHECK_EQ(REG(b, BC), REG(a, BC));
                CHECK_EQ(REG(b, DE), REG(a, DE));
                CHECK_EQ(REG(b, HL), REG(a, HL));
                CHECK_EQ(b->ram[0x800], a->ram[0x800]);
                CHECK_EQ(REG(b, WZ), addr);
                CHECK_EQ(tb, ta + (op == 0x36 ? 9 : 12));
                CHECK_EQ(REG(b, PC), op == 0x36 ? 0xD004 : 0xD003);
            }
    }
    /* the HL forms: IX / IY in HL's place, 4 T-states more */
    static const uint8_t wide[] = {0x21, 0x22, 0x2A, 0x23, 0x2B, 0x09, 0x19, 0x29, 0x39, 0xE1, 0xE5, 0xE3, 0xF9};
    for (size_t i = 0; i < sizeof wide; i++)
        for (int pi = 0; pi < 2; pi++) {
            seed(a, 0x8421);
            seed(b, 0x0F0F);
            SET(a, SP, 0xC900), SET(b, SP, 0xC900);
            a->ram[0x900] = b->ram[0x900] = 0x34, a->ram[0x901] = b->ram[0x901] = 0x12;
            if (pi == 0) SET(b, IX, 0x8421);
            else SET(b, IY, 0x8421);
            uint8_t ca[3] = {wide[i], 0x10, 0xCA}, cb[4] = {prefix[pi], wide[i], 0x10, 0xCA};
            uint64_t ta = smstu_exec(a, ca, 3), tb = smstu_exec(b, cb, 4);
            uint16_t got = pi == 0 ? REG(b, IX) : REG(b, IY);
            if (got != REG(a, HL) || REG(a, AF) != REG(b, AF)) fprintf(stderr, "  %02X %02X differs\n", prefix[pi], wide[i]);
            CHECK_EQ(got, REG(a, HL));
            CHECK_EQ(REG(b, HL), 0x0F0F);
            CHECK_EQ(REG(b, AF), REG(a, AF));
            CHECK_EQ(REG(b, SP), REG(a, SP));
            CHECK_EQ(b->ram[0x900], a->ram[0x900]);
            CHECK_EQ(b->ram[0xA10], a->ram[0xA10]);
            CHECK_EQ(tb, ta + 4);
        }
    /* JP (IX) */
    SET(b, IX, 0x1234);
    CHECK_EQ(EXEC(b, 0xDD, 0xE9), 8);
    CHECK_EQ(REG(b, PC), 0x1234);
    /* the index wraps: IX = $FFFF, d = +1 reads $0000; IX = $0010, d = -128 reads $FF90 */
    SET(b, IX, 0xFFFF);
    EXEC(b, 0xDD, 0x7E, 0x01);
    CHECK_EQ(REG(b, AF) >> 8, 0xC3);
    b->ram[0x1F90] = 0x66;
    SET(b, IX, 0x0010);
    EXEC(b, 0xDD, 0x7E, 0x80);
    CHECK_EQ(REG(b, AF) >> 8, 0x66);
    /* prefixes leave EX DE,HL and EXX alone */
    SET(b, DE, 0x1111), SET(b, HL, 0x2222), SET(b, IX, 0x3333);
    CHECK_EQ(EXEC(b, 0xDD, 0xEB), 8);
    CHECK_EQ(REG(b, DE), 0x2222);
    CHECK_EQ(REG(b, IX), 0x3333);
    sms_destroy(a);
    sms_destroy(b);
}

TEST(sms_z80_ixh_ixl) {
    sms_t *s = boot();
    SET(s, IX, 0xA1B2), SET(s, IY, 0xC3D4), SET(s, BC, 0), SET(s, HL, 0x5555), SET(s, AF, 0);
    CHECK_EQ(EXEC(s, 0xDD, 0x44), 8); /* LD B,IXH */
    CHECK_EQ(REG(s, BC), 0xA100);
    CHECK_EQ(EXEC(s, 0xFD, 0x4D), 8); /* LD C,IYL */
    CHECK_EQ(REG(s, BC), 0xA1D4);
    CHECK_EQ(EXEC(s, 0xDD, 0x6C), 8); /* LD IXL,IXH */
    CHECK_EQ(REG(s, IX), 0xA1A1);
    CHECK_EQ(EXEC(s, 0xDD, 0x26, 0x42), 11); /* LD IXH,$42 */
    CHECK_EQ(REG(s, IX), 0x42A1);
    CHECK_EQ(EXEC(s, 0xDD, 0x24), 8); /* INC IXH */
    CHECK_EQ(REG(s, IX), 0x43A1);
    CHECK_EQ(EXEC(s, 0xFD, 0x2D), 8); /* DEC IYL */
    CHECK_EQ(REG(s, IY), 0xC3D3);
    SET(s, AF, 0x0100);
    CHECK_EQ(EXEC(s, 0xDD, 0x84), 8); /* ADD A,IXH */
    CHECK_EQ(REG(s, AF) >> 8, 0x44);
    CHECK_EQ(EXEC(s, 0xDD, 0x67), 8); /* LD IXH,A */
    CHECK_EQ(REG(s, IX), 0x44A1);
    CHECK_EQ(REG(s, HL), 0x5555);
    /* there is no LD IXH,IYL: DD then FD is the FD form, LD IYH,IYL */
    CHECK_EQ(EXEC(s, 0xDD, 0xFD, 0x65), 4);
    CHECK_EQ(smstu_step(s), 8);
    CHECK_EQ(REG(s, IY), 0xD3D3);
    CHECK_EQ(REG(s, IX), 0x44A1);
    /* LD H,(IX+d) loads the real H */
    s->ram[0x805] = 0x99;
    SET(s, IX, 0xC800);
    CHECK_EQ(EXEC(s, 0xDD, 0x66, 0x05), 19);
    CHECK_EQ(REG(s, HL), 0x9955);
    CHECK_EQ(REG(s, IX), 0xC800);
    sms_destroy(s);
}

TEST(sms_z80_ddcb) {
    sms_t *a = boot(), *b = boot();
    for (int op = 0; op < 256; op++)
        for (int pi = 0; pi < 2; pi++) {
            int x = op >> 6, z = op & 7;
            a->ram[0x810] = b->ram[0x810] = 0xA5;
            seed(a, 0xC810);
            seed(b, 0x7777);
            SET(a, AF, 0x5A01), SET(b, AF, 0x5A01);
            sms_debug_set_reg(b, pi ? SMS_REG_IY : SMS_REG_IX, 0xC800);
            uint8_t ca[2] = {0xCB, (uint8_t)((op & ~7) | 6)};
            uint8_t cb[4] = {pi ? 0xFD : 0xDD, 0xCB, 0x10, (uint8_t)op};
            smstu_exec(a, ca, 2);
            uint64_t t = smstu_exec(b, cb, 4);
            CHECK_EQ(t, x == 1 ? 20 : 23);
            CHECK_EQ(b->ram[0x810], a->ram[0x810]);
            CHECK_EQ(REG(b, WZ), 0xC810);
            if (x == 1) { /* BIT: X / Y from the address's high byte ($C8: X) */
                CHECK_EQ(REG(b, AF), (REG(a, AF) & ~0x28) | 0x08);
                CHECK_EQ(REG(b, BC), 0x1357);
                continue;
            }
            CHECK_EQ(REG(b, AF) & 0xFF, REG(a, AF) & 0xFF);
            if (z != 7) CHECK_EQ(REG(b, AF), REG(a, AF));
            /* the result is copied into the register the low bits name (the real H / L), unless 6 */
            uint8_t res = a->ram[0x810];
            if (z == 0) CHECK_EQ(REG(b, BC) >> 8, res);
            if (z == 4) CHECK_EQ(REG(b, HL) >> 8, res);
            if (z == 5) CHECK_EQ(REG(b, HL) & 0xFF, res);
            if (z == 7) CHECK_EQ(REG(b, AF) >> 8, res);
            if (z == 6) CHECK_EQ(REG(b, HL), 0x7777);
            CHECK_EQ(REG(b, PC), 0xD004);
        }
    sms_destroy(a);
    sms_destroy(b);
}

TEST(sms_z80_sll) {
    sms_t *s = boot();
    SET(s, AF, 0x8000);
    CHECK_EQ(EXEC(s, 0xCB, 0x37), 8); /* SLL A: shift left, bit 0 set */
    CHECK_EQ(REG(s, AF), 0x0101);
    CHECK_EQ(EXEC(s, 0xCB, 0x37), 8);
    CHECK_EQ(REG(s, AF), 0x0304);
    sms_destroy(s);
}

TEST(sms_z80_prefix_chains) {
    sms_t *s = boot();
    SET(s, R, 0), SET(s, IX, 0), SET(s, IY, 0);
    /* only the last prefix counts; each one before it is a step of its own (4 T-states) */
    CHECK_EQ(EXEC(s, 0xDD, 0xDD, 0xFD, 0x21, 0x34, 0x12), 4);
    CHECK_EQ(smstu_step(s), 4);
    CHECK_EQ(smstu_step(s), 14);
    CHECK_EQ(REG(s, IY), 0x1234);
    CHECK_EQ(REG(s, IX), 0);
    CHECK_EQ(REG(s, R), 4); /* every prefix is an opcode fetch */
    CHECK_EQ(REG(s, PC), 0xD006);
    /* no interrupt between the prefixes */
    SET(s, IM, 1);
    sms_z80_irq(s, 1);
    EXEC(s, 0xFB, 0xFD, 0xDD, 0x21, 0x78, 0x56); /* EI, then the chain: no interrupt inside it */
    CHECK_EQ(smstu_step(s), 4);
    CHECK_EQ(smstu_step(s), 14);
    CHECK_EQ(REG(s, IX), 0x5678);
    CHECK_EQ(REG(s, PC), 0xD006);
    CHECK_EQ(smstu_step(s), 13);
    CHECK_EQ(REG(s, PC), 0x0038);
    sms_z80_irq(s, 0);
    EXEC(s, 0xDD, 0xFD, 0x21, 0x00, 0x00);
    CHECK_EQ(REG(s, PC), 0xD001);
    sms_z80_nmi(s); /* nor an NMI */
    CHECK_EQ(smstu_step(s), 14);
    CHECK_EQ(smstu_step(s), 11);
    CHECK_EQ(REG(s, PC), 0x0066);
    /* a prefix before ED is a 4-T-state NOP */
    SET(s, AF, 0x0100);
    CHECK_EQ(EXEC(s, 0xDD, 0xED, 0x44), 12); /* NEG */
    CHECK_EQ(REG(s, AF) >> 8, 0xFF);
    sms_destroy(s);
}

TEST(sms_z80_ed_io_undocumented) {
    sms_t *s = boot();
    SET(s, BC, 0x123E), SET(s, AF, 0x7701), SET(s, HL, 0x4444); /* port $3E reads $FF */
    CHECK_EQ(EXEC(s, 0xED, 0x70), 12); /* IN (C): flags only (S Y X P/V from $FF, C kept) */
    CHECK_EQ(REG(s, AF), 0x77AD);
    CHECK_EQ(REG(s, HL), 0x4444);
    CHECK_EQ(REG(s, BC), 0x123E);
    CHECK_EQ(REG(s, WZ), 0x123F);
    CHECK_EQ(EXEC(s, 0xED, 0x71), 12); /* OUT (C),0 */
    CHECK_EQ(REG(s, AF), 0x77AD);
    sms_destroy(s);
}

/* Review Focus 4: memory full of prefixes still lets a frame end. */
TEST(sms_z80_prefix_flood) {
    static uint8_t code[0x7000];
    for (size_t i = 0; i < sizeof code; i++) code[i] = i & 1 ? 0xDD : 0xFD;
    sms_t *s = smstu_boot(SMS_CONSOLE_SMS, code, sizeof code);
    for (int i = 0; i < 0x2000; i++) s->ram[i] = 0xDD;
    sms_run_frame(s);
    CHECK(sms_debug_cycles(s) >= 192 * 228 && sms_debug_cycles(s) < 192 * 228 + 20);
    sms_destroy(s);
}
