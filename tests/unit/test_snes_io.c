#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 6: the joypads, multiply and divide, WRIO's counter latch. */

/* The pad's 16 bits as it sends them (fullsnes, "SNES Controllers"): B Y Select Start Up Down Left Right A X L R. */
static uint16_t pad_bits(uint16_t keys) {
    static const uint16_t order[12] = {SNES_KEY_B,  SNES_KEY_Y,    SNES_KEY_SELECT, SNES_KEY_START,
                                       SNES_KEY_UP, SNES_KEY_DOWN, SNES_KEY_LEFT,   SNES_KEY_RIGHT,
                                       SNES_KEY_A,  SNES_KEY_X,    SNES_KEY_L,      SNES_KEY_R};
    uint16_t v = 0;
    for (int i = 0; i < 12; i++)
        if (keys & order[i]) v |= (uint16_t)(0x8000 >> i);
    return v;
}

TEST(snes_auto_joypad) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    uint16_t keys = SNES_KEY_A | SNES_KEY_X | SNES_KEY_Y | SNES_KEY_L | SNES_KEY_START | SNES_KEY_UP;
    CHECK_EQ(pad_bits(keys), 0x5800 | 0x80 | 0x40 | 0x20);
    snes_debug_write(s, 0x004200, 0x01); /* automatic reading on */
    snes_set_keys(s, keys);
    snes_run_frame(s); /* to V = 225 */
    CHECK_EQ(snes_debug_read(s, 0x004218), 0);
    snes_run_frame(s); /* the reading at V = 225 comes first */
    CHECK_EQ(snes_debug_read(s, 0x004218), pad_bits(keys) & 0xFF);
    CHECK_EQ(snes_debug_read(s, 0x004219), pad_bits(keys) >> 8);
    for (uint32_t a = 0x421A; a <= 0x421F; a++) CHECK_EQ(snes_debug_read(s, a), 0); /* port 2: nothing pressed */
    /* HVBJOY bit 0: busy from V = 225, clock 130, for 4,224 clocks. */
    snes_set_keys(s, SNES_KEY_B);
    snes_run_frame(s);
    CHECK_EQ(s->io.v, 225);
    s->clock = s->io.line_start + 130 - 6 - 1;
    CHECK_EQ(snes_debug_read(s, 0x004212) & 1, 0); /* ends at clock 129 */
    CHECK_EQ(snes_debug_read(s, 0x004212) & 1, 1);
    CHECK_EQ(snes_debug_read(s, 0x004219), 0x80); /* B */
    CHECK_EQ(s->io.joy_until, s->io.line_start + 130 + 4224);
    while (snes_debug_read(s, 0x004212) & 1) {}
    CHECK(s->clock >= s->io.joy_until);
    CHECK(s->clock < s->io.joy_until + 6);
    snes_destroy(s);
}

TEST(snes_manual_joypad) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    uint16_t keys = SNES_KEY_B | SNES_KEY_RIGHT | SNES_KEY_R | SNES_KEY_SELECT;
    snes_set_keys(s, keys);
    snes_debug_write(s, 0x004016, 1);
    snes_debug_write(s, 0x004016, 0);
    uint16_t got = 0;
    for (int i = 0; i < 16; i++) got = (uint16_t)(got << 1 | (snes_debug_read(s, 0x004016) & 1));
    CHECK_EQ(got, pad_bits(keys));
    CHECK_EQ(snes_debug_read(s, 0x004016) & 1, 1); /* then 1s */
    CHECK_EQ(snes_debug_read(s, 0x004016) & 1, 1);
    /* Port 2: a pad with nothing pressed; bits 2-4 read 1. */
    for (int i = 0; i < 16; i++) CHECK_EQ(snes_debug_read(s, 0x004017) & 0x1F, 0x1C);
    CHECK_EQ(snes_debug_read(s, 0x004017) & 0x1F, 0x1D);
    /* Bits 2-7 of $4016 are open bus: the operand of the last access. */
    s->mdr = 0xA4;
    CHECK_EQ(snes_debug_read(s, 0x004016) & 0xFC, 0xA4);
    snes_destroy(s);
}

/* n accesses that take a CPU cycle each (WRAM reads). */
static void cycles(snes_t *s, int n) {
    for (int i = 0; i < n; i++) snes_debug_read(s, 0x7E0000);
}

static uint16_t rd16(snes_t *s, uint32_t a) {
    uint16_t lo = snes_debug_read(s, a);
    return (uint16_t)(lo | snes_debug_read(s, a + 1) << 8);
}

