/* The Z80's arithmetic and its flags, the undocumented bits 3 and 5 (X, Y) included, as "The Undocumented Z80
 * Documented" gives them. Flags: S $80, Z $40, Y $20, H $10, X $08, P/V $04, N $02, C $01. */
#include "smstestutil.h"
#include "test.h"

#define REG(s, r) sms_debug_reg(s, SMS_REG_##r)
#define SET(s, r, v) sms_debug_set_reg(s, SMS_REG_##r, v)

static sms_t *boot(void) {
    static const uint8_t nop = 0;
    return smstu_boot(SMS_CONSOLE_SMS, &nop, 1);
}

typedef struct {
    uint8_t code[3];
    uint16_t af_in, bc_in, hl_in; /* before */
    uint16_t af_out, other_out;   /* after: AF, and BC (the CB rotates on B) or HL (the 16-bit ones) */
} alu_case_t;

static void run_cases(const alu_case_t *c, size_t n, int other) {
    sms_t *s = boot();
    for (size_t i = 0; i < n; i++) {
        SET(s, AF, c[i].af_in), SET(s, BC, c[i].bc_in), SET(s, HL, c[i].hl_in);
        size_t len = c[i].code[0] == 0xED || c[i].code[0] == 0xCB || (c[i].code[0] & 0xC7) == 0xC6 ? 2 : 1;
        smstu_exec(s, c[i].code, len);
        uint16_t o = other == 'B' ? REG(s, BC) : other == 'H' ? REG(s, HL) : 0;
        if (REG(s, AF) != c[i].af_out || o != c[i].other_out)
            fprintf(stderr, "  case %u (%02X %02X): AF %04X other %04X\n", (unsigned)i, c[i].code[0], c[i].code[1],
                    REG(s, AF), o);
        CHECK_EQ(REG(s, AF), c[i].af_out);
        CHECK_EQ(o, c[i].other_out);
    }
    sms_destroy(s);
}

TEST(sms_z80_alu_flags) {
    static const alu_case_t eight[] = {
        {{0xC6, 0x01}, 0x7F00, 0, 0, 0x8094, 0}, /* ADD 0x7F+1: S H V */
        {{0xC6, 0x01}, 0xFF00, 0, 0, 0x0051, 0}, /* 0xFF+1: Z H C */
        {{0xC6, 0x01}, 0x0E00, 0, 0, 0x0F08, 0}, /* X from the result */
        {{0xC6, 0x18}, 0x1000, 0, 0, 0x2828, 0}, /* X and Y */
        {{0xCE, 0x00}, 0x7F01, 0, 0, 0x8094, 0}, /* ADC with carry in */
        {{0xCE, 0x00}, 0xFF01, 0, 0, 0x0051, 0},
        {{0xD6, 0x01}, 0x8000, 0, 0, 0x7F3E, 0}, /* SUB 0x80-1: Y X H V N */
        {{0xD6, 0x01}, 0x0000, 0, 0, 0xFFBB, 0}, /* 0-1: S Y X H N C */
        {{0xD6, 0x05}, 0x0500, 0, 0, 0x0042, 0}, /* Z N */
        {{0xDE, 0x00}, 0x0001, 0, 0, 0xFFBB, 0}, /* SBC 0-0-1 */
        {{0xFE, 0x28}, 0x0000, 0, 0, 0x00BB, 0}, /* CP: X / Y from the operand, A kept */
        {{0xFE, 0x01}, 0x8000, 0, 0, 0x8016, 0},
        {{0xE6, 0x28}, 0xFF00, 0, 0, 0x283C, 0}, /* AND: H, parity */
        {{0xE6, 0x0F}, 0xF000, 0, 0, 0x0054, 0},
        {{0xEE, 0x7F}, 0xFF00, 0, 0, 0x8080, 0}, /* XOR */
        {{0xF6, 0x02}, 0x0100, 0, 0, 0x0304, 0}, /* OR */
        {{0x3C}, 0x7F01, 0, 0, 0x8095, 0},       /* INC A: S H V, C kept */
        {{0x3C}, 0xFF00, 0, 0, 0x0050, 0},
        {{0x3D}, 0x8001, 0, 0, 0x7F3F, 0},       /* DEC A: Y X H V N, C kept */
        {{0x3D}, 0x0100, 0, 0, 0x0042, 0},
        {{0xED, 0x44}, 0x8000, 0, 0, 0x8087, 0}, /* NEG */
        {{0xED, 0x44}, 0x0100, 0, 0, 0xFFBB, 0},
        {{0xED, 0x44}, 0x0000, 0, 0, 0x0042, 0},
        {{0x2F}, 0x55C5, 0, 0, 0xAAFF, 0},       /* CPL */
        {{0x37}, 0x2800, 0, 0, 0x2829, 0},       /* SCF: X / Y from A */
        {{0x37}, 0x28D6, 0, 0, 0x28ED, 0},
        {{0x3F}, 0x0001, 0, 0, 0x0010, 0},       /* CCF: H = the old C */
        {{0x3F}, 0xFF00, 0, 0, 0xFF29, 0},
        {{0x07}, 0x81C4, 0, 0, 0x03C5, 0},       /* RLCA */
        {{0x0F}, 0x0100, 0, 0, 0x8001, 0},       /* RRCA */
        {{0x17}, 0x8000, 0, 0, 0x0001, 0},       /* RLA */
        {{0x17}, 0x1401, 0, 0, 0x2928, 0},
        {{0x1F}, 0x0101, 0, 0, 0x8001, 0},       /* RRA */
        {{0x27}, 0x0A00, 0, 0, 0x1010, 0},       /* DAA (the full table below) */
    };
    run_cases(eight, sizeof eight / sizeof eight[0], 0);
    static const alu_case_t rot[] = {
        {{0xCB, 0x00}, 0, 0x8000, 0, 0x0001, 0x0100}, /* RLC B */
        {{0xCB, 0x08}, 0, 0x0100, 0, 0x0081, 0x8000}, /* RRC B */
        {{0xCB, 0x10}, 0, 0x8000, 0, 0x0045, 0x0000}, /* RL B */
        {{0xCB, 0x18}, 1, 0x0100, 0, 0x0081, 0x8000}, /* RR B, carry in */
        {{0xCB, 0x20}, 0, 0xC000, 0, 0x0081, 0x8000}, /* SLA B */
        {{0xCB, 0x28}, 0, 0x8100, 0, 0x0085, 0xC000}, /* SRA B */
        {{0xCB, 0x38}, 0, 0x0100, 0, 0x0045, 0x0000}, /* SRL B */
        {{0xCB, 0x00}, 0, 0x2C00, 0, 0x0008, 0x5800}, /* RLC B = 0x58: X */
    };
    run_cases(rot, sizeof rot / sizeof rot[0], 'B');
    static const alu_case_t wide[] = {
        {{0x09}, 0x00C4, 0x0001, 0x0FFF, 0x00D4, 0x1000}, /* ADD HL,BC: H; S Z P/V kept */
        {{0x09}, 0x0000, 0x0001, 0xFFFF, 0x0011, 0x0000}, /* H C */
        {{0x09}, 0x0000, 0x0100, 0x2700, 0x0028, 0x2800}, /* X / Y from the high byte */
        {{0xED, 0x4A}, 0x0001, 0x0000, 0x7FFF, 0x0094, 0x8000}, /* ADC HL,BC: S H V */
        {{0xED, 0x4A}, 0x0001, 0x0000, 0xFFFF, 0x0051, 0x0000}, /* Z H C */
        {{0xED, 0x42}, 0x0000, 0x0001, 0x8000, 0x003E, 0x7FFF}, /* SBC HL,BC */
        {{0xED, 0x42}, 0x0001, 0x0000, 0x0000, 0x00BB, 0xFFFF},
    };
    run_cases(wide, sizeof wide / sizeof wide[0], 'H');
    /* RLD / RRD */
    sms_t *s = boot();
    s->ram[0] = 0x34;
    SET(s, HL, 0xC000), SET(s, AF, 0x1201);
    CHECK_EQ(smstu_exec(s, (const uint8_t[]){0xED, 0x6F}, 2), 18);
    CHECK_EQ(REG(s, AF), 0x1301);
    CHECK_EQ(s->ram[0], 0x42);
    CHECK_EQ(REG(s, WZ), 0xC001);
    s->ram[0] = 0x34;
    SET(s, AF, 0x1200);
    CHECK_EQ(smstu_exec(s, (const uint8_t[]){0xED, 0x67}, 2), 18);
    CHECK_EQ(REG(s, AF), 0x1404);
    CHECK_EQ(s->ram[0], 0x23);
    sms_destroy(s);
}

