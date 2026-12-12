/* The discrete-logic cartridge chips: UxROM (2), CNROM (3), AxROM (7), Color Dreams (11), UNROM 512 (30),
 * BNROM / NINA-001 (34), GxROM (66), Camerica (71) (NESdev wiki, one page each). Bus conflicts are not emulated. */
#include <stdlib.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

/* nestu_rom's bank tags: the first byte of each 8 KiB PRG bank and each 1 KiB CHR bank is its number. `nes2_sub`
 * >= 0 makes it a NES 2.0 header with that submapper. */
static nes_t *game(int mapper, size_t prg_kib, size_t chr_kib, uint8_t flags6, int nes2_sub) {
    size_t len;
    uint8_t *rom = nestu_rom(prg_kib, chr_kib, mapper, flags6, &len);
    if (nes2_sub >= 0) {
        rom[7] |= 0x08;
        rom[8] = (uint8_t)(nes2_sub << 4);
    }
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, len), NES_OK);
    free(rom);
    return n;
}

static void wr(nes_t *n, uint16_t addr, uint8_t v) {
    nes_tick(n);
    nes_bus_write(n, addr, v);
}

TEST(nes_uxrom) {
    nes_t *n = game(2, 128, 0, 0, -1);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14);
    wr(n, 0x8000, 3);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 6);
    CHECK_EQ(nes_debug_peek(n, 0xA000), 7);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 15);
    wr(n, 0xFFFF, 0xFD); /* bank 253 of 8: 5 */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 10);
    nes_destroy(n);
}

TEST(nes_cnrom) {
    nes_t *n = game(3, 32, 32, 1, -1);
    wr(n, 0x8000, 2);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0000), 16);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x1C00), 23);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 3);
    CHECK_EQ(n->mirroring, MIRROR_V);
    nes_destroy(n);
}

TEST(nes_axrom) {
    nes_t *n = game(7, 128, 0, 0, -1);
    wr(n, 0x8000, 0x13);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 12);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 15);
    CHECK_EQ(n->mirroring, MIRROR_SINGLE1);
    wr(n, 0x8000, 0x02);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 8);
    CHECK_EQ(n->mirroring, MIRROR_SINGLE0);
    nes_destroy(n);
}

TEST(nes_mapper11) {
    nes_t *n = game(11, 64, 64, 0, -1);
    wr(n, 0x8000, 0x21);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 4);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0000), 16);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x1C00), 23);
    nes_destroy(n);
}

TEST(nes_mapper30) {
    nes_t *n = game(30, 128, 0, 0x08, -1); /* iNES: 32 KiB CHR-RAM; flags 6 bit 3 without bit 0: one screen */
    CHECK_EQ(n->info.chr_ram_size, 0x8000);
    wr(n, 0xC000, 0xC3);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 6);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14);
    CHECK_EQ(n->mirroring, MIRROR_SINGLE1);
    nes_cart_chr_write(n, 0x0010, 0x5A); /* into CHR-RAM bank 2 */
    wr(n, 0x8000, 0x00); /* no battery: $8000-$FFFF all select */
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0010), 0);
    CHECK_EQ(n->mirroring, MIRROR_SINGLE0);
    wr(n, 0x8000, 0x40);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0010), 0x5A);
    nes_destroy(n);
    n = game(30, 128, 0, 0x0A, -1); /* with a battery: $8000-$BFFF is the flash's (ignored) */
    wr(n, 0x8000, 0x03);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    wr(n, 0xC000, 0x03);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 6);
    nes_destroy(n);
    n = game(30, 128, 0, 0x01, -1); /* vertical: bit 7 changes nothing */
    wr(n, 0xC000, 0x80);
    CHECK_EQ(n->mirroring, MIRROR_V);
    nes_destroy(n);
}

TEST(nes_mapper34) {
    nes_t *n = game(34, 128, 0, 0, -1); /* BNROM: CHR-RAM */
    wr(n, 0x8000, 2);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 8);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 11);
    wr(n, 0x7FFD, 1); /* not a register here: PRG-RAM only */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 8);
    CHECK_EQ(nes_debug_peek(n, 0x7FFD), 1);
    nes_destroy(n);
    n = game(34, 64, 16, 0, -1); /* NINA-001: CHR-ROM over 8 KiB */
    wr(n, 0x7FFD, 1);
    wr(n, 0x7FFE, 2);
    wr(n, 0x7FFF, 3);
    wr(n, 0x8000, 0); /* not a register here */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 4);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0000), 8);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0C00), 11);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x1000), 12);
    wr(n, 0x6000, 0x99);
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0x99);
    nes_destroy(n);
    n = game(34, 64, 8, 0, 1); /* NINA-001 by submapper 1 */
    wr(n, 0x7FFD, 1);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 4);
    nes_destroy(n);
}

