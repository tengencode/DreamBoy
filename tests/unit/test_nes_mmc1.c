/* MMC1 (mapper 1): the serial port, its registers, and the SUROM / SOROM / SXROM boards (NESdev wiki: "MMC1"). */
#include <stdlib.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

/* nestu_rom's bank tags: the first byte of each 8 KiB PRG bank and each 1 KiB CHR bank is its number. */
static nes_t *mmc1_game(size_t prg_kib, size_t chr_kib, uint8_t ram_byte10) {
    size_t len;
    uint8_t *rom = nestu_rom(prg_kib, chr_kib, 1, 0, &len);
    if (ram_byte10) { /* NES 2.0 with this PRG-RAM byte */
        rom[7] |= 0x08;
        rom[10] = ram_byte10;
    }
    nes_t *n = nes_create();
    nes_load_rom(n, rom, len);
    free(rom);
    return n;
}

/* A write a cycle after the last one: the MMC1 ignores a write on the very next cycle. */
static void wr(nes_t *n, uint16_t addr, uint8_t v) {
    nes_tick(n);
    nes_bus_write(n, addr, v);
}

/* The five serial writes that load one register (bit 0 first). */
static void reg(nes_t *n, uint16_t addr, uint8_t v) {
    for (int i = 0; i < 5; i++) wr(n, addr, (uint8_t)(v >> i & 1));
}

TEST(nes_mmc1_power_on_last_bank) {
    nes_t *n = mmc1_game(128, 0, 0);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14); /* PRG mode 3: the last 16 KiB at $C000 */
    CHECK_EQ(nes_debug_peek(n, 0xE000), 15);
    nes_destroy(n);
}

TEST(nes_mmc1_serial) {
    nes_t *n = mmc1_game(128, 0, 0);
    reg(n, 0xE000, 3);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 6);
    CHECK_EQ(nes_debug_peek(n, 0xA000), 7);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14);
    /* Bit 7 empties the shift register and sets PRG mode 3. */
    reg(n, 0x8000, 0x08); /* mode 2: the first bank fixed at $8000 */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    wr(n, 0xE000, 1);
    wr(n, 0xE000, 1);
    wr(n, 0xE000, 0x80);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 6); /* mode 3 again: the PRG register (3) at $8000 */
    reg(n, 0xE000, 2);                      /* five whole writes, not three */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 4);
    nes_destroy(n);
}

TEST(nes_mmc1_ignores_write_on_next_cycle) {
    nes_t *n = mmc1_game(128, 0, 0);
    /* INC $E000 reads 15 (the fixed bank's tag) and writes 15 back, then 16 on the next cycle: one bit (1). */
    static const uint8_t inc[] = {0xEE, 0x00, 0xE0};
    nestu_exec(n, inc, sizeof inc);
    CHECK_EQ(n->mapper.shift_n, 1);
    for (int i = 0; i < 4; i++) wr(n, 0xE000, 0);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 2); /* the PRG register is 1 */
    nes_destroy(n);
}

TEST(nes_mmc1_mirroring) {
    nes_t *n = mmc1_game(128, 0, 0);
    static const mirror_t want[4] = {MIRROR_SINGLE0, MIRROR_SINGLE1, MIRROR_V, MIRROR_H};
    for (uint8_t m = 0; m < 4; m++) {
        reg(n, 0x8000, (uint8_t)(0x0C | m));
        CHECK_EQ(n->mirroring, want[m]);
    }
    nes_destroy(n);
}

TEST(nes_mmc1_prg_modes) {
    nes_t *n = mmc1_game(128, 0, 0);
    reg(n, 0xE000, 5);
    for (uint8_t mode = 0; mode < 2; mode++) { /* 32 KiB: the register's low bit ignored */
        reg(n, 0x8000, (uint8_t)(mode << 2));
        CHECK_EQ(nes_debug_peek(n, 0x8000), 8);
        CHECK_EQ(nes_debug_peek(n, 0xA000), 9);
        CHECK_EQ(nes_debug_peek(n, 0xC000), 10);
        CHECK_EQ(nes_debug_peek(n, 0xE000), 11);
    }
    reg(n, 0x8000, 0x08); /* first bank fixed at $8000, the register's at $C000 */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 0);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 10);
    reg(n, 0x8000, 0x0C); /* the register's at $8000, the last fixed at $C000 */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 10);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14);
    nes_destroy(n);
}

TEST(nes_mmc1_chr_modes) {
    nes_t *n = mmc1_game(128, 128, 0);
    reg(n, 0xA000, 5); /* 8 KiB mode: the low bit ignored, 8 KiB bank 2 */
    reg(n, 0xC000, 9);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0000), 16);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x1C00), 23);
    reg(n, 0x8000, 0x1C); /* two 4 KiB banks */
    reg(n, 0xA000, 3);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0000), 12);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x0C00), 15);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x1000), 36);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x1C00), 39);
    nes_destroy(n);
}

TEST(nes_mmc1_prg_ram_enable) {
    nes_t *n = mmc1_game(128, 0, 0);
    wr(n, 0x6000, 0x55);
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0x55);
    reg(n, 0xE000, 0x10); /* bit 4: PRG-RAM off */
    wr(n, 0x6000, 0x77);  /* lost */
    nes_tick(n);
    n->open_bus = 0x3C;
    CHECK_EQ(nes_bus_read(n, 0x6000), 0x3C); /* open bus */
    reg(n, 0xE000, 0);
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0x55);
    nes_destroy(n);
}

TEST(nes_mmc1_surom) {
    nes_t *n = mmc1_game(512, 0, 0); /* 512 KiB PRG, 8 KiB CHR-RAM */
    CHECK_EQ(nes_debug_peek(n, 0xC000), 30); /* the first 256 KiB's last bank */
    reg(n, 0xA000, 0x10); /* CHR register bit 4: the second 256 KiB, for the fixed bank too */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 32);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 62);
    reg(n, 0xE000, 2);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 36);
    reg(n, 0xA000, 0);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 4);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 30);
    nes_destroy(n);
}

/* SXROM (32 KiB PRG-RAM) and SOROM (16 KiB): CHR register bit 3 is RAM A13, bit 2 RAM A14. */
TEST(nes_mmc1_ram_banks) {
    static const uint8_t sel[4] = {0x00, 0x08, 0x04, 0x0C};
    nes_t *n = mmc1_game(128, 0, 0x09); /* 32 KiB */
    CHECK_EQ(n->prg_ram_len, 0x8000);
    for (int b = 0; b < 4; b++) {
        reg(n, 0xA000, sel[b]);
        wr(n, 0x6000, (uint8_t)(0xA0 + b));
    }
    for (int b = 0; b < 4; b++) {
        reg(n, 0xA000, sel[b]);
        CHECK_EQ(nes_debug_peek(n, 0x6000), 0xA0 + b);
        CHECK_EQ(n->prg_ram[b * 0x2000], 0xA0 + b);
    }
    nes_destroy(n);
    n = mmc1_game(128, 0, 0x77); /* 8 KiB + 8 KiB battery-kept */
    CHECK_EQ(n->prg_ram_len, 0x4000);
    reg(n, 0xA000, 0x08);
    wr(n, 0x6000, 0x11);
    reg(n, 0xA000, 0x04); /* bit 2 is beyond 16 KiB: bank 0 */
    wr(n, 0x6000, 0x22);
    CHECK_EQ(n->prg_ram[0], 0x22);
    CHECK_EQ(n->prg_ram[0x2000], 0x11);
    nes_destroy(n);
}
