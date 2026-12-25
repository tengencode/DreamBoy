#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Review Focus 1: files that lie about their size. */
TEST(snes_load_sizes) {
    static const size_t bad[] = {0, 1, 0x8000 - 1, 512, (8u << 20) + 1, (8u << 20) + 513};
    static const size_t good[] = {0x8000, 96u << 10, 478u << 10, 3u << 20, 4u << 20, 6u << 20, 8u << 20};
    uint8_t *buf = calloc(1, (8u << 20) + 1024);
    snes_t *s = snes_create();
    CHECK(s != NULL);
    CHECK_EQ(snes_load_rom(s, NULL, 0x8000), SNES_ERR_ROM);
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK_EQ(snes_load_rom(s, buf, bad[i]), SNES_ERR_ROM);
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) CHECK_EQ(snes_load_rom(s, buf, good[i]), SNES_OK);
    /* On an error a loaded machine keeps its game, its cartridge RAM and its WRAM. */
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 64, 0x02, 0x03, &size);
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    uint32_t crc = snes_rom_crc32(s);
    CHECK_EQ(crc, snestu_crc32(rom, size));
    CHECK_EQ(snes_wram(s)[7], 0x55); /* the power-on pattern */
    s->sram[5] = 0x12;
    s->wram[7] = 0x34;
    CHECK_EQ(snes_load_rom(s, buf, 1), SNES_ERR_ROM);
    rom[0x7FD6] = 0x43; /* a chip the core does not have */
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_ERR_UNSUPPORTED_CART);
    CHECK_EQ(snes_rom_crc32(s), crc);
    CHECK_EQ(s->sram[5], 0x12);
    CHECK_EQ(s->wram[7], 0x34);
    CHECK_EQ(snes_debug_cart(s)->ram_size, 0x2000);
    CHECK_EQ(snes_debug_cart(s)->chip, SNES_CHIP_NONE);
    snes_destroy(s);
    snes_destroy(NULL);
    free(rom);
    free(buf);
}

TEST(snes_copier_header) {
    static const size_t kibs[] = {32, 1024};
    for (size_t k = 0; k < 2; k++) {
        size_t size;
        uint8_t *rom = snestu_rom(SNES_MAP_LOROM, kibs[k], 0, 0, &size);
        uint8_t *file = malloc(size + 512);
        memset(file, 0xEE, 512);
        memcpy(file + 512, rom, size);
        snes_t *s = snes_create();
        CHECK_EQ(snes_load_rom(s, file, size + 512), SNES_OK);
        CHECK_EQ(snes_debug_cart(s)->header_at, 0x7FC0);
        CHECK_EQ(s->rom_size, size);
        CHECK(!memcmp(s->rom, rom, size));
        CHECK_EQ(snes_rom_crc32(s), snestu_crc32(file, size + 512)); /* the copier header counts */
        snes_destroy(s);
        free(file);
        free(rom);
    }
    /* 33 KiB is not 512 more than a multiple of 8 KiB: nothing is skipped. */
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 32, 0, 0, &size);
    uint8_t *file = malloc(33 * 1024);
    memcpy(file, rom, size);
    memset(file + size, 0xEE, 1024);
    snes_t *s = snes_create();
    CHECK_EQ(snes_load_rom(s, file, 33 * 1024), SNES_OK);
    CHECK_EQ(s->rom_size, 33 * 1024);
    CHECK(!memcmp(s->rom, file, 33 * 1024));
    CHECK_EQ(snes_debug_cart(s)->header_at, 0x7FC0);
    CHECK_EQ(snes_rom_crc32(s), snestu_crc32(file, 33 * 1024));
    snes_destroy(s);
    free(file);
    free(rom);
}

