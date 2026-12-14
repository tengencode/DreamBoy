/* The port maps of the three consoles, the controllers, Pause, the Game Gear's Start, the region answers. */
#include <stdlib.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

TEST(sms_ports_map) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    for (int p = 0x00; p < 0x40; p++) CHECK_EQ(sms_debug_in(s, (uint8_t)p), 0xFF); /* write-only ports */
    for (int p = 0x40; p < 0xC0; p++) sms_debug_in(s, (uint8_t)p);                /* the VDP's: no crash */
    for (int p = 0xC0; p < 0x100; p += 2) CHECK_EQ(sms_debug_in(s, (uint8_t)p), 0xFF); /* $DC, nothing pressed */
    for (int p = 0xC1; p < 0x100; p += 2) CHECK_EQ(sms_debug_in(s, (uint8_t)p), 0xFF); /* $DD */
    sms_destroy(s);
    s = plain(SMS_CONSOLE_GG);
    CHECK_EQ(sms_debug_in(s, 0x00), 0xC0); /* Start released, overseas, NTSC */
    static const uint8_t link[5] = {0x7F, 0xFF, 0x00, 0xFF, 0x00};
    for (int p = 1; p <= 5; p++) CHECK_EQ(sms_debug_in(s, (uint8_t)p), link[p - 1]);
    CHECK_EQ(sms_debug_in(s, 0x06), 0xFF); /* the stereo register is write-only */
    for (int p = 0x07; p < 0x40; p++) CHECK_EQ(sms_debug_in(s, (uint8_t)p), 0xFF);
    CHECK_EQ(sms_debug_in(s, 0xDC), 0xFF);
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SG);
    for (int p = 0x00; p < 0x80; p++) CHECK_EQ(sms_debug_in(s, (uint8_t)p), 0xFF); /* the PSG is write-only */
    for (int p = 0x80; p < 0xC0; p++) sms_debug_in(s, (uint8_t)p);
    CHECK_EQ(sms_debug_in(s, 0xDC), 0xFF);
    CHECK_EQ(sms_debug_in(s, 0xDD), 0xFF);
    sms_set_keys(s, SMS_KEY_1);
    CHECK_EQ(sms_debug_in(s, 0xC0), 0xEF);
    sms_destroy(s);
}

TEST(sms_controllers) {
    static const struct {
        uint8_t key, dc;
    } map[] = {{SMS_KEY_UP, 0xFE}, {SMS_KEY_DOWN, 0xFD}, {SMS_KEY_LEFT, 0xFB}, {SMS_KEY_RIGHT, 0xF7},
               {SMS_KEY_1, 0xEF}, {SMS_KEY_2, 0xDF}, {1 << 2, 0xFF} /* Select does nothing */};
    for (int c = 0; c < 3; c++) {
        sms_t *s = plain((sms_console_t)c);
        for (size_t i = 0; i < sizeof map / sizeof map[0]; i++) {
            sms_set_keys(s, map[i].key);
            CHECK_EQ(sms_debug_in(s, 0xDC), map[i].dc);
        }
        sms_set_keys(s, SMS_KEY_UP | SMS_KEY_2);
        CHECK_EQ(sms_debug_in(s, 0xDC), 0xDE);
        CHECK_EQ(sms_debug_in(s, 0xDD), 0xFF); /* player 2 and the reset button released */
        sms_destroy(s);
    }
}

