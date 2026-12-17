/* The Z80: loads, BIT / SET / RES, the block instructions, the T-states of every main, CB and ED opcode, R. Timings
 * and flags from "The Undocumented Z80 Documented" (Sean Young) and the "memptr" notes it cites. */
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

/* SMS Power!'s BIOS pages ("BIOS", "BIOSes") list no register values for the hand-over to a game; the stack is
 * where the BIOS leaves it ($DFF0) and the mode is IM 1. Every other register: 0. */
TEST(sms_z80_power_on) {
    sms_t *s = boot();
    CHECK_EQ(REG(s, PC), 0x0000);
    CHECK_EQ(REG(s, SP), 0xDFF0);
    CHECK_EQ(REG(s, IM), 1);
    CHECK_EQ(REG(s, IFF1), 0);
    CHECK_EQ(REG(s, IFF2), 0);
    static const int zero[] = {SMS_REG_AF, SMS_REG_BC, SMS_REG_DE, SMS_REG_HL, SMS_REG_IX, SMS_REG_IY,
                               SMS_REG_AF2, SMS_REG_BC2, SMS_REG_DE2, SMS_REG_HL2, SMS_REG_I, SMS_REG_R,
                               SMS_REG_WZ};
    for (size_t i = 0; i < sizeof zero / sizeof zero[0]; i++) CHECK_EQ(sms_debug_reg(s, zero[i]), 0);
    CHECK_EQ(sms_debug_cycles(s), 0);
    CHECK_EQ(smstu_step(s), 10); /* JP $0100 */
    CHECK_EQ(REG(s, PC), 0x0100);
    /* sms_reset powers on again */
    SET(s, BC, 0x1234);
    sms_reset(s);
    CHECK_EQ(REG(s, PC), 0);
    CHECK_EQ(REG(s, BC), 0);
    CHECK_EQ(sms_debug_cycles(s), 0);
    sms_destroy(s);
}

