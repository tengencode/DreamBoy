/* The Super FX's opcodes, each with its result and flags, and the ROM and RAM buffers (the 21b plan's Task 3). The
 * expected values are worked out here from fullsnes's definitions ("SNES Cart GSU-n CPU MOV / ALU / ROM-RAM / JMP and
 * Prefix Opcodes", "GSU-n Other Caches"), in plain signed and unsigned arithmetic. Each program runs at $00:8100 with
 * a STOP behind it. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

enum { Z = 0x02, CY = 0x04, SG = 0x08, OV = 0x10, FLAGS = 0x1E };

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define G(s) snes_debug_gsu(s)

static const uint16_t edges[] = {0x0000, 0x0001, 0x007F, 0x0080, 0x00FF, 0x7FFF, 0x8000, 0xFFFF};
#define NEDGE (sizeof edges / sizeof edges[0])

static void setr(snes_t *s, unsigned n, uint16_t v) {
    W(0x3000 + n * 2, (uint8_t)v);
    W(0x3001 + n * 2, (uint8_t)(v >> 8));
}

/* Runs the bytes with a STOP and a NOP behind them, from the flags given. */
static void run_at(snes_t *s, uint16_t at, unsigned flags, const uint8_t *code, size_t n) {
    uint8_t buf[64];
    memcpy(buf, code, n);
    buf[n] = 0x00, buf[n + 1] = 0x01;
    snestu_gsu_code(s, at, buf, n + 2);
    W(0x3030, (uint8_t)flags);
    snestu_gsu_exec(s, 0x00, at, 2);
}
#define RUN(flags, ...) \
    do { \
        static const uint8_t code_[] = {__VA_ARGS__}; \
        run_at(s, 0x8100, (flags), code_, sizeof code_); \
    } while (0)

static unsigned sz(uint16_t v) {
    return (v & 0x8000 ? SG : 0) | (v ? 0 : Z);
}

/* Sum or difference as the definitions give them: carry = no borrow, overflow = the signed result out of range. */
static unsigned addsub(bool sub, uint16_t a, uint16_t b, unsigned c, uint16_t *out) {
    long u = sub ? (long)a - b - (1 - (long)c) : (long)a + b + c;
    long sg = sub ? (long)(int16_t)a - (int16_t)b - (1 - (long)c) : (long)(int16_t)a + (int16_t)b + c;
    *out = (uint16_t)u;
    return sz(*out) | ((sub ? u >= 0 : u > 0xFFFF) ? CY : 0) | (sg < -32768 || sg > 32767 ? OV : 0);
}