/* Review Focus 4: holding Pause gives one NMI per press. The NMI handler counts in RAM. */
TEST(sms_pause_nmi_edge) {
    for (int c = 0; c < 3; c += 2) { /* Master System and SG-1000 */
        size_t size;
        uint8_t *rom = smstu_rom(32, &size);
        static const uint8_t main_loop[] = {0x21, 0x00, 0xC0, 0xF3, 0x76, 0x18, 0xFD}; /* LD HL,$C000; DI; HALT; JR */
        static const uint8_t nmi[] = {0x34, 0xED, 0x45};                               /* INC (HL); RETN */
        for (size_t i = 0; i < sizeof main_loop; i++) rom[i] = main_loop[i];
        for (size_t i = 0; i < sizeof nmi; i++) rom[0x66 + i] = nmi[i];
        sms_t *s = sms_create((sms_console_t)c);
        sms_load_rom(s, rom, size);
        free(rom);
        sms_run_frame(s); /* HL set, halted */
        sms_set_keys(s, SMS_KEY_START);
        for (int f = 0; f < 600; f++) {
            sms_run_frame(s);
            sms_set_keys(s, SMS_KEY_START);
        }
        CHECK_EQ(sms_debug_peek(s, 0xC000), 1);
        sms_set_keys(s, 0);
        sms_run_frame(s);
        sms_set_keys(s, SMS_KEY_START);
        sms_run_frame(s);
        CHECK_EQ(sms_debug_peek(s, 0xC000), 2);
        sms_destroy(s);
    }
}

TEST(gg_start_port) {
    sms_t *s = plain(SMS_CONSOLE_GG);
    sms_set_keys(s, SMS_KEY_START);
    CHECK_EQ(sms_debug_in(s, 0x00) & 0x80, 0x00);
    CHECK(!s->z80.nmi); /* no NMI on a Game Gear */
    CHECK_EQ(sms_debug_in(s, 0xDC), 0xFF);
    sms_set_keys(s, 0);
    CHECK_EQ(sms_debug_in(s, 0x00) & 0x80, 0x80);
    sms_destroy(s);
}

/* SMS Power!, "Region detection" and "Peripheral ports": with TH set as an output through $3F, an overseas console
 * reads back on $DD bits 6-7 the levels written; a Japanese one reads 0 there whatever was written. The Game Gear
 * says its region in port $00 bit 6 (0 = Japan). */
TEST(sms_region_answers) {
    for (int japan = 0; japan < 2; japan++) {
        sms_t *s = sms_create(SMS_CONSOLE_SMS);
        sms_set_region(s, japan ? SMS_REGION_JAPAN : SMS_REGION_OVERSEAS);
        size_t size;
        uint8_t *rom = smstu_rom(32, &size);
        sms_load_rom(s, rom, size);
        free(rom);
        CHECK_EQ(sms_debug_in(s, 0xDD) & 0xC0, 0xC0); /* TH as inputs at power-on: 1 */
        sms_debug_out(s, 0x3F, 0xF5);                 /* both TH outputs, high */
        CHECK_EQ(sms_debug_in(s, 0xDD) & 0xC0, japan ? 0x00 : 0xC0);
        sms_debug_out(s, 0x3F, 0x55); /* both TH outputs, low */
        CHECK_EQ(sms_debug_in(s, 0xDD) & 0xC0, 0x00);
        sms_debug_out(s, 0x3F, 0x75); /* port A high, port B low */
        CHECK_EQ(sms_debug_in(s, 0xDD) & 0xC0, japan ? 0x00 : 0x40);
        /* OUT (C),0 writes 0: both TH outputs low */
        sms_debug_out(s, 0x3F, 0xF5);
        sms_debug_set_reg(s, SMS_REG_BC, 0x003F);
        smstu_exec(s, (const uint8_t[]){0xED, 0x71}, 2);
        CHECK_EQ(sms_debug_in(s, 0xDD) & 0xC0, 0x00);
        sms_destroy(s);
        s = sms_create(SMS_CONSOLE_GG);
        sms_set_region(s, japan ? SMS_REGION_JAPAN : SMS_REGION_OVERSEAS);
        rom = smstu_rom(32, &size);
        sms_load_rom(s, rom, size);
        free(rom);
        CHECK_EQ(sms_debug_in(s, 0x00) & 0x40, japan ? 0x00 : 0x40);
        sms_destroy(s);
    }
}

/* No FM unit: port $F2 is any other even port of $C0-$FF (it reads $DC). */
TEST(sms_no_fm_unit) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    sms_set_keys(s, SMS_KEY_LEFT);
    for (int v = 0; v < 8; v++) {
        sms_debug_out(s, 0xF2, (uint8_t)v);
        CHECK_EQ(sms_debug_in(s, 0xF2), 0xFB);
    }
    sms_destroy(s);
}
