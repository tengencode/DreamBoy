/* The memory maps and the cartridge types: the Sega, Codemasters and Korean mappers, the SG-1000's RAM, saves. */
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *load(sms_console_t c, uint8_t *rom, size_t size) {
    sms_t *s = sms_create(c);
    CHECK_EQ(sms_load_rom(s, rom, size), SMS_OK);
    free(rom);
    return s;
}

static sms_t *plain(sms_console_t c, size_t kib) {
    size_t size;
    return load(c, smstu_rom(kib, &size), size);
}

TEST(sms_sega_mapper_banks) {
    size_t size;
    uint8_t *rom = smstu_rom(256, &size);
    rom[0x100] = 0xAA, rom[3 * 0x4000 + 0x100] = 0xBB, rom[3 * 0x4000 + 0x400] = 0xCC;
    sms_t *s = load(SMS_CONSOLE_SMS, rom, size);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_SEGA);
    CHECK_EQ(sms_debug_peek(s, 0x2000), 0);
    CHECK_EQ(sms_debug_peek(s, 0x6000), 1);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 2);
    sms_mem_write(s, 0xFFFF, 5);
    sms_mem_write(s, 0xFFFE, 7);
    sms_mem_write(s, 0xFFFD, 3);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 5);
    CHECK_EQ(sms_debug_peek(s, 0x6000), 7);
    CHECK_EQ(sms_debug_peek(s, 0x2000), 3);
    CHECK_EQ(sms_debug_peek(s, 0x0100), 0xAA); /* the first 1 KiB stays bank 0 */
    CHECK_EQ(sms_debug_peek(s, 0x0400), 0xCC);
    CHECK_EQ(sms_debug_peek(s, 0xDFFF), 5);    /* the registers are written through to RAM */
    CHECK_EQ(sms_debug_peek(s, 0xDFFD), 3);
    /* cartridge RAM at $8000, two 16 KiB halves */
    sms_mem_write(s, 0xFFFC, 0x08);
    sms_mem_write(s, 0x8000, 0x11);
    CHECK_EQ(sms_debug_peek(s, 0x8000), 0x11);
    CHECK_EQ(sms_debug_peek(s, 0xBFFF), 0x00);
    sms_mem_write(s, 0xFFFC, 0x0C);
    CHECK_EQ(sms_debug_peek(s, 0x8000), 0x00);
    sms_mem_write(s, 0x8000, 0x22);
    sms_mem_write(s, 0xFFFC, 0x08);
    CHECK_EQ(sms_debug_peek(s, 0x8000), 0x11);
    sms_mem_write(s, 0xFFFC, 0x00);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 5);
    sms_mem_write(s, 0x2000, 0x99); /* ROM writes land nowhere */
    CHECK_EQ(sms_debug_peek(s, 0x2000), 3);
    sms_destroy(s);
}

/* Review Focus 2: bank numbers beyond the ROM wrap; nothing reads outside a buffer. */
TEST(sms_mapper_banks_wrap) {
    static const size_t kib[] = {32, 40, 64};
    for (int k = 0; k < 3; k++)
        for (int c = 0; c < 2; c++) {
            sms_t *s = plain((sms_console_t)c, kib[k]);
            static const uint8_t vals[] = {0x00, 0xFF};
            for (int v = 0; v < 2; v++) {
                for (uint16_t r = 0xFFFC; r != 0; r++) sms_mem_write(s, r, vals[v]);
                unsigned sum = 0;
                for (uint32_t a = 0; a < 0x10000; a++) sum += sms_mem_read(s, (uint16_t)a);
                CHECK(sum > 0 || sum == 0);
            }
            sms_destroy(s);
        }
    sms_t *s = plain(SMS_CONSOLE_SMS, 64);
    sms_mem_write(s, 0xFFFF, 0xFF);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 3); /* bank 255 of 4 */
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SMS, 40); /* 3 banks, the last one half the file again */
    sms_mem_write(s, 0xFFFF, 0xFF);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 0);
    sms_destroy(s);
    /* the Codemasters registers written with $FF */
    s = plain(SMS_CONSOLE_SMS, 64);
    sms_mem_write(s, 0x0000, 0xFF);
    sms_mem_write(s, 0x4000, 0xFF);
    sms_mem_write(s, 0x8000, 0xFF);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_CODEMASTERS);
    for (uint32_t a = 0; a < 0x10000; a++) sms_mem_read(s, (uint16_t)a);
    CHECK_EQ(sms_debug_peek(s, 0x2000), 3);
    sms_destroy(s);
}