TEST(snes_gsu_alu) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    int bad = 0;
    for (size_t i = 0; i < NEDGE; i++)
        for (size_t j = 0; j < NEDGE; j++)
            for (unsigned c = 0; c < 2; c++) {
                uint16_t a = edges[i], b = edges[j], want;
                unsigned k = b & 15, f, fin = c ? CY : 0;
                uint8_t imm[2][2] = {{0x3E, (uint8_t)(0x50 | k)}, {0x3F, (uint8_t)(0x50 | k)}};
                uint8_t subi[2] = {0x3E, (uint8_t)(0x60 | k)};
#define CASE(expect_r0, ...) \
    do { \
        setr(s, 0, a), setr(s, 1, b); \
        RUN(fin, __VA_ARGS__); \
        if (G(s)->r[0] != (expect_r0) || (G(s)->sfr & FLAGS) != f) bad++; \
    } while (0)
                f = addsub(false, a, b, 0, &want);
                CASE(want, 0x51); /* ADD R1 */
                f = addsub(false, a, b, c, &want);
                CASE(want, 0x3D, 0x51); /* ADC R1 */
                f = addsub(true, a, b, 1, &want);
                CASE(want, 0x61); /* SUB R1 */
                f = addsub(true, a, b, c, &want);
                CASE(want, 0x3D, 0x61); /* SBC R1 */
                f = addsub(true, a, b, 1, &want);
                CASE(a, 0x3F, 0x61); /* CMP R1: the flags only */
#undef CASE
                setr(s, 0, a), f = addsub(false, a, (uint16_t)k, 0, &want);
                run_at(s, 0x8100, fin, imm[0], 2); /* ADD #k */
                if (G(s)->r[0] != want || (G(s)->sfr & FLAGS) != f) bad++;
                setr(s, 0, a), f = addsub(false, a, (uint16_t)k, c, &want);
                run_at(s, 0x8100, fin, imm[1], 2); /* ADC #k */
                if (G(s)->r[0] != want || (G(s)->sfr & FLAGS) != f) bad++;
                setr(s, 0, a), f = addsub(true, a, (uint16_t)k, 1, &want);
                run_at(s, 0x8100, fin, subi, 2); /* SUB #k */
                if (G(s)->r[0] != want || (G(s)->sfr & FLAGS) != f) bad++;
            }
    CHECK_EQ(bad, 0);
    /* Worked by hand: $7FFF + 1 overflows; $8000 - 1 overflows with no borrow; 0 - 1 borrows. */
    setr(s, 0, 0x7FFF), setr(s, 1, 1);
    RUN(0, 0x51);
    CHECK_EQ(G(s)->r[0], 0x8000);
    CHECK_EQ(G(s)->sfr & FLAGS, SG | OV);
    setr(s, 0, 0x8000), setr(s, 1, 1);
    RUN(0, 0x61);
    CHECK_EQ(G(s)->r[0], 0x7FFF);
    CHECK_EQ(G(s)->sfr & FLAGS, CY | OV);
    setr(s, 0, 0), setr(s, 1, 1);
    RUN(CY, 0x61);
    CHECK_EQ(G(s)->r[0], 0xFFFF);
    CHECK_EQ(G(s)->sfr & FLAGS, SG);
    /* Source and destination from the prefixes: FROM R2; TO R3; ADD R1. */
    setr(s, 1, 5), setr(s, 2, 7), setr(s, 3, 0), setr(s, 0, 0x1111);
    RUN(0, 0xB2, 0x13, 0x51);
    CHECK_EQ(G(s)->r[3], 12);
    CHECK_EQ(G(s)->r[0], 0x1111);
    snes_destroy(s);
}

TEST(snes_gsu_logic) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    int bad = 0;
    for (size_t i = 0; i < NEDGE; i++)
        for (size_t j = 0; j < NEDGE; j++) {
            uint16_t a = edges[i], b = edges[j], k = b & 15 ? b & 15 : 9;
            const struct {
                uint8_t code[2];
                size_t n;
                uint16_t want;
            } ops[] = {
                {{0x71}, 1, a & b},                              /* AND R1 */
                {{0x3D, 0x71}, 2, a & (uint16_t)~b},             /* BIC R1 */
                {{0x3E, (uint8_t)(0x70 | k)}, 2, a & k},         /* AND #k */
                {{0x3F, (uint8_t)(0x70 | k)}, 2, a & (uint16_t)~k}, /* BIC #k */
                {{0xC1}, 1, a | b},                              /* OR R1 */
                {{0x3D, 0xC1}, 2, a ^ b},                        /* XOR R1 */
                {{0x3E, (uint8_t)(0xC0 | k)}, 2, a | k},         /* OR #k */
                {{0x3F, (uint8_t)(0xC0 | k)}, 2, a ^ k},         /* XOR #k */
                {{0x4F}, 1, (uint16_t)~a},                       /* NOT */
            };
            for (size_t o = 0; o < sizeof ops / sizeof ops[0]; o++)
                for (unsigned keep = 0; keep <= (CY | OV); keep += CY | OV) { /* CY and OV stay as they were */
                    setr(s, 0, a), setr(s, 1, b);
                    run_at(s, 0x8100, keep, ops[o].code, ops[o].n);
                    if (G(s)->r[0] != ops[o].want || (G(s)->sfr & FLAGS) != (sz(ops[o].want) | keep)) bad++;
                }
        }
    CHECK_EQ(bad, 0);
    snes_destroy(s);
}