TEST(sms_z80_loads) {
    sms_t *s = boot();
    SET(s, BC, 0x1234);
    SET(s, AF, 0x0000);
    CHECK_EQ(EXEC(s, 0x78), 4); /* LD A,B */
    CHECK_EQ(REG(s, AF) >> 8, 0x12);
    CHECK_EQ(EXEC(s, 0x51), 4); /* LD D,C */
    CHECK_EQ(REG(s, DE) >> 8, 0x34);
    CHECK_EQ(EXEC(s, 0x2E, 0x99), 7); /* LD L,$99 */
    CHECK_EQ(REG(s, HL) & 0xFF, 0x99);
    SET(s, HL, 0xC010);
    CHECK_EQ(EXEC(s, 0x36, 0x5A), 10); /* LD (HL),$5A */
    CHECK_EQ(sms_debug_peek(s, 0xC010), 0x5A);
    CHECK_EQ(EXEC(s, 0x46), 7); /* LD B,(HL) */
    CHECK_EQ(REG(s, BC) >> 8, 0x5A);
    CHECK_EQ(EXEC(s, 0x71), 7); /* LD (HL),C */
    CHECK_EQ(sms_debug_peek(s, 0xC010), 0x34);
    SET(s, BC, 0xC010);
    CHECK_EQ(EXEC(s, 0x0A), 7); /* LD A,(BC) */
    CHECK_EQ(REG(s, AF) >> 8, 0x34);
    CHECK_EQ(REG(s, WZ), 0xC011);
    SET(s, DE, 0xC020);
    CHECK_EQ(EXEC(s, 0x12), 7); /* LD (DE),A */
    CHECK_EQ(sms_debug_peek(s, 0xC020), 0x34);
    CHECK_EQ(REG(s, WZ), 0x3421);
    CHECK_EQ(EXEC(s, 0x32, 0x30, 0xC0), 13); /* LD ($C030),A */
    CHECK_EQ(sms_debug_peek(s, 0xC030), 0x34);
    CHECK_EQ(REG(s, WZ), 0x3431);
    CHECK_EQ(EXEC(s, 0x3A, 0x10, 0xC0), 13); /* LD A,($C010) */
    CHECK_EQ(REG(s, WZ), 0xC011);
    CHECK_EQ(EXEC(s, 0x01, 0xCD, 0xAB), 10); /* LD BC,$ABCD */
    CHECK_EQ(REG(s, BC), 0xABCD);
    CHECK_EQ(EXEC(s, 0x31, 0x00, 0xDF), 10); /* LD SP,$DF00 */
    CHECK_EQ(REG(s, SP), 0xDF00);
    SET(s, HL, 0x1122);
    CHECK_EQ(EXEC(s, 0x22, 0x40, 0xC0), 16); /* LD ($C040),HL */
    CHECK_EQ(sms_debug_peek(s, 0xC040), 0x22);
    CHECK_EQ(sms_debug_peek(s, 0xC041), 0x11);
    CHECK_EQ(EXEC(s, 0xED, 0x4B, 0x40, 0xC0), 20); /* LD BC,($C040) */
    CHECK_EQ(REG(s, BC), 0x1122);
    CHECK_EQ(REG(s, WZ), 0xC041);
    SET(s, DE, 0x3344);
    CHECK_EQ(EXEC(s, 0xED, 0x53, 0x42, 0xC0), 20); /* LD ($C042),DE */
    CHECK_EQ(EXEC(s, 0x2A, 0x42, 0xC0), 16); /* LD HL,($C042) */
    CHECK_EQ(REG(s, HL), 0x3344);
    CHECK_EQ(EXEC(s, 0xED, 0x7B, 0x40, 0xC0), 20); /* LD SP,($C040) */
    CHECK_EQ(REG(s, SP), 0x1122);
    CHECK_EQ(EXEC(s, 0xF9), 6); /* LD SP,HL */
    CHECK_EQ(REG(s, SP), 0x3344);
    /* PUSH / POP */
    SET(s, SP, 0xDF00);
    SET(s, BC, 0xBEEF);
    CHECK_EQ(EXEC(s, 0xC5), 11); /* PUSH BC */
    CHECK_EQ(REG(s, SP), 0xDEFE);
    CHECK_EQ(sms_debug_peek(s, 0xDEFF), 0xBE);
    CHECK_EQ(sms_debug_peek(s, 0xDEFE), 0xEF);
    CHECK_EQ(EXEC(s, 0xF1), 10); /* POP AF */
    CHECK_EQ(REG(s, AF), 0xBEEF);
    CHECK_EQ(REG(s, SP), 0xDF00);
    /* EX / EXX / EX (SP),HL */
    SET(s, AF, 0x1111), SET(s, AF2, 0x2222);
    CHECK_EQ(EXEC(s, 0x08), 4); /* EX AF,AF' */
    CHECK_EQ(REG(s, AF), 0x2222);
    CHECK_EQ(REG(s, AF2), 0x1111);
    SET(s, BC, 1), SET(s, DE, 2), SET(s, HL, 3), SET(s, BC2, 4), SET(s, DE2, 5), SET(s, HL2, 6);
    CHECK_EQ(EXEC(s, 0xD9), 4); /* EXX */
    CHECK_EQ(REG(s, BC), 4); CHECK_EQ(REG(s, DE), 5); CHECK_EQ(REG(s, HL), 6);
    CHECK_EQ(REG(s, BC2), 1); CHECK_EQ(REG(s, DE2), 2); CHECK_EQ(REG(s, HL2), 3);
    CHECK_EQ(EXEC(s, 0xEB), 4); /* EX DE,HL */
    CHECK_EQ(REG(s, DE), 6); CHECK_EQ(REG(s, HL), 5);
    SET(s, SP, 0xC050);
    SET(s, HL, 0x5566);
    EXEC(s, 0x22, 0x50, 0xC0);
    SET(s, HL, 0xA1B2);
    CHECK_EQ(EXEC(s, 0xE3), 19); /* EX (SP),HL */
    CHECK_EQ(REG(s, HL), 0x5566);
    CHECK_EQ(REG(s, WZ), 0x5566);
    CHECK_EQ(sms_debug_peek(s, 0xC050), 0xB2);
    CHECK_EQ(sms_debug_peek(s, 0xC051), 0xA1);
    /* I and R */
    SET(s, AF, 0x8000);
    CHECK_EQ(EXEC(s, 0xED, 0x47), 9); /* LD I,A */
    CHECK_EQ(REG(s, I), 0x80);
    SET(s, AF, 0x0001);
    SET(s, IFF2, 1);
    CHECK_EQ(EXEC(s, 0xED, 0x57), 9); /* LD A,I: S, P/V = IFF2, C kept */
    CHECK_EQ(REG(s, AF), 0x8085);
    SET(s, IFF2, 0);
    SET(s, AF, 0x0000);
    SET(s, R, 0);
    CHECK_EQ(EXEC(s, 0xED, 0x5F), 9); /* LD A,R: R counted the two fetches; P/V = IFF2 = 0 */
    CHECK_EQ(REG(s, AF), 0x0200);
    SET(s, AF, 0x2800);
    CHECK_EQ(EXEC(s, 0xED, 0x4F), 9); /* LD R,A */
    CHECK_EQ(REG(s, R), 0x28);
    sms_destroy(s);
}

