/* The SA-1's maths unit and its variable-length bit reader (the 21b plan's Task 9). Expected values come from
 * fullsnes, "SNES Cart SA-1 Arithmetic Maths" and "... Variable-Length Bit Processing", worked out here in plain
 * 64-bit arithmetic and over a bit string. The registers are written from the SA-1's side. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

#define W(a, v) snes_debug_write(s, (a), (v))
#define SW(a, v) snes_sa1_bus_write(s, (a), (v))
#define SR(a) snes_sa1_bus_read(s, (a))

/* MA, MB (the write of $2254 starts), then MR's five bytes. */
static uint64_t maths(snes_t *s, uint16_t a, uint16_t b) {
    SW(0x002251, (uint8_t)a), SW(0x002252, (uint8_t)(a >> 8));
    SW(0x002253, (uint8_t)b), SW(0x002254, (uint8_t)(b >> 8));
    uint64_t r = 0;
    for (int i = 4; i >= 0; i--) r = r << 8 | SR(0x002306 + (unsigned)i);
    return r;
}

TEST(snes_sa1_multiply) {
    static const uint16_t edges[] = {0x0000, 0x0001, 0x0002, 0x007F, 0x0080, 0x00FF, 0x1234, 0x7FFF, 0x8000, 0x8001, 0xFFFF};
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    SW(0x002250, 0x00);
    for (int i = 0; i < 11; i++)
        for (int k = 0; k < 11; k++) {
            int32_t want = (int32_t)(int16_t)edges[i] * (int16_t)edges[k]; /* signed 16 x 16 -> 32 */
            CHECK_EQ(maths(s, edges[i], edges[k]), (uint32_t)want);
        }
    CHECK_EQ(maths(s, 0x8000, 0x8000), 0x40000000u);
    CHECK_EQ(maths(s, 0x7FFF, 0x8000), 0xC0008000u);
    CHECK_EQ(maths(s, 0xFFFF, 0xFFFF), 1);
    CHECK_EQ(SR(0x00230B) & 0x80, 0);
    /* The multiplicand stays: only the multiplier is written again. Nothing happens before $2254. */
    (void)maths(s, 0x0003, 0x0005);
    SW(0x002253, 0x07);
    CHECK_EQ(SR(0x002306), 15);
    SW(0x002254, 0x00);
    CHECK_EQ(SR(0x002306), 21);
    /* The CPU can neither write the unit nor read its result. */
    W(0x2253, 0x09), W(0x2254, 0x00);
    CHECK_EQ(SR(0x002306), 21);
    (void)snes_debug_read(s, 0x008000);
    CHECK_EQ(snes_debug_read(s, 0x2306), s->rom[0]);
    snes_destroy(s);
}

TEST(snes_sa1_divide) {
    static const uint16_t as[] = {0x0000, 0x0001, 0x0007, 0x7FFF, 0x8000, 0xFFF9, 0xFFFF, 0xFF9C, 0x0064};
    static const uint16_t bs[] = {0x0001, 0x0002, 0x0003, 0x00FF, 0x7FFF, 0x8000, 0xFFFF};
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    SW(0x002250, 0x01);
    for (int i = 0; i < 9; i++)
        for (int k = 0; k < 7; k++) {
            /* A signed dividend by an unsigned divisor: a signed quotient and a remainder that is never negative. */
            int32_t a = (int16_t)as[i], b = bs[k], q = a / b, r = a % b;
            if (r < 0) r += b, q--;
            CHECK_EQ(maths(s, as[i], bs[k]), (uint64_t)(uint16_t)q | (uint64_t)(uint16_t)r << 16);
        }
    CHECK_EQ(maths(s, 0x0007, 0x0002), 0x00010003u);
    CHECK_EQ(maths(s, 0xFFF9, 0x0002), 0x0001FFFCu); /* -7 / 2 = -4, remainder 1 */
    CHECK_EQ(maths(s, 0xFF9C, 0xFFFF), 0xFF9BFFFFu); /* -100 / 65,535 = -1, remainder 65,435 */
    CHECK_EQ(maths(s, 0x8000, 0x0001), 0x00008000u);
    /* By 0: quotient 0, remainder 0, no overflow flag. */
    CHECK_EQ(maths(s, 0x1234, 0x0000), 0);
    CHECK_EQ(maths(s, 0x8000, 0x0000), 0);
    CHECK_EQ(SR(0x00230B) & 0x80, 0);
    snes_destroy(s);
}