TEST(snes_gsu_shifts) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    int bad = 0;
    for (size_t i = 0; i < NEDGE; i++)
        for (unsigned c = 0; c < 2; c++) {
            uint16_t a = edges[i];
            uint16_t asr = (uint16_t)((a >> 1) | (a & 0x8000));
            const struct {
                uint8_t code[2];
                size_t n;
                uint16_t want;
                unsigned f; /* beside S and Z from the result */
                bool no_s;
            } ops[] = {
                {{0x03}, 1, a >> 1, a & 1 ? CY : 0, true},                              /* LSR: S cleared */
                {{0x96}, 1, asr, a & 1 ? CY : 0, false},                                /* ASR */
                {{0x04}, 1, (uint16_t)(a << 1 | c), a & 0x8000 ? CY : 0, false},        /* ROL through the carry */
                {{0x97}, 1, (uint16_t)(a >> 1 | c << 15), a & 1 ? CY : 0, false},       /* ROR through the carry */
                {{0x3D, 0x96}, 2, a == 0xFFFF ? 0 : asr, a & 1 ? CY : 0, false},        /* DIV2: -1 gives 0 */
            };
            for (size_t o = 0; o < sizeof ops / sizeof ops[0]; o++)
                for (unsigned ov = 0; ov <= OV; ov += OV) {
                    setr(s, 0, a);
                    run_at(s, 0x8100, (c ? CY : 0) | ov, ops[o].code, ops[o].n);
                    unsigned f = (ops[o].no_s ? sz(ops[o].want) & Z : sz(ops[o].want)) | ops[o].f | ov;
                    if (G(s)->r[0] != ops[o].want || (G(s)->sfr & FLAGS) != f) bad++;
                }
            /* INC R1 / DEC R1: S and Z from the register, CY and OV kept. */
            setr(s, 1, a);
            RUN(c ? CY | OV : 0, 0xD1);
            if (G(s)->r[1] != (uint16_t)(a + 1) || (G(s)->sfr & FLAGS) != (sz((uint16_t)(a + 1)) | (c ? CY | OV : 0))) bad++;
            setr(s, 1, a);
            RUN(c ? CY | OV : 0, 0xE1);
            if (G(s)->r[1] != (uint16_t)(a - 1) || (G(s)->sfr & FLAGS) != (sz((uint16_t)(a - 1)) | (c ? CY | OV : 0))) bad++;
        }
    CHECK_EQ(bad, 0);
    setr(s, 0, 0xFFFF);
    RUN(0, 0x3D, 0x96); /* DIV2 of -1 */
    CHECK_EQ(G(s)->r[0], 0);
    CHECK_EQ(G(s)->sfr & FLAGS, Z | CY);
    setr(s, 14, 0x00FF);
    RUN(0, 0xDE); /* INC R14 */
    CHECK_EQ(G(s)->r[14], 0x0100);
    snes_destroy(s);
}

TEST(snes_gsu_bytes) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    int bad = 0;
    for (size_t i = 0; i < NEDGE; i++) {
        uint16_t a = edges[i] ^ 0x1200;
        uint16_t lob = a & 0xFF, hib = a >> 8;
        const struct {
            uint8_t op;
            uint16_t want;
            unsigned f;
        } ops[] = {
            {0x4D, (uint16_t)(a << 8 | a >> 8), sz((uint16_t)(a << 8 | a >> 8))}, /* SWAP */
            {0x95, (uint16_t)(int8_t)a, sz((uint16_t)(int8_t)a)},                 /* SEX */
            {0x9E, lob, (lob & 0x80 ? SG : 0) | (lob ? 0 : Z)},                   /* LOB: S from bit 7 */
            {0xC0, hib, (hib & 0x80 ? SG : 0) | (hib ? 0 : Z)},                   /* HIB: S from bit 7 */
        };
        for (size_t o = 0; o < 4; o++) {
            setr(s, 0, a);
            run_at(s, 0x8100, CY | OV, &ops[o].op, 1);
            if (G(s)->r[0] != ops[o].want || (G(s)->sfr & FLAGS) != (ops[o].f | CY | OV)) bad++;
        }
    }
    CHECK_EQ(bad, 0);
    /* MERGE: R7's high byte and R8's high byte; each flag from its own mask, Z set when the masked bits are NOT 0. */
    static const struct {
        uint16_t r7, r8, want;
        unsigned f;
    } m[] = {{0x12FF, 0x34FF, 0x1234, CY | Z},   /* & 8080 = 0, & C0C0 = 0, & E0E0 = 0020, & F0F0 = 1030 */
             {0x00AA, 0x00BB, 0x0000, 0},
             {0x8000, 0x0000, 0x8000, SG | OV | CY | Z},
             {0x0F00, 0x0F00, 0x0F0F, 0},
             {0x4000, 0x1000, 0x4010, OV | CY | Z},
             {0x0000, 0x8000, 0x0080, SG | OV | CY | Z}};
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) {
        setr(s, 7, m[i].r7), setr(s, 8, m[i].r8);
        RUN(i & 1 ? FLAGS : 0, 0x70);
        CHECK_EQ(G(s)->r[0], m[i].want);
        CHECK_EQ(G(s)->sfr & FLAGS, m[i].f);
    }
    snes_destroy(s);
}