TEST(snes_mul_div) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* Multiply: one bit of WRMPYA a CPU cycle, low bit first, adding WRMPYB shifted; RDDIV ends as WRMPYB. */
    const uint8_t a = 0xB7, b = 0xC5;
    for (int k = 0; k <= 9; k++) {
        snes_debug_write(s, 0x004202, a);
        snes_debug_write(s, 0x004203, b);
        cycles(s, k);
        unsigned done = k < 8 ? (unsigned)k : 8, want = 0;
        for (unsigned i = 0; i < done; i++)
            if (a >> i & 1) want += (unsigned)b << i;
        CHECK_EQ(snes_debug_read(s, 0x004216), want & 0xFF);
        cycles(s, 8); /* let it end before the next one starts */
    }
    snes_debug_write(s, 0x004203, b);
    cycles(s, 8);
    CHECK_EQ(rd16(s, 0x004216), a * b);
    CHECK_EQ(rd16(s, 0x004214), b);
    /* Divide: one quotient bit a CPU cycle, high bit first. */
    const uint16_t dividend = 50000;
    const uint8_t divisor = 7;
    snes_debug_write(s, 0x004204, (uint8_t)dividend);
    snes_debug_write(s, 0x004205, dividend >> 8);
    snes_debug_write(s, 0x004206, divisor);
    cycles(s, 5);
    CHECK_EQ(snes_debug_read(s, 0x004214), (dividend >> 11) / divisor); /* five bits done */
    cycles(s, 16);
    snes_debug_write(s, 0x004206, divisor);
    cycles(s, 16);
    CHECK_EQ(rd16(s, 0x004214), dividend / divisor);
    CHECK_EQ(rd16(s, 0x004216), dividend % divisor);
    /* By 0: quotient $FFFF, remainder the dividend. */
    snes_debug_write(s, 0x004206, 0);
    cycles(s, 16);
    CHECK_EQ(rd16(s, 0x004214), 0xFFFF);
    CHECK_EQ(rd16(s, 0x004216), dividend);
    /* A result read before its time is not yet whole; the full time gives every pair right. */
    for (unsigned x = 0; x < 255; x += 17)
        for (unsigned y = 0; y < 256; y += 13) {
            snes_debug_write(s, 0x004202, (uint8_t)x);
            snes_debug_write(s, 0x004203, (uint8_t)y);
            cycles(s, 8);
            CHECK_EQ(rd16(s, 0x004216), x * y);
            snes_debug_write(s, 0x004204, (uint8_t)(x * 251));
            snes_debug_write(s, 0x004205, (uint8_t)y);
            snes_debug_write(s, 0x004206, (uint8_t)(x + 1));
            cycles(s, 16);
            unsigned n = (y << 8 | (x * 251 & 0xFF));
            CHECK_EQ(rd16(s, 0x004214), n / (x + 1));
            CHECK_EQ(rd16(s, 0x004216), n % (x + 1));
        }
    snes_destroy(s);
}

TEST(snes_wrio_latch) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    CHECK_EQ(snes_debug_read(s, 0x004213), 0xFF); /* RDIO: the pins as WRIO leaves them (power-on $FF) */
    snestu_go(s, 7, 400 - 6);
    snes_debug_write(s, 0x004201, 0x7F); /* 1 -> 0: latch, at V = 7, dot 100 */
    CHECK(s->io.latched);
    CHECK_EQ(s->io.lat_v, 7);
    CHECK_EQ(s->io.lat_h, 100);
    CHECK_EQ(snes_debug_read(s, 0x004213) & 0x80, 0);
    s->io.latched = false;
    snes_debug_write(s, 0x004201, 0x7F); /* 0 -> 0: nothing */
    CHECK(!s->io.latched);
    snes_debug_write(s, 0x004201, 0xFF); /* 0 -> 1: nothing */
    CHECK(!s->io.latched);
    snes_destroy(s);
}

/* A write that would start one while one runs (mul_behavior's and div_behavior's own messages): WRMPYB clears the
 * result so far and WRDIVB reloads WRDIV into RDMPY; the running one goes on, nothing restarts. */
TEST(snes_mul_div_written_while_running) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const unsigned a = 0xB7, b = 0xC5;
    snes_debug_write(s, 0x004202, (uint8_t)a);
    snes_debug_write(s, 0x004203, (uint8_t)b);
    cycles(s, 3);
    snes_debug_write(s, 0x004203, 0x11); /* the fourth cycle: three steps done */
    cycles(s, 10);
    unsigned want = 0;
    for (unsigned i = 3; i < 8; i++)
        if (a >> i & 1) want += b << i;
    CHECK_EQ(rd16(s, 0x004216), want & 0xFFFF);
    CHECK_EQ(rd16(s, 0x004214), b); /* RDDIV shifted out as before */
    /* Divide 50000 by 7, then WRDIVB again in the sixth cycle: the remainder starts over from the dividend. */
    snes_debug_write(s, 0x004204, 50000 & 0xFF);
    snes_debug_write(s, 0x004205, 50000 >> 8);
    snes_debug_write(s, 0x004206, 7);
    cycles(s, 5);
    snes_debug_write(s, 0x004206, 3);
    cycles(s, 20);
    unsigned q = 0, r = 50000;
    for (int bit = 15; bit >= 0; bit--) {
        if (bit == 9) r = 50000; /* the reload, after the write cycle's own step (six done) */
        q <<= 1;
        if (r >= 7u << bit) r -= 7u << bit, q |= 1;
    }
    CHECK_EQ(rd16(s, 0x004214), q & 0xFFFF);
    CHECK_EQ(rd16(s, 0x004216), r);
    snes_destroy(s);
}