static size_t pow2_ceil(size_t n) {
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

/* The boards' rule, written as the rule reads: the largest power of two, then the rest (mirrored the same way)
 * repeated up to the next power of two. */
static size_t mirror_ref(size_t a, size_t n) {
    if (a < n) return a;
    size_t p = pow2_ceil(n) / 2;
    return p + mirror_ref((a - p) % pow2_ceil(n - p), n - p);
}

/* Every 4-byte word holds its own offset, so any wrong copy shows. */
static uint8_t *pattern(size_t n) {
    uint8_t *r = malloc(n);
    for (size_t i = 0; i < n; i += 4)
        r[i] = (uint8_t)i, r[i + 1] = (uint8_t)(i >> 8), r[i + 2] = (uint8_t)(i >> 16), r[i + 3] = (uint8_t)(i >> 24);
    return r;
}

TEST(snes_mirroring) {
    static const struct {
        size_t size, from, len;
    } cases[] = {{96u << 10, 64u << 10, 32u << 10}, {3u << 20, 2u << 20, 1u << 20}, {6u << 20, 4u << 20, 2u << 20}};
    snes_t *s = snes_create();
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        uint8_t *rom = pattern(cases[i].size);
        CHECK_EQ(snes_load_rom(s, rom, cases[i].size), SNES_OK);
        CHECK_EQ(s->rom_mask + 1ull, pow2_ceil(cases[i].size));
        CHECK(!memcmp(s->rom, rom, cases[i].size));
        CHECK(!memcmp(s->rom + cases[i].size, rom + cases[i].from, cases[i].len));
        free(rom);
    }
    size_t n = 478u << 10;
    uint8_t *rom = pattern(n);
    CHECK_EQ(snes_load_rom(s, rom, n), SNES_OK);
    CHECK_EQ(s->rom_mask, (512u << 10) - 1);
    for (size_t a = 0; a < (512u << 10); a += 2048) CHECK(!memcmp(s->rom + a, rom + mirror_ref(a, n), 4));
    free(rom);
    snes_destroy(s);
}

TEST(snes_header_scoring) {
    static const struct {
        snes_map_t map;
        size_t kib;
        uint32_t at;
    } cases[] = {{SNES_MAP_LOROM, 1024, 0x7FC0},
                 {SNES_MAP_HIROM, 1024, 0xFFC0},
                 {SNES_MAP_EXHIROM, 6144, 0x40FFC0},
                 {SNES_MAP_EXLOROM, 6144, 0x407FC0}};
    snes_cart_info_t info;
    for (size_t i = 0; i < 4; i++) {
        for (int careless = 0; careless < 2; careless++) {
            size_t size;
            uint8_t *rom = snestu_rom(cases[i].map, cases[i].kib, 0, 0, &size);
            if (careless) memset(rom + cases[i].at + 0x1C, 0, 4); /* the checksum pair left 0 */
            CHECK(snes_cart_parse(rom, size, &info));
            CHECK_EQ(info.map, cases[i].map);
            CHECK_EQ(info.header_at, cases[i].at);
            CHECK_EQ(info.pair_ok, !careless);
            CHECK(!info.fastrom);
            free(rom);
        }
    }
    /* A LoROM file whose HiROM place holds text is LoROM. */
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 1024, 0, 0, &size);
    for (int k = 0; k < 64; k++) rom[0xFFC0 + k] = (uint8_t)('A' + k % 26);
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK_EQ(info.map, SNES_MAP_LOROM);
    rom[0x7FD5] = 0x30; /* FastROM */
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK(info.fastrom);
    CHECK_EQ(info.map, SNES_MAP_LOROM);
    free(rom);
    /* A 32 KiB file can only be LoROM; the layout found is the loaded one. */
    uint8_t *zeros = calloc(1, 0x8000);
    CHECK(snes_cart_parse(zeros, 0x8000, &info));
    CHECK_EQ(info.map, SNES_MAP_LOROM);
    CHECK(!snes_cart_parse(zeros, 0x8000 - 1, &info));
    CHECK(!snes_cart_parse(NULL, 0x8000, &info));
    free(zeros);
    rom = snestu_rom(SNES_MAP_HIROM, 512, 0, 0, &size);
    snes_t *s = snes_create();
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK_EQ(snes_debug_cart(s)->map, SNES_MAP_HIROM);
    snes_destroy(s);
    free(rom);
}