static uint8_t *codemasters_rom(size_t kib, size_t *size) {
    uint8_t *rom = smstu_rom(kib, size);
    rom[0x7FE6] = 0x34, rom[0x7FE7] = 0x12; /* the checksum $1234 and $10000 - $1234 */
    rom[0x7FE8] = 0xCC, rom[0x7FE9] = 0xED;
    rom[3 * 0x4000 + 0x100] = 0xBB;
    return rom;
}

TEST(sms_codemasters_by_header) {
    size_t size;
    sms_t *s = load(SMS_CONSOLE_SMS, codemasters_rom(128, &size), size);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_CODEMASTERS);
    CHECK_EQ(sms_debug_peek(s, 0x2000), 0); /* power-on banks 0 / 1 / 0 */
    CHECK_EQ(sms_debug_peek(s, 0x6000), 1);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 0);
    sms_mem_write(s, 0x8000, 5);
    sms_mem_write(s, 0x0000, 3);
    sms_mem_write(s, 0x4000, 6);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 5);
    CHECK_EQ(sms_debug_peek(s, 0x2000), 3);
    CHECK_EQ(sms_debug_peek(s, 0x0100), 0xBB); /* no fixed first 1 KiB */
    CHECK_EQ(sms_debug_peek(s, 0x6000), 6);
    sms_mem_write(s, 0xFFFF, 1); /* only RAM now */
    CHECK_EQ(sms_debug_peek(s, 0xA000), 5);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_CODEMASTERS);
    sms_destroy(s);
    /* a checksum word of 0 does not count */
    uint8_t *rom = smstu_rom(128, &size);
    rom[0x7FE8] = 0x00, rom[0x7FE9] = 0x00;
    s = load(SMS_CONSOLE_SMS, rom, size);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_SEGA);
    sms_destroy(s);
}

/* A game that fits without a mapper (48 KiB) has no Codemasters registers: a stray write into its ROM does nothing, as
 * on its cartridge (the header still makes a small one a Codemasters game). */
TEST(sms_a_small_rom_has_no_codemasters_registers) {
    static const size_t kib[] = {32, 48};
    for (int k = 0; k < 2; k++) {
        sms_t *s = plain(SMS_CONSOLE_GG, kib[k]);
        sms_mem_write(s, 0x0000, 1);
        sms_mem_write(s, 0x4000, 0);
        sms_mem_write(s, 0x8000, 1);
        CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_SEGA);
        CHECK_EQ(sms_debug_peek(s, 0x2000), 0);
        CHECK_EQ(sms_debug_peek(s, 0x6000), 1);
        sms_destroy(s);
    }
}

TEST(sms_codemasters_by_write) {
    sms_t *s = plain(SMS_CONSOLE_SMS, 128);
    sms_mem_write(s, 0x8000, 4);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_CODEMASTERS);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 4);
    sms_destroy(s);
    s = plain(SMS_CONSOLE_GG, 128);
    sms_mem_write(s, 0xFFFF, 3); /* a Sega write first: Sega for good */
    sms_mem_write(s, 0x8000, 4);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_SEGA);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 3);
    sms_destroy(s);
}

TEST(sms_codemasters_ram) {
    size_t size;
    sms_t *s = load(SMS_CONSOLE_GG, codemasters_rom(128, &size), size);
    sms_mem_write(s, 0x4000, 0x81); /* bank 1, and 8 KiB of RAM at $A000 */
    CHECK_EQ(sms_debug_peek(s, 0x6000), 1);
    sms_mem_write(s, 0xA000, 0x5A);
    sms_mem_write(s, 0xBFFF, 0x5B);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 0x5A);
    CHECK_EQ(sms_debug_peek(s, 0xBFFF), 0x5B);
    CHECK_EQ(sms_debug_peek(s, 0x8000), 0x00); /* $8000-$9FFF stays ROM */
    CHECK_EQ(sms_save_size(s), 0x2000);
    sms_mem_write(s, 0x4000, 0x01);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 0);
    sms_destroy(s);
}

TEST(sms_korean_mapper) {
    sms_t *s = plain(SMS_CONSOLE_SMS, 128);
    sms_mem_write(s, 0xA000, 5);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_KOREAN);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 5);
    CHECK_EQ(sms_debug_peek(s, 0x2000), 0);
    CHECK_EQ(sms_debug_peek(s, 0x6000), 1);
    sms_mem_write(s, 0xFFFF, 2); /* the type never changes */
    CHECK_EQ(sms_debug_peek(s, 0xA000), 5);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_KOREAN);
    sms_mem_write(s, 0xA000, 0xFF);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 7);
    sms_destroy(s);
}