TEST(sms_z80_cb_bit) {
    sms_t *s = boot();
    SET(s, AF, 0x8001);
    CHECK_EQ(EXEC(s, 0xCB, 0x7F), 8); /* BIT 7,A: set -> S, H, C kept */
    CHECK_EQ(REG(s, AF) & 0xFF, 0x91);
    SET(s, AF, 0);
    SET(s, BC, 0x2800);
    CHECK_EQ(EXEC(s, 0xCB, 0x40), 8); /* BIT 0,B: clear -> Z, P/V, H; X / Y from B */
    CHECK_EQ(REG(s, AF) & 0xFF, 0x7C);
    /* BIT n,(HL): X / Y from WZ's high byte */
    EXEC(s, 0x3A, 0xFF, 0x27); /* LD A,($27FF): WZ = $2800 */
    SET(s, HL, 0xC000);
    SET(s, AF, 0);
    CHECK_EQ(EXEC(s, 0xCB, 0x46), 12); /* BIT 0,(HL) */
    CHECK_EQ(REG(s, AF) & 0xFF, 0x7C);
    SET(s, HL, 0xC7FF);
    SET(s, BC, 0);
    EXEC(s, 0x09); /* ADD HL,BC: WZ = $C800 */
    SET(s, AF, 0);
    EXEC(s, 0xCB, 0x46);
    CHECK_EQ(REG(s, AF) & 0xFF, 0x5C);
    /* SET / RES */
    SET(s, HL, 0xC100);
    CHECK_EQ(EXEC(s, 0xCB, 0xDE), 15); /* SET 3,(HL) */
    CHECK_EQ(sms_debug_peek(s, 0xC100), 0x08);
    CHECK_EQ(EXEC(s, 0xCB, 0x9E), 15); /* RES 3,(HL) */
    CHECK_EQ(sms_debug_peek(s, 0xC100), 0x00);
    SET(s, BC, 0);
    SET(s, AF, 0x00FF);
    CHECK_EQ(EXEC(s, 0xCB, 0xF9), 8); /* SET 7,C */
    CHECK_EQ(REG(s, BC), 0x0080);
    CHECK_EQ(EXEC(s, 0xCB, 0xB9), 8); /* RES 7,C */
    CHECK_EQ(REG(s, BC), 0x0000);
    CHECK_EQ(REG(s, AF), 0x00FF); /* flags untouched */
    sms_destroy(s);
}