TEST(snes_gsu_mult) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    int bad = 0;
    for (size_t i = 0; i < NEDGE; i++)
        for (size_t j = 0; j < NEDGE; j++) {
            uint16_t a = edges[i], b = edges[j], k = b & 15, want;
            uint8_t imm[2][2] = {{0x3E, (uint8_t)(0x80 | k)}, {0x3F, (uint8_t)(0x80 | k)}};
#define CASE(w, f, ...) \
    do { \
        setr(s, 0, a), setr(s, 1, b), setr(s, 6, b), setr(s, 4, 0x5555); \
        RUN(CY | OV, __VA_ARGS__); \
        if (G(s)->r[0] != (w) || (G(s)->sfr & FLAGS) != (f)) bad++; \
    } while (0)
            want = (uint16_t)((int8_t)a * (int8_t)b);
            CASE(want, sz(want) | CY | OV, 0x81); /* MULT R1: signed 8 x 8 */
            want = (uint16_t)((a & 0xFF) * (b & 0xFF));
            CASE(want, sz(want) | CY | OV, 0x3D, 0x81); /* UMULT R1 */
            long p = (long)(int16_t)a * (int16_t)b;
            want = (uint16_t)((unsigned long)p >> 16);
            CASE(want, sz(want) | (p & 0x8000 ? CY : 0) | OV, 0x9F); /* FMULT: CY = bit 15 of the product */
            if (G(s)->r[4] != 0x5555) bad++;
            CASE(want, sz(want) | (p & 0x8000 ? CY : 0) | OV, 0x3D, 0x9F); /* LMULT: R4 = the low word */
            if (G(s)->r[4] != (uint16_t)p) bad++;
#undef CASE
            setr(s, 0, a), want = (uint16_t)((int8_t)a * (int)k);
            run_at(s, 0x8100, 0, imm[0], 2); /* MULT #k */
            if (G(s)->r[0] != want || (G(s)->sfr & FLAGS) != sz(want)) bad++;
            setr(s, 0, a), want = (uint16_t)((a & 0xFF) * k);
            run_at(s, 0x8100, 0, imm[1], 2); /* UMULT #k */
            if (G(s)->r[0] != want || (G(s)->sfr & FLAGS) != sz(want)) bad++;
        }
    CHECK_EQ(bad, 0);
    /* Dreg = R4: LMULT leaves the high word there (the low word is lost); FMULT writes R4 like any register
     * (fullsnes has it "reportedly" unchanged; PeterLemon's FMULT program, checked on the console, expects the write). */
    setr(s, 0, 0x4000), setr(s, 6, 0x0006), setr(s, 4, 0x5555);
    RUN(0, 0x14, 0x3D, 0x9F); /* TO R4; LMULT: $4000 x 6 = $0001:8000 */
    CHECK_EQ(G(s)->r[4], 0x0001);
    CHECK_EQ(G(s)->sfr & FLAGS, CY);
    setr(s, 4, 0x5555);
    RUN(0, 0x14, 0x9F); /* TO R4; FMULT */
    CHECK_EQ(G(s)->r[4], 0x0001);
    CHECK_EQ(G(s)->sfr & FLAGS, CY);
    snes_destroy(s);
}