/* Review Focus 1: a header made of nonsense loads, its RAM clamped, and nothing reads out of bounds. */
TEST(snes_header_garbage) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 1024, 0, 0, &size);
    uint8_t *h = rom + 0x7FC0;
    h[0x15] = 0xFF, h[0x17] = 0xFF, h[0x18] = 0x0F, h[0x3C] = h[0x3D] = 0;
    snes_t *s = snes_create();
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK_EQ(snes_debug_cart(s)->map, SNES_MAP_LOROM);
    CHECK_EQ(snes_debug_cart(s)->ram_size, 0x20000);
    CHECK_EQ(s->sram_mask, 0x1FFFF);
    h[0x18] = 0xFF;
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK_EQ(snes_debug_cart(s)->ram_size, 0x20000);
    /* A reset vector into zeros: still LoROM. */
    h[0x3C] = 0x00, h[0x3D] = 0x90;
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK_EQ(snes_debug_cart(s)->map, SNES_MAP_LOROM);
    snes_destroy(s);
    free(rom);
}

/* Sets the last four bytes so the whole buffer's CRC-32 is `want`: the CRC register run backwards 32 bits. */
static void forge_crc(uint8_t *p, size_t n, uint32_t want) {
    uint32_t reg = ~want;
    for (int k = 0; k < 32; k++) reg = reg & 0x80000000u ? ((reg ^ 0xEDB88320u) << 1) | 1 : reg << 1;
    uint32_t w = reg ^ ~snestu_crc32(p, n - 4);
    p[n - 4] = (uint8_t)w, p[n - 3] = (uint8_t)(w >> 8), p[n - 2] = (uint8_t)(w >> 16), p[n - 1] = (uint8_t)(w >> 24);
}

TEST(snes_chips) {
    static const struct {
        uint8_t map, chip;
        snes_chip_t want;
        bool battery;
        snes_err_t err;
    } cases[] = {
        {0x20, 0x00, SNES_CHIP_NONE, false, SNES_OK},
        {0x20, 0x01, SNES_CHIP_NONE, false, SNES_OK},
        {0x20, 0x02, SNES_CHIP_NONE, true, SNES_OK},
        {0x20, 0x03, SNES_CHIP_DSP1, false, SNES_OK},
        {0x20, 0x05, SNES_CHIP_DSP1, true, SNES_OK},
        {0x20, 0x13, SNES_CHIP_SUPERFX, false, SNES_OK},
        {0x20, 0x14, SNES_CHIP_SUPERFX, false, SNES_OK},
        {0x20, 0x15, SNES_CHIP_SUPERFX, true, SNES_OK},
        {0x20, 0x1A, SNES_CHIP_SUPERFX, true, SNES_OK},
        {0x23, 0x32, SNES_CHIP_SA1, true, SNES_OK},
        {0x23, 0x34, SNES_CHIP_SA1, false, SNES_OK},
        {0x23, 0x35, SNES_CHIP_SA1, true, SNES_OK},
        {0x20, 0x43, SNES_CHIP_OTHER, false, SNES_ERR_UNSUPPORTED_CART},
        {0x20, 0x55, SNES_CHIP_OTHER, true, SNES_ERR_UNSUPPORTED_CART},
        {0x20, 0xF3, SNES_CHIP_OTHER, false, SNES_ERR_UNSUPPORTED_CART},
        {0x20, 0xF5, SNES_CHIP_OTHER, true, SNES_ERR_UNSUPPORTED_CART},
        {0x20, 0xF6, SNES_CHIP_OTHER, true, SNES_ERR_UNSUPPORTED_CART},
        {0x20, 0xF9, SNES_CHIP_OTHER, false, SNES_ERR_UNSUPPORTED_CART},
    };
    snes_t *s = snes_create();
    snes_cart_info_t info;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        size_t size;
        uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, cases[i].chip, 0x03, &size);
        rom[0x7FD5] = cases[i].map;
        CHECK(snes_cart_parse(rom, size, &info));
        CHECK_EQ(info.map, SNES_MAP_LOROM);
        CHECK_EQ(info.chip, cases[i].want);
        CHECK_EQ(info.battery, cases[i].battery);
        CHECK_EQ(snes_load_rom(s, rom, size), cases[i].err);
        free(rom);
    }
    /* DSP-2, -3 and -4 carry DSP-1's chip bytes: their CRC-32s (without a copier header) are refused. */
    static const uint32_t others[] = {0x7A1BA194, 0xAA79FA33, 0x4DC3D903, 0xB9B9DF06, 0x493FDB13, 0xA20BE998};
    for (size_t i = 0; i < 6; i++) {
        size_t size;
        uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 64, 0x03, 0, &size);
        forge_crc(rom, size, others[i]);
        CHECK_EQ(snestu_crc32(rom, size), others[i]);
        CHECK(snes_cart_parse(rom, size, &info));
        CHECK_EQ(info.chip, SNES_CHIP_DSP1);
        CHECK_EQ(snes_load_rom(s, rom, size), SNES_ERR_UNSUPPORTED_CART);
        uint8_t *file = malloc(size + 512);
        memset(file, 0, 512);
        memcpy(file + 512, rom, size);
        CHECK_EQ(snes_load_rom(s, file, size + 512), SNES_ERR_UNSUPPORTED_CART);
        rom[0x7FD6] = 0x00; /* the same bytes without a DSP: a plain cartridge */
        CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
        free(file);
        free(rom);
    }
    snes_destroy(s);
}