TEST(sms_z80_block) {
    sms_t *s = boot();
    /* LDI: X / Y from A + the byte moved (bits 3 and 1) */
    s->ram[0] = 0x08;
    SET(s, HL, 0xC000), SET(s, DE, 0xC100), SET(s, BC, 2), SET(s, AF, 0x02C1);
    CHECK_EQ(EXEC(s, 0xED, 0xA0), 16);
    CHECK_EQ(sms_debug_peek(s, 0xC100), 0x08);
    CHECK_EQ(REG(s, HL), 0xC001); CHECK_EQ(REG(s, DE), 0xC101); CHECK_EQ(REG(s, BC), 1);
    CHECK_EQ(REG(s, AF) & 0xFF, 0xED);
    /* LDIR: 21 T-states while it repeats, 16 for the last */
    s->ram[0x200] = 1, s->ram[0x201] = 2, s->ram[0x202] = 3;
    SET(s, HL, 0xC200), SET(s, DE, 0xC300), SET(s, BC, 3), SET(s, AF, 0);
    CHECK_EQ(EXEC(s, 0xED, 0xB0), 21);
    CHECK_EQ(REG(s, PC), 0xD000);
    CHECK_EQ(REG(s, WZ), 0xD001);
    CHECK_EQ(smstu_step(s), 21);
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(REG(s, PC), 0xD002);
    CHECK_EQ(REG(s, BC), 0);
    CHECK_EQ(REG(s, AF) & 0x04, 0);
    CHECK_EQ(sms_debug_peek(s, 0xC302), 3);
    /* LDD / LDDR */
    SET(s, HL, 0xC202), SET(s, DE, 0xC402), SET(s, BC, 3);
    CHECK_EQ(EXEC(s, 0xED, 0xB8), 21);
    smstu_step(s);
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(sms_debug_peek(s, 0xC400), 1);
    CHECK_EQ(REG(s, HL), 0xC1FF);
    CHECK_EQ(REG(s, DE), 0xC3FF);
    SET(s, HL, 0xC202), SET(s, DE, 0xC502), SET(s, BC, 5);
    CHECK_EQ(EXEC(s, 0xED, 0xA8), 16); /* LDD */
    CHECK_EQ(sms_debug_peek(s, 0xC502), 3);
    CHECK_EQ(REG(s, HL), 0xC201);
    /* CPI: X / Y from A - byte - H */
    s->ram[0x600] = 0x01;
    SET(s, HL, 0xC600), SET(s, BC, 2), SET(s, AF, 0x1000);
    CHECK_EQ(EXEC(s, 0xED, 0xA1), 16);
    CHECK_EQ(REG(s, AF), 0x103E);
    CHECK_EQ(REG(s, HL), 0xC601); CHECK_EQ(REG(s, BC), 1);
    /* CPIR: stops on the match */
    s->ram[0x700] = 1, s->ram[0x701] = 5, s->ram[0x702] = 9;
    SET(s, HL, 0xC700), SET(s, BC, 3), SET(s, AF, 0x0500);
    CHECK_EQ(EXEC(s, 0xED, 0xB1), 21);
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(REG(s, BC), 1);
    CHECK_EQ(REG(s, HL), 0xC702);
    CHECK_EQ(REG(s, AF) & 0x44, 0x44); /* Z and P/V */
    /* CPD */
    SET(s, HL, 0xC702), SET(s, BC, 1), SET(s, AF, 0x0900);
    CHECK_EQ(EXEC(s, 0xED, 0xA9), 16);
    CHECK_EQ(REG(s, HL), 0xC701);
    CHECK_EQ(REG(s, AF) & 0x44, 0x40);
    /* INI: an unmapped port reads $FF here */
    SET(s, HL, 0xC800), SET(s, BC, 0x0100), SET(s, AF, 0);
    CHECK_EQ(EXEC(s, 0xED, 0xA2), 16);
    CHECK_EQ(sms_debug_peek(s, 0xC800), 0xFF);
    CHECK_EQ(REG(s, BC), 0x0000);
    CHECK_EQ(REG(s, HL), 0xC801);
    CHECK_EQ(REG(s, AF) & 0xFF, 0x57);
    CHECK_EQ(REG(s, WZ), 0x0101);
    /* OUTI */
    s->ram[0x900] = 0x80;
    SET(s, HL, 0xC900), SET(s, BC, 0x0201), SET(s, AF, 0);
    CHECK_EQ(EXEC(s, 0xED, 0xA3), 16);
    CHECK_EQ(REG(s, BC), 0x0101);
    CHECK_EQ(REG(s, HL), 0xC901);
    CHECK_EQ(REG(s, AF) & 0xFF, 0x06);
    CHECK_EQ(REG(s, WZ), 0x0102);
    /* OTIR / INIR / INDR / OTDR repeat while B is not 0 */
    SET(s, HL, 0xC900), SET(s, BC, 0x0201);
    CHECK_EQ(EXEC(s, 0xED, 0xB3), 21);
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(REG(s, BC), 0x0001);
    SET(s, HL, 0xCA00), SET(s, BC, 0x0200);
    CHECK_EQ(EXEC(s, 0xED, 0xB2), 21);
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(REG(s, HL), 0xCA02);
    SET(s, HL, 0xCA10), SET(s, BC, 0x0200);
    CHECK_EQ(EXEC(s, 0xED, 0xBA), 21); /* INDR */
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(REG(s, HL), 0xCA0E);
    SET(s, HL, 0xCA10), SET(s, BC, 0x0200);
    CHECK_EQ(EXEC(s, 0xED, 0xBB), 21); /* OTDR */
    CHECK_EQ(smstu_step(s), 16);
    CHECK_EQ(REG(s, HL), 0xCA0E);
    CHECK_EQ(EXEC(s, 0xED, 0xAA), 16); /* IND */
    CHECK_EQ(EXEC(s, 0xED, 0xAB), 16); /* OUTD */
    sms_destroy(s);
}

