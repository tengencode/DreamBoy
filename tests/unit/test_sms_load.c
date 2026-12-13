#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

static uint32_t crc_bitwise(const uint8_t *p, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

/* Review Focus 1: files that lie about their size. */
TEST(sms_load_sizes) {
    static const size_t bad[] = {0, 1, 0x2000 - 1, (4u << 20) + 1};
    static const size_t good[] = {0x2000, 0x8000, 0xA000, 0xC000, 4u << 20};
    uint8_t *buf = calloc(1, (4u << 20) + 1);
    for (int c = 0; c < 3; c++) {
        sms_t *s = sms_create((sms_console_t)c);
        CHECK(s != NULL);
        CHECK_EQ(sms_load_rom(s, NULL, 0x8000), SMS_ERR_ROM);
        for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK_EQ(sms_load_rom(s, buf, bad[i]), SMS_ERR_ROM);
        for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) CHECK_EQ(sms_load_rom(s, buf, good[i]), SMS_OK);
        sms_destroy(s);
    }
    /* On an error a loaded machine keeps its game. */
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[5] = 0x42;
    sms_t *s = sms_create(SMS_CONSOLE_SMS);
    CHECK_EQ(sms_load_rom(s, rom, size), SMS_OK);
    uint32_t crc = sms_rom_crc32(s);
    CHECK_EQ(sms_load_rom(s, buf, 1), SMS_ERR_ROM);
    CHECK_EQ(sms_load_rom(s, buf, (4u << 20) + 1), SMS_ERR_ROM);
    CHECK_EQ(sms_rom_crc32(s), crc);
    CHECK_EQ(sms_debug_peek(s, 5), 0x42);
    sms_destroy(s);
    free(rom);
    free(buf);
}

TEST(sms_load_copier_header) {
    static const size_t kib[] = {16, 64};
    for (int i = 0; i < 2; i++) {
        size_t size = kib[i] * 1024 + 512;
        uint8_t *rom = calloc(1, size);
        for (size_t k = 0; k < size; k++) rom[k] = (uint8_t)(k * 7 + k / 251);
        sms_t *s = sms_create(SMS_CONSOLE_SMS);
        CHECK_EQ(sms_load_rom(s, rom, size), SMS_OK);
        CHECK_EQ(sms_debug_peek(s, 0), rom[512]);
        CHECK_EQ(sms_debug_peek(s, 0x123), rom[512 + 0x123]);
        sms_destroy(s);
        free(rom);
    }
    uint8_t *small = calloc(1, 512);
    sms_t *s = sms_create(SMS_CONSOLE_SMS);
    CHECK_EQ(sms_load_rom(s, small, 512), SMS_ERR_ROM);
    free(small);
    /* 40 KiB is not 512 more than a multiple of 16 KiB: nothing skipped. */
    uint8_t *rom = calloc(1, 0xA000);
    rom[0] = 0x11;
    rom[512] = 0x22;
    CHECK_EQ(sms_load_rom(s, rom, 0xA000), SMS_OK);
    CHECK_EQ(sms_debug_peek(s, 0), 0x11);
    sms_destroy(s);
    free(rom);
}

TEST(sms_crc_is_whole_file) {
    size_t size = 0x4000 + 512;
    uint8_t *rom = calloc(1, size);
    for (size_t k = 0; k < size; k++) rom[k] = (uint8_t)(k ^ (k >> 8));
    sms_t *s = sms_create(SMS_CONSOLE_GG);
    CHECK_EQ(sms_load_rom(s, rom, size), SMS_OK);
    CHECK_EQ(sms_rom_crc32(s), crc_bitwise(rom, size));
    sms_destroy(s);
    free(rom);
}

TEST(sms_create_consoles) {
    static const int w[3] = {256, 160, 256}, h[3] = {192, 144, 192};
    for (int c = 0; c < 3; c++) {
        sms_t *s = sms_create((sms_console_t)c);
        CHECK_EQ(sms_console(s), c);
        CHECK_EQ(sms_width(s), w[c]);
        CHECK_EQ(sms_height(s), h[c]);
        sms_destroy(s);
    }
    CHECK(sms_create((sms_console_t)3) == NULL);
    sms_destroy(NULL);
}