TEST(snes_ram_size) {
    static const uint8_t bytes[] = {0, 1, 3, 5, 7};
    static const uint32_t sizes[] = {0, 0x800, 0x2000, 0x8000, 0x20000};
    snes_t *s = snes_create();
    for (size_t i = 0; i < 5; i++) {
        size_t size;
        uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0x02, bytes[i], &size);
        CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
        CHECK_EQ(snes_debug_cart(s)->ram_size, sizes[i]);
        CHECK_EQ(s->sram != NULL, sizes[i] != 0);
        if (sizes[i]) {
            CHECK_EQ(s->sram_mask + 1, sizes[i]);
            CHECK_EQ(s->sram[0], 0xFF);
            CHECK_EQ(s->sram[s->sram_mask], 0xFF);
        }
        free(rom);
    }
    snes_destroy(s);
    /* Super FX: the extended header's expansion-RAM byte ($FFBD) when $FFDA is $33, else 32 KiB. */
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 1024, 0x15, 0x00, &size);
    snes_cart_info_t info;
    rom[0x7FDA] = 0x33;
    rom[0x7FBD] = 5;
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK_EQ(info.ram_size, 0x8000);
    rom[0x7FBD] = 6;
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK_EQ(info.ram_size, 0x10000);
    rom[0x7FDA] = 0x00;
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK_EQ(info.ram_size, 0x8000);
    free(rom);
    /* 21b: Super FX RAM at most 128 KiB (banks $70-$71), SA-1 BW-RAM at most 256 KiB. */
    static const int fx_bytes[] = {7, 8};
    for (int i = 0; i < 2; i++) {
        rom = snestu_fx_rom(1024, 0x15, fx_bytes[i], &size);
        CHECK(snes_cart_parse(rom, size, &info));
        CHECK_EQ(info.chip, SNES_CHIP_SUPERFX);
        CHECK_EQ(info.ram_size, 0x20000);
        free(rom);
    }
    rom = snestu_fx_rom(1024, 0x15, -1, &size);
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK_EQ(info.ram_size, 0x8000);
    free(rom);
    static const uint8_t sa1_bytes[] = {8, 9};
    for (int i = 0; i < 2; i++) {
        rom = snestu_sa1_rom(1024, 0x35, sa1_bytes[i], &size);
        CHECK(snes_cart_parse(rom, size, &info));
        CHECK_EQ(info.chip, SNES_CHIP_SA1);
        CHECK_EQ(info.ram_size, 0x40000);
        free(rom);
    }
}

/* The Super FX's generation by chip byte (21b plan, Task 1): $13 / $14 / $1A the first (VCR $01), $15 the second. */
TEST(snes_gsu_generation) {
    static const uint8_t chips[] = {0x13, 0x14, 0x1A, 0x15};
    for (int i = 0; i < 4; i++) {
        size_t size;
        uint8_t *rom = snestu_fx_rom(1024, chips[i], 5, &size);
        snes_cart_info_t info;
        CHECK(snes_cart_parse(rom, size, &info));
        CHECK_EQ(info.chip, SNES_CHIP_SUPERFX);
        CHECK_EQ(info.gsu2, chips[i] == 0x15);
        free(rom);
    }
    size_t size;
    uint8_t *rom = snestu_sa1_rom(1024, 0x35, 5, &size);
    snes_cart_info_t info;
    CHECK(snes_cart_parse(rom, size, &info));
    CHECK(!info.gsu2);
    free(rom);
}