TEST(snes_gsu_moves) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* MOVE R2,R1 = WITH R1; TO R2: no flags. */
    setr(s, 1, 0x80FF), setr(s, 2, 0);
    RUN(FLAGS, 0x21, 0x12);
    CHECK_EQ(G(s)->r[2], 0x80FF);
    CHECK_EQ(G(s)->sfr & (FLAGS | 0x1300), FLAGS); /* B and the ALT bits are clear again */
    /* MOVES R2,R1 = WITH R2; FROM R1: Z, S, and OV = bit 7 of the value; CY kept. */
    static const struct {
        uint16_t v;
        unsigned f;
    } mv[] = {{0x0000, Z}, {0x0080, OV}, {0x8000, SG}, {0xFFFF, SG | OV}, {0x7F7F, 0}};
    for (size_t i = 0; i < sizeof mv / sizeof mv[0]; i++)
        for (unsigned c = 0; c <= CY; c += CY) {
            setr(s, 1, mv[i].v), setr(s, 2, 0x1111);
            RUN(c | (i & 1 ? 0 : OV | SG | Z), 0x22, 0xB1);
            CHECK_EQ(G(s)->r[2], mv[i].v);
            CHECK_EQ(G(s)->sfr & FLAGS, mv[i].f | c);
        }
    /* MOVE R3,R15: the address of the next opcode. */
    RUN(0, 0x2F, 0x13);
    CHECK_EQ(G(s)->r[3], 0x8102);
    /* MOVE R15,R1 jumps, the byte behind it still runs. */
    static const uint8_t there[] = {0xA5, 0x44, 0x00, 0x01}; /* IBT R5,#$44; STOP */
    snestu_gsu_code(s, 0x8400, there, sizeof there);
    setr(s, 1, 0x8400), setr(s, 4, 0), setr(s, 5, 0), setr(s, 6, 0);
    RUN(0, 0x21, 0x1F, 0xD4, 0xD6); /* WITH R1; TO R15; INC R4 (runs); INC R6 (skipped) */
    CHECK_EQ(G(s)->r[4], 1);
    CHECK_EQ(G(s)->r[6], 0);
    CHECK_EQ(G(s)->r[5], 0x44);
    /* An ALU result into R15 jumps too: TO R15; ADD R1 with R0 = $0400, R1 = $8000. */
    setr(s, 0, 0x0400), setr(s, 1, 0x8000), setr(s, 5, 0);
    RUN(0, 0x1F, 0x51, 0x01);
    CHECK_EQ(G(s)->r[5], 0x44);
    snes_destroy(s);
}

static uint16_t ram16(const snes_t *s, uint32_t a) {
    return (uint16_t)(s->sram[a] | s->sram[a ^ 1] << 8);
}