TEST(nes_mapper66) {
    nes_t *n = game(66, 64, 16, 0, -1);
    wr(n, 0x8000, 0x11);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 4);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0000), 8);
    nes_destroy(n);
}

TEST(nes_mapper71) {
    nes_t *n = game(71, 128, 0, 0, -1);
    wr(n, 0x8000, 3); /* $8000-$BFFF: nothing on a plain board */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    wr(n, 0xC000, 3);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 6);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14);
    wr(n, 0x9000, 0x10);
    CHECK_EQ(n->mirroring, MIRROR_H);
    nes_destroy(n);
    n = game(71, 128, 0, 0, 1); /* submapper 1: $8000-$9FFF bit 4 picks the one screen */
    wr(n, 0x9000, 0x10);
    CHECK_EQ(n->mirroring, MIRROR_SINGLE1);
    wr(n, 0x8000, 0x00);
    CHECK_EQ(n->mirroring, MIRROR_SINGLE0);
    nes_destroy(n);
}

/* Review Focus 2: every register at 0xFF, 0x7F and 0x00 on the smallest ROM each chip allows; every address the CPU
 * and the picture chip can read stays in bounds (the sanitizer build is the judge) and bank numbers wrap. */
TEST(nes_mapper_banks_wrap) {
    static const struct {
        int mapper;
        size_t prg_kib, chr_kib;
        uint8_t byte10, byte11; /* NES 2.0 RAM sizes when byte11 is set */
    } boards[] = {
        {0, 16, 8, 0, 0},  {1, 16, 8, 0, 0},  {1, 16, 0, 0, 0},   {1, 128, 0, 0x07, 0x07}, {2, 16, 0, 0, 0},
        {3, 16, 8, 0, 0},  {7, 32, 0, 0, 0},  {11, 32, 8, 0, 0},  {30, 16, 0, 0x07, 0x07}, {34, 32, 0, 0, 0},
        {34, 32, 16, 0, 0}, {66, 32, 8, 0, 0}, {71, 16, 0, 0, 0},
    };
    static const uint16_t regs[] = {0x6000, 0x7FFD, 0x7FFE, 0x7FFF, 0x8000, 0x9000, 0xA000, 0xC000, 0xE000};
    for (size_t b = 0; b < sizeof boards / sizeof boards[0]; b++) {
        size_t len;
        uint8_t *rom = nestu_rom(boards[b].prg_kib, boards[b].chr_kib, boards[b].mapper, 0, &len);
        if (boards[b].byte11) { /* NES 2.0: 8 KiB PRG-RAM and 8 KiB CHR-RAM */
            rom[7] |= 0x08;
            rom[10] = boards[b].byte10;
            rom[11] = boards[b].byte11;
        }
        nes_t *n = nes_create();
        CHECK_EQ(nes_load_rom(n, rom, len), NES_OK);
        free(rom);
        uint32_t prg_banks = (uint32_t)boards[b].prg_kib / 8;
        uint32_t chr_banks = boards[b].chr_kib ? (uint32_t)boards[b].chr_kib : 0;
        for (int pass = 0; pass < 3; pass++) {
            uint8_t v = (uint8_t[]){0xFF, 0x7F, 0x00}[pass]; /* 0x7F: MMC1 resets on bit 7, so 0x7F loads 0x1F */
            for (size_t r = 0; r < sizeof regs / sizeof regs[0]; r++)
                for (int i = 0; i < 5; i++) wr(n, regs[r], v); /* five: MMC1's serial port takes a whole value */
            for (uint32_t a = 0x6000; a <= 0xFFFF; a++) (void)nes_debug_peek(n, (uint16_t)a);
            for (uint32_t a = 0; a < 0x4000; a++) {
                nes_cart_chr_write(n, (uint16_t)(a & 0x1FFF), 0); /* CHR-RAM: fills every window */
                (void)nes_debug_ppu_peek(n, (uint16_t)a);
            }
            for (uint16_t a = 0x8000; a >= 0x8000; a = (uint16_t)(a + 0x2000)) CHECK(nes_debug_peek(n, a) < prg_banks);
            if (chr_banks)
                for (uint16_t a = 0; a < 0x2000; a += 0x400) CHECK(nes_debug_ppu_peek(n, a) < chr_banks);
        }
        nes_destroy(n);
    }
}
