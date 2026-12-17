/* The RetroAchievements memory view (rcheevos' consoleinfo.c): Master System (11) and Game Gear (15) - 0x0000-0x1FFF
 * the system RAM at $C000, 0x2000-0x9FFF the cartridge RAM as one 32 KiB block (always); SG-1000 (33) - 0x0000-0x03FF the
 * system RAM, 0x0400-0x1FFF the rest of an 8 KiB RAM at $C000, 0x2000-0x3FFF RAM at $2000, 0x4000-0x5FFF RAM at $8000,
 * each only when the machine has that RAM. A read stops at the first address not served. */
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c, size_t kib) {
    size_t size;
    uint8_t *rom = smstu_rom(kib, &size);
    rom[0x2000] = rom[0x6000] = 0;
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

TEST(sms_ra_peek_map) {
    static const sms_console_t consoles[] = {SMS_CONSOLE_SMS, SMS_CONSOLE_GG};
    for (int k = 0; k < 2; k++) {
        sms_t *s = plain(consoles[k], 64);
        uint8_t buf[0x2100];
        s->ram[0] = 0x5A, s->ram[0x1FFF] = 0xA5;
        CHECK_EQ(sms_ra_peek(s, 0, buf, 1), 1);
        CHECK_EQ(buf[0], 0x5A);
        CHECK_EQ(sms_ra_peek(s, 0x1FFF, buf, 1), 1);
        CHECK_EQ(buf[0], 0xA5);
        /* served from the start, zeros until written: rcheevos checks every address once as the game loads and turns
         * off for good the achievements whose address is not served (final review, 2026-12-14) */
        CHECK_EQ(sms_ra_peek(s, 0x2000, buf, 1), 1);
        CHECK_EQ(buf[0], 0);
        CHECK_EQ(sms_ra_peek(s, 0x1FF0, buf, 0x20), 0x20);
        sms_mem_write(s, 0xFFFC, 0x08); /* the game switches its RAM on and writes it */
        sms_mem_write(s, 0x8000, 0x77);
        sms_mem_write(s, 0xFFFC, 0x0C); /* the second half */
        sms_mem_write(s, 0xBFFF, 0x66);
        sms_mem_write(s, 0xFFFC, 0x00); /* and off again: still served */
        CHECK_EQ(sms_ra_peek(s, 0x2000, buf, 1), 1);
        CHECK_EQ(buf[0], 0x77);
        CHECK_EQ(sms_ra_peek(s, 0x9FFF, buf, 1), 1);
        CHECK_EQ(buf[0], 0x66);
        CHECK_EQ(sms_ra_peek(s, 0x9FFF, buf, 2), 1); /* the end of the map */
        CHECK_EQ(sms_ra_peek(s, 0xA000, buf, 1), 0);
        sms_destroy(s);
    }
    sms_t *s = plain(SMS_CONSOLE_SG, 32); /* 1 KiB of system RAM, 8 KiB of work RAM at $8000 */
    uint8_t buf[0x500];
    s->ram[0x3FF] = 0x42;
    CHECK_EQ(sms_ra_peek(s, 0x3FF, buf, 1), 1);
    CHECK_EQ(buf[0], 0x42);
    CHECK_EQ(sms_ra_peek(s, 0x0000, buf, 0x500), 0x400); /* stops: no 8 KiB at $C000 */
    CHECK_EQ(sms_ra_peek(s, 0x2000, buf, 1), 0);         /* no RAM at $2000 */
    sms_mem_write(s, 0x8001, 0x33);
    CHECK_EQ(sms_ra_peek(s, 0x4001, buf, 1), 1);
    CHECK_EQ(buf[0], 0x33);
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SG, 48); /* a 48 KiB cartridge: ROM at $8000, no work RAM */
    CHECK_EQ(sms_ra_peek(s, 0x4000, buf, 1), 0);
    sms_destroy(s);
}

/* Reading changes nothing: a state saved before and after 1,000 reads over the whole range is the same. */
TEST(sms_ra_peek_no_side_effects) {
    sms_t *s = plain(SMS_CONSOLE_SMS, 64);
    sms_mem_write(s, 0xFFFC, 0x08);
    sms_mem_write(s, 0x8000, 1);
    sms_run_frame(s);
    size_t size = sms_state_size(s);
    uint8_t *before = malloc(size), *after = malloc(size), buf[64];
    sms_state_save(s, before, size);
    for (uint32_t i = 0; i < 1000; i++) sms_ra_peek(s, i * 97 % 0x10000, buf, 64);
    sms_state_save(s, after, size);
    CHECK(!memcmp(before, after, size));
    free(before);
    free(after);
    sms_destroy(s);
}