TEST(snes_gsu_ram) {
    snes_t *s = snestu_fx_machine(32, 0x15, 7); /* 128 KiB: banks $70 and $71 */
    memset(s->sram, 0, 0x20000);
    (void)snes_save_dirty(s);
    /* STW (R1): the low byte at the address, the high byte at the address ^ 1. */
    setr(s, 0, 0xBEEF), setr(s, 1, 0x0010);
    RUN(0, 0x31);
    CHECK_EQ(s->sram[0x10], 0xEF);
    CHECK_EQ(s->sram[0x11], 0xBE);
    CHECK(snes_save_dirty(s));
    setr(s, 1, 0x0021);
    RUN(0, 0x31);
    CHECK_EQ(s->sram[0x21], 0xEF);
    CHECK_EQ(s->sram[0x20], 0xBE);
    CHECK_EQ(s->sram[0x22], 0x00);
    /* STB (R1): the low byte alone; FROM R2 picks the source. */
    setr(s, 1, 0x0030), setr(s, 2, 0x1234);
    RUN(0, 0xB2, 0x3D, 0x31);
    CHECK_EQ(s->sram[0x30], 0x34);
    CHECK_EQ(s->sram[0x31], 0x00);
    /* LDW (R1), LDB (R1) with TO. */
    setr(s, 1, 0x0010), setr(s, 3, 0);
    RUN(FLAGS, 0x13, 0x41);
    CHECK_EQ(G(s)->r[3], 0xBEEF);
    CHECK_EQ(G(s)->sfr & FLAGS, FLAGS); /* no flags */
    setr(s, 1, 0x0021);
    RUN(0, 0x41);
    CHECK_EQ(G(s)->r[0], 0xBEEF); /* an odd address: the bytes the other way round */
    setr(s, 1, 0x0011);
    RUN(0, 0x3D, 0x41);
    CHECK_EQ(G(s)->r[0], 0x00BE);
    /* SM ($1236),R2; LM R4,($1236); SMS ($82),R2; LMS R5,($82). */
    setr(s, 2, 0xCAFE), setr(s, 4, 0), setr(s, 5, 0);
    RUN(0, 0x3E, 0xF2, 0x36, 0x12, 0x3D, 0xF4, 0x36, 0x12, 0x3E, 0xA2, 0x41, 0x3D, 0xA5, 0x41);
    CHECK_EQ(ram16(s, 0x1236), 0xCAFE);
    CHECK_EQ(G(s)->r[4], 0xCAFE);
    CHECK_EQ(ram16(s, 0x82), 0xCAFE);
    CHECK_EQ(G(s)->r[5], 0xCAFE);
    /* SBK: the last RAM address used (here LM's) takes the source register. */
    setr(s, 6, 0x0BAD);
    RUN(0, 0x3D, 0xF4, 0x40, 0x12, 0xB6, 0x90); /* LM R4,($1240); FROM R6; SBK */
    CHECK_EQ(ram16(s, 0x1240), 0x0BAD);
    setr(s, 6, 0x0D0D);
    RUN(0, 0x3D, 0xA4, 0x60, 0xB6, 0x90); /* LMS R4,($C0); FROM R6; SBK */
    CHECK_EQ(ram16(s, 0xC0), 0x0D0D);
    /* RAMB: bank $71 for everything after it; only bit 0 counts; the CPU reads it at $303C. */
    setr(s, 0, 0xFFFF), setr(s, 1, 0x0010), setr(s, 2, 0x7777);
    RUN(0, 0x3E, 0xDF, 0xB2, 0x31, 0x13, 0x41); /* RAMB; FROM R2; STW (R1); TO R3; LDW (R1) */
    CHECK_EQ(R(0x303C), 0x01);
    CHECK_EQ(ram16(s, 0x10010), 0x7777);
    CHECK_EQ(ram16(s, 0x10), 0xBEEF);
    CHECK_EQ(G(s)->r[3], 0x7777);
    CHECK_EQ(R(0x710010), 0x77); /* the CPU's bank $71 */
    setr(s, 0, 0xFFFE);
    RUN(0, 0x3E, 0xDF);
    CHECK_EQ(R(0x303C), 0x00);
    snes_destroy(s);
    /* 32 KiB: bank $71 and the addresses past the RAM's end fold into it; no RAM at all: reads $FF. */
    s = snestu_fx_machine(32, 0x15, 5);
    setr(s, 0, 0x0001), setr(s, 1, 0x8010), setr(s, 2, 0x4321);
    RUN(0, 0x3E, 0xDF, 0xB2, 0x31);
    CHECK_EQ(ram16(s, 0x10), 0x4321);
    snes_destroy(s);
    s = snestu_fx_machine(32, 0x15, 0);
    if (s->sram == NULL) {
        setr(s, 1, 0x0010);
        RUN(0, 0x31, 0x41);
        CHECK_EQ(G(s)->r[0], 0xFFFF);
    }
    snes_destroy(s);
}