TEST(snes_sa1_sum) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    const int64_t top = (int64_t)1 << 39;
    /* 1,000 products added up, against a 64-bit sum cut to 40 bits; OF from the step the real sum leaves 40 bits. */
    for (int pass = 0; pass < 4; pass++) {
        SW(0x002250, 0x02);
        CHECK_EQ(maths(s, 0, 0), 0);
        CHECK_EQ(SR(0x00230B) & 0x80, 0);
        int64_t ref = 0;
        bool over = false;
        uint32_t seed = 12345u + (uint32_t)pass;
        int bad = 0;
        for (int n = 0; n < 1000; n++) {
            seed = seed * 1664525u + 1013904223u;
            uint16_t a = (uint16_t)(seed >> 16), b = (uint16_t)(seed >> 4);
            if (pass == 1) a = 0x8000, b = 0x8000;             /* + 2^30 each: over at the 512th */
            if (pass == 2) a = 0x7FFF, b = 0x8000;             /* the most negative products */
            if (pass == 3) a = (uint16_t)((a & 0x1FFF) | 0x6000), b = (uint16_t)((b & 0x1FFF) | 0x6000); /* large, positive */
            ref += (int64_t)(int16_t)a * (int16_t)b;
            if (ref >= top || ref < -top) over = true;
            uint64_t got = maths(s, a, b);
            if (got != ((uint64_t)ref & 0xFFFFFFFFFFull) || ((SR(0x00230B) & 0x80) != 0) != over) bad++;
            if (pass == 1 && n == 510) CHECK(!over);
            if (pass == 1 && n == 511) CHECK(over);
        }
        CHECK_EQ(bad, 0);
        CHECK_EQ(over, pass != 0);
    }
    snes_destroy(s);
}

TEST(snes_sa1_math_modes) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    /* A write of MCNT with bit 1 set clears the sum (and its overflow flag); one without it leaves MR alone. */
    SW(0x002250, 0x02);
    (void)maths(s, 100, 100);
    CHECK_EQ(maths(s, 100, 100), 20000);
    SW(0x002250, 0x02);
    CHECK_EQ(maths(s, 3, 3), 9);
    SW(0x002250, 0x00);
    CHECK_EQ(SR(0x002306), 9); /* still there until the next operation */
    CHECK_EQ(maths(s, 4, 4), 16); /* a multiply replaces it, all five bytes */
    SW(0x002250, 0x02);
    for (int n = 0; n < 600; n++) (void)maths(s, 0x8000, 0x8000);
    CHECK_EQ(SR(0x00230B) & 0x80, 0x80);
    SW(0x002250, 0x01);
    CHECK_EQ(SR(0x00230B) & 0x80, 0x80); /* kept by a mode without bit 1 */
    SW(0x002250, 0x02);
    CHECK_EQ(SR(0x00230B) & 0x80, 0);
    CHECK_EQ(maths(s, 2, 2), 4);
    /* The reserved mode 3 adds like mode 2 (decided in this task). */
    SW(0x002250, 0x03);
    (void)maths(s, 5, 5);
    CHECK_EQ(maths(s, 5, 5), 50);
    /* A product after a division: the multiplicand has to be written again (a division uses it up). */
    SW(0x002250, 0x01);
    CHECK_EQ(maths(s, 50, 7), 0x00010007u);
    SW(0x002250, 0x00);
    SW(0x002253, 0x02), SW(0x002254, 0x00);
    CHECK_EQ(SR(0x002306), 0);
    snes_destroy(s);
}

/* The bit string of the ROM bytes: bit n is bit (n & 7) of byte n / 8; `count` bits from `pos`, the first lowest. */
static unsigned bits_at(const uint8_t *bytes, unsigned pos, unsigned count) {
    unsigned v = 0;
    for (unsigned i = 0; i < count; i++) v |= (unsigned)(bytes[(pos + i) >> 3] >> ((pos + i) & 7) & 1) << i;
    return v;
}

