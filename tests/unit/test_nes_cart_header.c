#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

static nes_err_t load(const uint8_t *rom, size_t size, nes_t **out) {
    nes_t *n = nes_create();
    nes_err_t err = nes_load_rom(n, rom, size);
    if (out) *out = n;
    else nes_destroy(n);
    return err;
}

/* NES 2.0: byte 7 bits 2-3 = 2. */
static void make_nes2(uint8_t *rom) {
    rom[7] = (uint8_t)((rom[7] & 0xF3) | 0x08);
}

TEST(nes_load_nrom) {
    size_t len;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &len);
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.mapper, 0);
    CHECK_EQ(n->info.prg_size, 0x8000);
    CHECK_EQ(n->info.chr_size, 0x2000);
    CHECK_EQ(n->info.mirroring, MIRROR_H);
    CHECK(!n->info.nes2);
    nes_destroy(n);
    free(rom);
    rom = nestu_rom(16, 8, 0, 1, &len); /* vertical */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.prg_size, 0x4000);
    CHECK_EQ(n->info.mirroring, MIRROR_V);
    nes_destroy(n);
    free(rom);
    rom = nestu_rom(16, 8, 0, 0x08, &len); /* four-screen */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.mirroring, MIRROR_FOUR);
    nes_destroy(n);
    free(rom);
}

TEST(nes_load_rejects) {
    size_t len;
    uint8_t *rom = nestu_rom(16, 8, 0, 0, &len);
    CHECK_EQ(load(rom, 0, NULL), NES_ERR_ROM);
    CHECK_EQ(load(rom, 15, NULL), NES_ERR_ROM);
    CHECK_EQ(load(rom, 16, NULL), NES_ERR_ROM);
    CHECK_EQ(load(NULL, len, NULL), NES_ERR_ROM);
    rom[3] = 0x1B;
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    rom[3] = 0x1A;
    rom[4] = 0; /* no PRG */
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    free(rom);

    static const int bad[] = {5, 9, 24, 69, 85};
    static const int good[] = {0, 1, 2, 3, 4, 7, 11, 30, 34, 66, 71};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        rom = nestu_rom(32, 8, bad[i], 0, &len);
        CHECK_EQ(load(rom, len, NULL), NES_ERR_UNSUPPORTED_CART);
        free(rom);
    }
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
        rom = nestu_rom(32, 8, good[i], 0, &len);
        nes_t *n;
        CHECK_EQ(load(rom, len, &n), NES_OK);
        CHECK_EQ(n->info.mapper, good[i]);
        nes_destroy(n);
        free(rom);
    }
}

TEST(nes_load_nes2_fields) {
    size_t len;
    uint8_t *rom = nestu_rom(32, 8, 4, 0x02, &len); /* MMC3, battery */
    make_nes2(rom);
    rom[8] = 0x10;  /* submapper 1, mapper bits 8-11 = 0 */
    rom[10] = 0x70; /* PRG-RAM none, PRG-NVRAM 64 << 7 = 8 KiB */
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK(n->info.nes2);
    CHECK(n->info.battery);
    CHECK_EQ(n->info.mapper, 4);
    CHECK_EQ(n->info.submapper, 1);
    CHECK_EQ(n->info.prg_ram_size, 0);
    CHECK_EQ(n->info.nvram_size, 0x2000);
    nes_destroy(n);

    rom[10] = 0x07; /* PRG-RAM 8 KiB, no NVRAM */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.prg_ram_size, 0x2000);
    CHECK_EQ(n->info.nvram_size, 0);
    nes_destroy(n);

    rom[8] = 0x01; /* mapper 256 + 4 */
    CHECK_EQ(load(rom, len, NULL), NES_ERR_UNSUPPORTED_CART);
    rom[8] = 0x00;

    /* The exponent-multiplier size: byte 9's PRG nibble 0xF, byte 4 = EEEEEEMM, 2^E * (MM * 2 + 1). */
    rom[9] = 0x0F;
    rom[4] = 15 << 2; /* 2^15 * 1 = 32 KiB */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.prg_size, 0x8000);
    CHECK_EQ(n->info.chr_size, 0x2000);
    nes_destroy(n);
    /* The plain size's high nibble: byte 9 low nibble 1 → 256 + byte 4 banks of 16 KiB: too big for this file. */
    rom[9] = 0x01;
    rom[4] = 2;
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    free(rom);
}

TEST(nes_load_chr_ram) {
    size_t len;
    uint8_t *rom = nestu_rom(32, 0, 2, 0, &len);
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.chr_size, 0);
    CHECK_EQ(n->info.chr_ram_size, 0x2000);
    CHECK_EQ(n->info.prg_ram_size + n->info.nvram_size, 0x2000); /* iNES says nothing: 8 KiB */
    nes_destroy(n);

    make_nes2(rom);
    rom[11] = 0x09; /* CHR-RAM 64 << 9 = 32 KiB */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.chr_ram_size, 0x8000);
    CHECK_EQ(n->info.prg_ram_size + n->info.nvram_size, 0); /* NES 2.0 says none */
    nes_destroy(n);
    free(rom);

    rom = nestu_rom(32, 8, 0, 0x02, &len); /* CHR-ROM: no CHR-RAM; battery: the 8 KiB are NVRAM */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.chr_ram_size, 0);
    CHECK_EQ(n->info.nvram_size, 0x2000);
    CHECK_EQ(n->info.prg_ram_size, 0);
    nes_destroy(n);
    free(rom);
}

