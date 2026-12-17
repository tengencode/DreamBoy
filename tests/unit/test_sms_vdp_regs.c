/* The picture chip's ports: the control port's two-byte latch, the read buffer, VRAM and CRAM, the status flags and
 * the registers (Charles MacDonald, "Sega Master System VDP documentation"). */
#include <stdlib.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs everywhere: every step 4 T-states */
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

static void ctrl(sms_t *s, uint16_t addr, int code) {
    sms_debug_out(s, 0xBF, (uint8_t)addr);
    sms_debug_out(s, 0xBF, (uint8_t)(code << 6 | (addr >> 8 & 0x3F)));
}

TEST(sms_vdp_control_latch) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    ctrl(s, 0x1234, 1); /* VRAM write */
    sms_debug_out(s, 0xBE, 0xAB);
    CHECK_EQ(sms_debug_vram(s)[0x1234], 0xAB);
    CHECK_EQ(sms_debug_vram(s)[0x1235], 0x00);
    sms_debug_out(s, 0xBE, 0xCD); /* the address counts on */
    CHECK_EQ(sms_debug_vram(s)[0x1235], 0xCD);
    ctrl(s, 0x0005, 3); /* CRAM write */
    sms_debug_out(s, 0xBE, 0x3F);
    CHECK_EQ(sms_debug_cram(s)[5], 0x3F);
    ctrl(s, 0x0707, 2); /* register 7 = $07 */
    CHECK_EQ(sms_debug_vdp_reg(s, 7), 0x07);
    /* reading the status between the two bytes starts the pair again */
    sms_debug_out(s, 0xBF, 0x55);
    sms_debug_in(s, 0xBF);
    ctrl(s, 0x2000 | 0x10, 1); /* would be $1055 if the first byte had counted */
    sms_debug_out(s, 0xBE, 0x77);
    CHECK_EQ(sms_debug_vram(s)[0x2010], 0x77);
    /* a data access also ends a half-written pair */
    sms_debug_out(s, 0xBF, 0x99);
    sms_debug_in(s, 0xBE);
    ctrl(s, 0x0300, 1);
    sms_debug_out(s, 0xBE, 0x66);
    CHECK_EQ(sms_debug_vram(s)[0x0300], 0x66);
    /* a first byte writes the address's low byte at once */
    ctrl(s, 0x1200, 1);
    sms_debug_out(s, 0xBF, 0x34);
    sms_debug_out(s, 0xBE, 0x5A);
    CHECK_EQ(sms_debug_vram(s)[0x1234], 0x5A);
    sms_destroy(s);
}

TEST(sms_vdp_read_buffer) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    ctrl(s, 0x0100, 1);
    for (int i = 0; i < 4; i++) sms_debug_out(s, 0xBE, (uint8_t)(0x10 + i));
    ctrl(s, 0x0100, 0); /* VRAM read: the buffer is filled from $0100 and the address moves on */
    CHECK_EQ(sms_debug_in(s, 0xBE), 0x10);
    CHECK_EQ(sms_debug_in(s, 0xBE), 0x11);
    CHECK_EQ(sms_debug_in(s, 0xBE), 0x12);
    /* a write refills the buffer with the byte written */
    sms_debug_out(s, 0xBE, 0x99); /* to $0104 */
    CHECK_EQ(sms_debug_in(s, 0xBE), 0x99);
    CHECK_EQ(sms_debug_vram(s)[0x0104], 0x99);
    sms_destroy(s);
}

TEST(sms_vdp_vram_wrap) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    ctrl(s, 0x3FFF, 1);
    sms_debug_out(s, 0xBE, 0x01);
    sms_debug_out(s, 0xBE, 0x02);
    CHECK_EQ(sms_debug_vram(s)[0x3FFF], 0x01);
    CHECK_EQ(sms_debug_vram(s)[0x0000], 0x02);
    sms_destroy(s);
}