static int parity_even(uint8_t v) {
    int n = 0;
    for (int i = 0; i < 8; i++) n += v >> i & 1;
    return !(n & 1);
}

/* DAA, worked out row by row from the paper's tables (section 4.7): the number added or taken away, the new C and
 * the new H, from C, the high nibble, H and the low nibble. */
static void daa_expect(uint8_t a, int n, int h, int c, uint8_t *a_out, uint8_t *f_out) {
    int hi = a >> 4, lo = a & 15, diff, c2, h2;
    if (!c && hi <= 9 && !h && lo <= 9) diff = 0x00;
    else if (!c && hi <= 9 && h && lo <= 9) diff = 0x06;
    else if (!c && hi <= 8 && lo >= 10) diff = 0x06;
    else if (!c && hi >= 10 && !h && lo <= 9) diff = 0x60;
    else if (c && !h && lo <= 9) diff = 0x60;
    else if (c && h && lo <= 9) diff = 0x66;
    else if (c && lo >= 10) diff = 0x66;
    else if (!c && hi >= 9 && lo >= 10) diff = 0x66;
    else diff = 0x66; /* !c, hi >= 10, h, lo <= 9 */
    if (c) c2 = 1;
    else c2 = !((hi <= 9 && lo <= 9) || (hi <= 8 && lo >= 10));
    if (!n) h2 = lo >= 10;
    else h2 = h && lo <= 5;
    uint8_t r = (uint8_t)(n ? a - diff : a + diff);
    *a_out = r;
    *f_out = (uint8_t)((r & 0xA8) | (r ? 0 : 0x40) | (h2 ? 0x10 : 0) | (parity_even(r) ? 0x04 : 0) | (n ? 0x02 : 0) |
                       c2);
}

TEST(sms_z80_daa_table) {
    sms_t *s = boot();
    for (int a = 0; a < 256; a++)
        for (int fl = 0; fl < 8; fl++) {
            int n = fl & 1, h = fl >> 1 & 1, c = fl >> 2 & 1;
            uint8_t ea, ef;
            daa_expect((uint8_t)a, n, h, c, &ea, &ef);
            SET(s, AF, (uint16_t)(a << 8 | (n ? 0x02 : 0) | (h ? 0x10 : 0) | c));
            smstu_exec(s, (const uint8_t[]){0x27}, 1);
            if (REG(s, AF) != (ea << 8 | ef))
                fprintf(stderr, "  DAA A=%02X N=%d H=%d C=%d: %04X, want %02X%02X\n", a, n, h, c, REG(s, AF), ea, ef);
            CHECK_EQ(REG(s, AF), ea << 8 | ef);
        }
    sms_destroy(s);
}