/* T-states with F = 0 and B = 2 (even conditions true, DJNZ taken); conditional ones again in alt_t with F = $FF
 * and B = 1. The prefixes (CB, DD, ED, FD) have their own tables. */
static const uint8_t main_t[256] = {
    4, 10, 7, 6, 4, 4, 7, 4, 4, 11, 7, 6, 4, 4, 7, 4,           /* 0x */
    13, 10, 7, 6, 4, 4, 7, 4, 12, 11, 7, 6, 4, 4, 7, 4,         /* 1x */
    12, 10, 16, 6, 4, 4, 7, 4, 7, 11, 16, 6, 4, 4, 7, 4,        /* 2x */
    12, 10, 13, 6, 11, 11, 10, 4, 7, 11, 13, 6, 4, 4, 7, 4,     /* 3x */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* 4x */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* 5x */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* 6x */
    7, 7, 7, 7, 7, 7, 4, 7, 4, 4, 4, 4, 4, 4, 7, 4,             /* 7x */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* 8x */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* 9x */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* Ax */
    4, 4, 4, 4, 4, 4, 7, 4, 4, 4, 4, 4, 4, 4, 7, 4,             /* Bx */
    11, 10, 10, 10, 17, 11, 7, 11, 5, 10, 10, 0, 10, 17, 7, 11, /* Cx */
    11, 10, 10, 11, 17, 11, 7, 11, 5, 4, 10, 11, 10, 0, 7, 11,  /* Dx */
    11, 10, 10, 19, 17, 11, 7, 11, 5, 4, 10, 4, 10, 0, 7, 11,   /* Ex */
    11, 10, 10, 4, 17, 11, 7, 11, 5, 6, 10, 4, 10, 0, 7, 11,    /* Fx */
};
static const struct {
    uint8_t op, t;
} alt_t[] = {
    {0x10, 8}, {0x20, 7}, {0x28, 12}, {0x30, 7}, {0x38, 12}, {0xC0, 5}, {0xC8, 11}, {0xD0, 5}, {0xD8, 11},
    {0xE0, 5}, {0xE8, 11}, {0xF0, 5}, {0xF8, 11}, {0xC4, 10}, {0xCC, 17}, {0xD4, 10}, {0xDC, 17}, {0xE4, 10},
    {0xEC, 17}, {0xF4, 10}, {0xFC, 17},
};