TEST(sms_vdp_cram_sms) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    ctrl(s, 0x001F, 3);
    sms_debug_out(s, 0xBE, 0xFF); /* 6 bits kept */
    sms_debug_out(s, 0xBE, 0x2A); /* the address wraps at 32 */
    CHECK_EQ(sms_debug_cram(s)[31], 0x3F);
    CHECK_EQ(sms_debug_cram(s)[0], 0x2A);
    sms_destroy(s);
}

/* The Game Gear's 12-bit colours go through a latch: an even address keeps the byte, an odd one writes both. */
TEST(gg_vdp_cram_latch) {
    sms_t *s = plain(SMS_CONSOLE_GG);
    ctrl(s, 0x0002, 3);
    sms_debug_out(s, 0xBE, 0x34); /* even: kept */
    CHECK_EQ(sms_debug_cram(s)[2], 0x00);
    sms_debug_out(s, 0xBE, 0xF2); /* odd: both bytes, the high one's 4 bits */
    CHECK_EQ(sms_debug_cram(s)[2], 0x34);
    CHECK_EQ(sms_debug_cram(s)[3], 0x02);
    ctrl(s, 0x0007, 3); /* an odd write alone: the latch's old byte */
    sms_debug_out(s, 0xBE, 0x0F);
    CHECK_EQ(sms_debug_cram(s)[6], 0x34);
    CHECK_EQ(sms_debug_cram(s)[7], 0x0F);
    ctrl(s, 0x003F, 3);
    sms_debug_out(s, 0xBE, 0x01); /* 64 bytes: $3F is the last */
    CHECK_EQ(sms_debug_cram(s)[0x3E], 0x34);
    CHECK_EQ(sms_debug_cram(s)[0x3F], 0x01);
    sms_destroy(s);
}

TEST(sms_vdp_status_clears) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    s->vdp.status = 0xE0;
    s->vdp.line_pending = true;
    CHECK_EQ(sms_debug_in(s, 0xBF), 0xE0);
    CHECK_EQ(sms_debug_in(s, 0xBF), 0x00);
    CHECK(!s->vdp.line_pending);
    sms_destroy(s);
}

TEST(sms_vdp_register_write) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    for (int r = 0; r <= 10; r++) {
        ctrl(s, (uint16_t)(r << 8 | (r * 16 + 1)), 2);
        CHECK_EQ(sms_debug_vdp_reg(s, r), r * 16 + 1);
    }
    for (int r = 11; r < 16; r++) {
        sms_debug_out(s, 0xBF, 0xFF);
        sms_debug_out(s, 0xBF, (uint8_t)(0x80 | r));
    }
    for (int r = 0; r <= 10; r++) CHECK_EQ(sms_debug_vdp_reg(s, r), r * 16 + 1); /* 11-15: nothing */
    sms_destroy(s);
}

/* The SG-1000's TMS9918: the frame flag in bit 7, cleared by reading; no line interrupt; registers 0-7 (the
 * register number has 3 bits). */
TEST(sg_vdp_status_bits) {
    sms_t *s = plain(SMS_CONSOLE_SG);
    sms_debug_out(s, 0xBF, 0x10), sms_debug_out(s, 0xBF, 0x80); /* register 0: bit 4 (an SMS's line interrupts) */
    sms_debug_out(s, 0xBF, 0x00), sms_debug_out(s, 0xBF, 0x8A); /* register 10 = 0: register 2 on a TMS9918 */
    CHECK_EQ(sms_debug_vdp_reg(s, 2), 0x00);
    sms_debug_out(s, 0xBF, 0x0E), sms_debug_out(s, 0xBF, 0x8A);
    CHECK_EQ(sms_debug_vdp_reg(s, 2), 0x0E);
    sms_run_frame(s); /* to line 192 */
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x00);
    CHECK(!s->z80.irq);
    while (s->vdp.line != 194) sms_debug_step(s);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x80);
    CHECK_EQ(sms_debug_in(s, 0xBF) & 0x80, 0x00);
    CHECK_EQ(sms_debug_in(s, 0x7E), 0xFF); /* no V counter port */
    sms_destroy(s);
}