TEST(nes_load_trainer) {
    size_t len;
    uint8_t *rom = nestu_rom(16, 8, 0, 0x04, &len);
    for (int i = 0; i < 512; i++) rom[16 + i] = (uint8_t)(i ^ 0xA5);
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK(n->info.trainer);
    for (int i = 0; i < 512; i++) CHECK_EQ(nes_debug_peek(n, (uint16_t)(0x7000 + i)), (uint8_t)(i ^ 0xA5));
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0); /* PRG starts after the trainer */
    CHECK_EQ(nes_debug_peek(n, 0xA000), 1);
    CHECK_EQ(nes_debug_peek(n, 0xFFFD), 0x80);
    nes_destroy(n);
    free(rom);
}

TEST(nes_load_diskdude_junk) {
    size_t len;
    uint8_t *rom = nestu_rom(32, 8, 1, 0, &len);
    memcpy(rom + 7, "DiskDude!", 9); /* a dumping tool's signature over bytes 7-15 */
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.mapper, 1);
    CHECK(!n->info.nes2);
    nes_destroy(n);
    memset(rom + 7, 0, 9);
    rom[7] = 0x40;            /* a real-looking upper nibble ... */
    memcpy(rom + 12, "Junk", 4); /* ... but junk in 12-15: ignored all the same */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.mapper, 1);
    nes_destroy(n);
    memset(rom + 12, 0, 4); /* a clean header: the nibble counts (0x41 = 65, not supported) */
    CHECK_EQ(load(rom, len, NULL), NES_ERR_UNSUPPORTED_CART);
    free(rom);
}

TEST(nes_load_header_lies) {
    size_t len;
    uint8_t *rom = nestu_rom(32, 16, 0, 0, &len); /* 48 KiB */
    rom[4] = 255;
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    rom[4] = 2;
    rom[5] = 255;
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    rom[5] = 2;

    make_nes2(rom);
    rom[9] = 0x0F;
    rom[4] = 63 << 2 | 3; /* 2^63 * 7 */
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    rom[9] = 0xF0;
    rom[4] = 2;
    rom[5] = 63 << 2 | 3;
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);
    rom[9] = 0x0F;
    rom[5] = 2;
    rom[4] = 10 << 2; /* 1 KiB of PRG: not whole 8 KiB banks */
    CHECK_EQ(load(rom, len, NULL), NES_ERR_ROM);

    /* 24 KiB of PRG (2^13 * 3): loads, and the fourth 8 KiB window wraps to the first bank. */
    rom[4] = 13 << 2 | 1;
    rom[10] = 0xFF; /* PRG-RAM and NVRAM 2 MiB each: big, but allowed */
    rom[11] = 0xFF;
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(n->info.prg_size, 0x6000);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    CHECK_EQ(nes_debug_peek(n, 0xA000), 1);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 2);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 0);
    unsigned sum = 0;
    for (uint32_t a = 0; a <= 0xFFFF; a++) sum += nes_debug_peek(n, (uint16_t)a); /* the sanitizer judges */
    CHECK(sum > 0);
    nes_destroy(n);
    free(rom);

    rom = nestu_rom(16, 0, 0, 0x04, &len);
    CHECK_EQ(load(rom, 16 + 512, NULL), NES_ERR_ROM); /* the trainer bit, and no room for PRG after it */
    free(rom);

    size_t big = 16u * 1024 * 1024 + 1;
    rom = calloc(1, big);
    memcpy(rom, "NES\x1A\x01", 5);
    CHECK_EQ(load(rom, big, NULL), NES_ERR_ROM); /* over 16 MiB */
    CHECK_EQ(load(rom, big - 1, NULL), NES_OK);  /* 16 MiB: trailing bytes are allowed */
    free(rom);
}

static uint32_t crc_bitwise(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
    }
    return c ^ 0xFFFFFFFFu;
}

TEST(nes_crc_is_whole_file) {
    static const uint8_t check[] = "123456789";
    CHECK_EQ(crc_bitwise(check, 9), 0xCBF43926u); /* the test's own CRC is the standard one */
    size_t len;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &len);
    rom[100] = 0x42;
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(nes_rom_crc32(n), crc_bitwise(rom, len));
    CHECK(nes_rom_crc32(n) != crc_bitwise(rom + 16, len - 16));
    nes_destroy(n);
    free(rom);
}

TEST(nes_nrom_map) {
    size_t len;
    uint8_t *rom = nestu_rom(16, 8, 0, 0, &len); /* NROM-128: $8000-$BFFF mirrored at $C000 */
    nes_t *n;
    CHECK_EQ(load(rom, len, &n), NES_OK);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    CHECK_EQ(nes_debug_peek(n, 0xA000), 1);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 0);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 1);
    CHECK_EQ(nes_debug_peek(n, 0xFFFC), 0x00);
    CHECK_EQ(nes_debug_peek(n, 0xFFFD), 0x80);
    CHECK_EQ(nes_debug_peek(n, 0xBFFD), 0x80);
    /* PRG-RAM at $6000-$7FFF, zero at power-on, reads back what was written. */
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0);
    nes_cart_write(n, 0x6000, 0x5A);
    nes_cart_write(n, 0x7FFF, 0xA5);
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0x5A);
    CHECK_EQ(nes_debug_peek(n, 0x7FFF), 0xA5);
    CHECK_EQ(nes_debug_peek(n, 0x2002), 0); /* the chips' registers read 0 here */
    nes_destroy(n);
    free(rom);

    rom = nestu_rom(32, 8, 0, 0, &len); /* NROM-256: flat */
    CHECK_EQ(load(rom, len, &n), NES_OK);
    for (int b = 0; b < 4; b++) CHECK_EQ(nes_debug_peek(n, (uint16_t)(0x8000 + b * 0x2000)), b);
    nes_cart_write(n, 0x8000, 0x77); /* no chip: ROM stays ROM */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    nes_destroy(n);
    free(rom);
}