static uint64_t timed(sms_t *s, const uint8_t *code, size_t n, uint16_t af, uint16_t bc) {
    SET(s, AF, af), SET(s, BC, bc), SET(s, SP, 0xDF00), SET(s, HL, 0xC000), SET(s, IFF1, 0), SET(s, IFF2, 0);
    return smstu_exec(s, code, n);
}

static uint8_t ed_t(int op) {
    int x = op >> 6, y = op >> 3 & 7, z = op & 7;
    if (x == 2) return z <= 3 && y >= 4 ? 16 : 8;
    if (x != 1) return 8;
    static const uint8_t col[8] = {12, 12, 15, 20, 8, 14, 8, 0};
    if (z < 7) return col[z];
    return y < 4 ? 9 : y < 6 ? 18 : 8; /* LD I,A / R,A / A,I / A,R; RRD / RLD; two NOPs */
}

TEST(sms_z80_cycles_table) {
    sms_t *s = boot();
    for (int op = 0; op < 256; op++) {
        if (!main_t[op]) continue;
        uint8_t code[4] = {(uint8_t)op, 0x00, 0xC0, 0};
        uint64_t t = timed(s, code, 4, 0x0000, 0x0200);
        if (t != main_t[op]) fprintf(stderr, "  opcode %02X: %llu\n", op, (unsigned long long)t);
        CHECK_EQ(t, main_t[op]);
    }
    for (size_t i = 0; i < sizeof alt_t / sizeof alt_t[0]; i++) {
        uint8_t code[4] = {alt_t[i].op, 0x00, 0xC0, 0};
        uint64_t t = timed(s, code, 4, 0x00FF, 0x0100);
        if (t != alt_t[i].t) fprintf(stderr, "  opcode %02X (F=$FF): %llu\n", alt_t[i].op, (unsigned long long)t);
        CHECK_EQ(t, alt_t[i].t);
    }
    for (int op = 0; op < 256; op++) {
        uint8_t code[2] = {0xCB, (uint8_t)op};
        uint64_t want = (op & 7) != 6 ? 8 : (op >> 6) == 1 ? 12 : 15;
        uint64_t t = timed(s, code, 2, 0, 0);
        if (t != want) fprintf(stderr, "  CB %02X: %llu\n", op, (unsigned long long)t);
        CHECK_EQ(t, want);
    }
    for (int op = 0; op < 256; op++) {
        uint8_t code[4] = {0xED, (uint8_t)op, 0x00, 0xC0};
        /* BC = 1 (LD / CP) or B = 1 (IN / OUT): the block instructions end at once (16) */
        uint64_t t = timed(s, code, 4, 0, (op & 3) <= 1 ? 0x0001 : 0x0100);
        if (t != ed_t(op)) fprintf(stderr, "  ED %02X: %llu\n", op, (unsigned long long)t);
        CHECK_EQ(t, ed_t(op));
    }
    sms_destroy(s);
}

TEST(sms_z80_r_register) {
    sms_t *s = boot();
    SET(s, R, 0);
    EXEC(s, 0x00);
    CHECK_EQ(REG(s, R), 1);
    EXEC(s, 0xCB, 0x00);
    CHECK_EQ(REG(s, R), 3);
    EXEC(s, 0xED, 0x44);
    CHECK_EQ(REG(s, R), 5);
    SET(s, AF, 0x8500);
    EXEC(s, 0xED, 0x4F); /* LD R,A */
    CHECK_EQ(REG(s, R), 0x85);
    for (int i = 0; i < 200; i++) EXEC(s, 0x00);
    CHECK_EQ(REG(s, R), 0x80 | ((0x05 + 200) & 0x7F)); /* bit 7 kept */
    sms_destroy(s);
}