TEST(snes_gsu_rom_buffer) {
    snes_t *s = snestu_fx_machine(64, 0x15, 5);
    s->rom[0x1000] = 0x5A, s->rom[0x1001] = 0x85, s->rom[0x9000] = 0xC3, s->rom[0x9001] = 0x7E; /* banks 0 and 1 */
    /* IWT R14,#$9000 reads bank 0's byte; GETB zero-extends it. */
    setr(s, 0, 0x1234);
    RUN(FLAGS, 0xFE, 0x00, 0x90, 0xEF);
    CHECK_EQ(G(s)->r[0], 0x005A);
    CHECK_EQ(G(s)->sfr & FLAGS, FLAGS);
    /* GETBH, GETBL, GETBS on R3 (WITH R3). */
    setr(s, 3, 0x1234);
    RUN(0, 0xFE, 0x01, 0x90, 0x23, 0x3D, 0xEF);
    CHECK_EQ(G(s)->r[3], 0x8534);
    setr(s, 3, 0x1234);
    RUN(0, 0xFE, 0x01, 0x90, 0x23, 0x3E, 0xEF);
    CHECK_EQ(G(s)->r[3], 0x1285);
    RUN(0, 0xFE, 0x01, 0x90, 0x23, 0x3F, 0xEF);
    CHECK_EQ(G(s)->r[3], 0xFF85);
    /* ROMB = 1, then R14 changes: bank 1's byte. INC R14 reads again. */
    setr(s, 0, 0x0001);
    RUN(0, 0x3F, 0xDF, 0xFE, 0x00, 0x90, 0xEF, 0xDE, 0x11, 0xEF);
    CHECK_EQ(R(0x3036), 0x01);
    CHECK_EQ(G(s)->r[0], 0x00C3);
    CHECK_EQ(G(s)->r[1], 0x007E);
    /* A ROMB after the R14 change: GETB still gives the old bank's byte. */
    setr(s, 2, 0x0000);
    RUN(0, 0xFE, 0x00, 0x90, 0xB2, 0x3F, 0xDF, 0xEF);
    CHECK_EQ(R(0x3036), 0x00);
    CHECK_EQ(G(s)->r[0], 0x00C3);
    /* GETC: the byte into the colour register. */
    RUN(0, 0xFE, 0x00, 0x90, 0xDF);
    CHECK_EQ(G(s)->colr, 0x5A);
    snes_destroy(s);
}

TEST(snes_gsu_link_loop) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    for (unsigned n = 1; n <= 4; n++) {
        uint8_t code[1] = {(uint8_t)(0x90 | n)};
        setr(s, 11, 0);
        run_at(s, 0x8100, FLAGS, code, 1);
        CHECK_EQ(G(s)->r[11], 0x8101 + n); /* the next opcode's address + n */
        CHECK_EQ(G(s)->sfr & FLAGS, FLAGS);
    }
    /* LOOP: R12 down to 0, jumping to R13 while it is not; the byte behind it runs every time. */
    setr(s, 12, 3), setr(s, 13, 0x8100), setr(s, 1, 0), setr(s, 2, 0);
    RUN(CY | OV, 0xD1, 0x3C, 0xD2, 0x01); /* INC R1; LOOP; INC R2 */
    CHECK_EQ(G(s)->r[12], 0);
    CHECK_EQ(G(s)->r[1], 3);
    CHECK_EQ(G(s)->r[2], 3);
    /* LOOP's Z and S come from R12; the NOP after it leaves them: R12 = 0 at the end. CY and OV kept. */
    CHECK_EQ(G(s)->sfr & (CY | OV), CY | OV);
    setr(s, 12, 0x8001), setr(s, 13, 0x8200);
    static const uint8_t stop[] = {0x00, 0x01};
    snestu_gsu_code(s, 0x8200, stop, 2);
    RUN(0, 0x3C, 0x01);
    CHECK_EQ(G(s)->r[12], 0x8000);
    CHECK_EQ(G(s)->sfr & FLAGS, SG);
    CHECK_EQ(G(s)->r[15], 0x8202);
    setr(s, 12, 1);
    RUN(SG, 0x3C, 0x01);
    CHECK_EQ(G(s)->sfr & FLAGS, Z);
    CHECK_EQ(G(s)->r[15], 0x8104);
    snes_destroy(s);
}