static const uint8_t pattern[16] = {0x8D, 0x3C, 0xF1, 0x05, 0xA7, 0x6E, 0x19, 0xC2, 0x5B, 0xE0, 0x74, 0x9F, 0x26, 0xBD, 0x48, 0x13};

TEST(snes_sa1_bits_fixed) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memcpy(s->rom + 0x1000, pattern, 16); /* $00:9000 */
    for (unsigned odd = 0; odd < 2; odd++)
        for (unsigned len = 1; len <= 16; len++) {
            SW(0x002258, (uint8_t)(len & 15));                    /* VBD: the length (0 = 16), fixed mode */
            SW(0x002259, (uint8_t)odd), SW(0x00225A, 0x90);
            SW(0x00225B, 0x00);                                   /* VDA's last byte loads */
            unsigned pos = odd * 8;
            for (int n = 0; n < 5; n++) {
                CHECK_EQ(SR(0x00230C) | SR(0x00230D) << 8, bits_at(pattern, pos, 16));
                CHECK_EQ(SR(0x00230C) | SR(0x00230D) << 8, bits_at(pattern, pos, 16)); /* reading moves nothing */
                SW(0x002258, (uint8_t)(len & 15)); /* each write of VBD moves on by the length */
                pos += len;
            }
        }
    snes_destroy(s);
}

TEST(snes_sa1_bits_auto) {
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memcpy(s->rom + 0x1000, pattern, 16);
    for (unsigned len = 1; len <= 16; len++) {
        SW(0x002258, (uint8_t)(0x80 | (len & 15))); /* auto-increment: a write of VBD moves nothing */
        SW(0x002259, 0x00), SW(0x00225A, 0x90), SW(0x00225B, 0x00);
        SW(0x002258, (uint8_t)(0x80 | (len & 15)));
        unsigned pos = 0;
        for (int n = 0; n < 5; n++) {
            CHECK_EQ(SR(0x00230C), bits_at(pattern, pos, 8));
            CHECK_EQ(SR(0x00230C), bits_at(pattern, pos, 8)); /* the low byte alone moves nothing */
            CHECK_EQ(SR(0x00230D), bits_at(pattern, pos + 8, 8)); /* the high byte, then on by the length */
            pos += len;
        }
        CHECK_EQ(SR(0x00230C), bits_at(pattern, pos, 8));
    }
    /* The address is the SA-1's: through a switched bank the reader sees that block. */
    snes_destroy(s);
    s = snestu_sa1_machine(4096, 0x35, 5);
    memcpy(s->rom + 0x201000, pattern, 16); /* block 2 */
    W(0x2220, 0x82);                        /* CXB: block 2 at $00-$1F and $C0-$CF */
    SW(0x002258, 0x00);
    SW(0x002259, 0x00), SW(0x00225A, 0x90), SW(0x00225B, 0x00);
    CHECK_EQ(SR(0x00230C) | SR(0x00230D) << 8, bits_at(pattern, 0, 16));
    SW(0x002259, 0x02), SW(0x00225A, 0x10), SW(0x00225B, 0xC0); /* $C0:1002 */
    CHECK_EQ(SR(0x00230C) | SR(0x00230D) << 8, bits_at(pattern, 16, 16));
    snes_destroy(s);
}

TEST(snes_sa1_bits_edges) {
    /* Review Focus 2: VDA = $FFFFFF with a 1 MiB ROM: the last byte of the SA-1's map, then round to $000000. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    s->rom[0xFFFFF] = 0xC5;
    SW(0x002258, 0x80);
    SW(0x002259, 0xFF), SW(0x00225A, 0xFF), SW(0x00225B, 0xFF);
    CHECK_EQ(SR(0x00230C), 0xC5);
    for (int n = 0; n < 40000; n++) (void)SR(0x00230C), (void)SR(0x00230D); /* 640,000 bits on, across every bank */
    for (unsigned hi = 0; hi < 0x100; hi++) { /* every bank's ends, in both modes */
        SW(0x002259, 0xFE), SW(0x00225A, 0xFF), SW(0x00225B, (uint8_t)hi);
        for (int n = 0; n < 8; n++) (void)SR(0x00230C), (void)SR(0x00230D);
        SW(0x002258, 0x0F), SW(0x002258, 0x80);
    }
    snes_destroy(s);
}