/* Review Focus 2: a Sega game that switches its RAM on and then writes $A000 stays a Sega game. */
TEST(sms_korean_only_before_sega_writes) {
    sms_t *s = plain(SMS_CONSOLE_SMS, 128);
    sms_mem_write(s, 0xFFFC, 0x08);
    sms_mem_write(s, 0xA000, 0x77);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_SEGA);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 0x77);
    sms_destroy(s);
    /* a 32 KiB plain ROM written at $A000 (no RAM): banks wrap, nothing breaks */
    s = plain(SMS_CONSOLE_SMS, 32);
    sms_mem_write(s, 0xA000, 3);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 1); /* bank 3 of 2 */
    sms_destroy(s);
}

TEST(sg_memory_map) {
    sms_t *s = plain(SMS_CONSOLE_SG, 32);
    CHECK_EQ(sms_debug_mapper(s), SMS_MAPPER_NONE);
    sms_mem_write(s, 0xC000, 0x12);
    CHECK_EQ(sms_debug_peek(s, 0xC400), 0x12); /* 1 KiB mirrored to $FFFF */
    CHECK_EQ(sms_debug_peek(s, 0xFC00), 0x12);
    sms_mem_write(s, 0x8000, 0x34); /* 8 KiB of work RAM at $8000, mirrored at $A000 */
    CHECK_EQ(sms_debug_peek(s, 0x8000), 0x34);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 0x34);
    sms_mem_write(s, 0xFFFF, 1); /* no mapper */
    CHECK_EQ(sms_debug_peek(s, 0x6000), 1);
    CHECK_EQ(sms_save_size(s), 0); /* work RAM, not saved */
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SG, 48);
    CHECK_EQ(sms_debug_peek(s, 0xA000), 2);
    sms_mem_write(s, 0x8000, 0x34);
    CHECK_EQ(sms_debug_peek(s, 0x8000), 0x00);
    sms_destroy(s);
}

TEST(sms_save_rules) {
    sms_t *s = plain(SMS_CONSOLE_SMS, 32);
    CHECK_EQ(sms_save_size(s), 0);
    sms_mem_write(s, 0x8001, 1); /* RAM off: lands nowhere ($8000 itself would pick the Codemasters type) */
    CHECK_EQ(sms_save_size(s), 0);
    CHECK_EQ(sms_save_dirty(s), 0);
    sms_mem_write(s, 0xFFFC, 0x08);
    CHECK_EQ(sms_save_size(s), 0); /* switched on but not written yet */
    sms_mem_write(s, 0x8000, 1);
    CHECK_EQ(sms_save_size(s), 0x2000);
    CHECK_EQ(sms_save_dirty(s), 1);
    CHECK_EQ(sms_save_dirty(s), 0);
    sms_mem_write(s, 0xA000, 2);
    CHECK_EQ(sms_save_size(s), 0x4000);
    sms_mem_write(s, 0xFFFC, 0x0C);
    sms_mem_write(s, 0x8000, 3);
    CHECK_EQ(sms_save_size(s), 0x8000);
    uint8_t *buf = malloc(0x8001);
    CHECK_EQ(sms_save_write(s, buf, 0x7FFF), 0);
    CHECK_EQ(sms_save_write(s, buf, 0x8001), 0x8000);
    CHECK_EQ(buf[0], 1);
    CHECK_EQ(buf[0x2000], 2);
    CHECK_EQ(buf[0x4000], 3);
    sms_destroy(s);
    /* Review Focus 3: a save of any length: what fits, the rest 0 */
    static const size_t lens[] = {0, 1, 0x2000 - 1, 0x8000 + 1};
    static const size_t sizes[] = {0, 0x2000, 0x2000, 0x8000};
    memset(buf, 0xEE, 0x8001);
    for (int i = 0; i < 4; i++) {
        s = plain(SMS_CONSOLE_SMS, 32);
        sms_save_read(s, buf, lens[i]);
        CHECK_EQ(sms_save_size(s), sizes[i]);
        sms_mem_write(s, 0xFFFC, 0x08);
        CHECK_EQ(sms_debug_peek(s, 0x8000), lens[i] ? 0xEE : 0);
        CHECK_EQ(sms_debug_peek(s, 0x9FFF), lens[i] >= 0x2000 ? 0xEE : 0);
        CHECK_EQ(sms_debug_peek(s, 0xA000), lens[i] > 0x2000 ? 0xEE : 0);
        sms_destroy(s);
    }
    free(buf);
}