TEST(snes_gsu_ljmp) {
    snes_t *s = snestu_fx_machine(64, 0x15, 5);
    static const uint8_t there[] = {0xA1, 0x77, 0x00, 0x01}; /* IBT R1,#$77; STOP */
    memcpy(s->rom + 0x8235, there, sizeof there);            /* $01:8235 */
    setr(s, 8, 0x8235), setr(s, 9, 0x0001), setr(s, 2, 0), setr(s, 3, 0);
    RUN(FLAGS, 0xB8, 0x3D, 0x99, 0xD2, 0xD3); /* FROM R8; LJMP R9; INC R2 (from the old bank); INC R3 (skipped) */
    CHECK_EQ(R(0x3034), 0x01);
    CHECK_EQ(G(s)->r[1], 0x77);
    CHECK_EQ(G(s)->r[2], 1);
    CHECK_EQ(G(s)->r[3], 0);
    CHECK_EQ(G(s)->r[15], 0x8239);
    CHECK_EQ(G(s)->cbr, 0x8230);
    CHECK_EQ(R(0x303E), 0x30);
    CHECK_EQ(R(0x303F), 0x82);
    /* CACHE sets CBR from the next opcode's address. */
    static const uint8_t cache[] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x00, 0x01};
    snestu_gsu_code(s, 0xC3A0, cache, sizeof cache);
    W(0x3030, 0);
    snestu_gsu_exec(s, 0x00, 0xC3A0, 2);
    CHECK_EQ(G(s)->cbr, 0xC3A0);
    snes_destroy(s);
}

TEST(snes_gsu_alt_fallbacks) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    setr(s, 0, 0x00F0);
    RUN(0, 0x3E, 0x4F); /* ALT2; NOT: there is no ALT2 form */
    CHECK_EQ(G(s)->r[0], 0xFF0F);
    setr(s, 0, 0xFFFF);
    RUN(0, 0x3F, 0x96); /* ALT3 falls back to ALT1: DIV2 */
    CHECK_EQ(G(s)->r[0], 0);
    setr(s, 0, 0xFFFF);
    RUN(0, 0x3E, 0x96); /* ALT2; ASR */
    CHECK_EQ(G(s)->r[0], 0xFFFF);
    setr(s, 0, 0x8001), setr(s, 1, 0);
    RUN(0, 0x3E, 0x03); /* ALT2; LSR */
    CHECK_EQ(G(s)->r[0], 0x4000);
    s->sram[0x40] = 0x21, s->sram[0x41] = 0x43;
    RUN(0, 0x3F, 0xA1, 0x20); /* ALT3 falls back to ALT1: LMS R1,($40) */
    CHECK_EQ(G(s)->r[1], 0x4321);
    s->rom[0x1000] = 0x66;
    RUN(0, 0xFE, 0x00, 0x90, 0x3D, 0xDF); /* ALT1; GETC: there is no ALT1 form */
    CHECK_EQ(G(s)->colr, 0x66);
    setr(s, 3, 0x0003);
    RUN(0, 0x3D, 0xD3); /* ALT1; INC R3 */
    CHECK_EQ(G(s)->r[3], 4);
    snes_destroy(s);
}

TEST(snes_gsu_prefix_reset) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* TO R2; NOP; ADD R1: the NOP took the prefix away, so the sum goes to R0. */
    setr(s, 0, 3), setr(s, 1, 4), setr(s, 2, 0x2222);
    RUN(0, 0x12, 0x01, 0x51);
    CHECK_EQ(G(s)->r[0], 7);
    CHECK_EQ(G(s)->r[2], 0x2222);
    /* WITH R3, then a branch: B is kept for the byte behind it, so FROM R1 there is MOVES R3,R1. */
    setr(s, 1, 0x8080), setr(s, 3, 0);
    RUN(0, 0x23, 0x05, 0x01, 0xB1, 0x01);
    CHECK_EQ(G(s)->r[3], 0x8080);
    CHECK_EQ(G(s)->sfr & FLAGS, SG | OV);
    /* ALT1 kept over a branch too: ADC. */
    setr(s, 0, 1), setr(s, 1, 1);
    RUN(CY, 0x3D, 0x05, 0x01, 0x51, 0x01);
    CHECK_EQ(G(s)->r[0], 3);
    /* Without B, the same bytes are TO and FROM. */
    setr(s, 1, 9), setr(s, 2, 0), setr(s, 0, 0);
    RUN(0, 0xB1, 0x12, 0x4D); /* FROM R1; TO R2; SWAP */
    CHECK_EQ(G(s)->r[2], 0x0900);
    snes_destroy(s);
}
