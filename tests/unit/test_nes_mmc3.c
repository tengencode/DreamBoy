/* MMC3 (mapper 4) and the MMC6 board (NES 2.0 submapper 1): banking, mirroring, PRG-RAM, and the line counter that
 * PPU A12 rises clock (NESdev wiki: "MMC3", "MMC6"). */
#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

/* nestu_rom's bank tags: the first byte of each 8 KiB PRG bank and each 1 KiB CHR bank is its number. `nes2_sub`
 * >= 0 makes it a NES 2.0 header with that submapper and `byte10` as its PRG-RAM sizes. */
static nes_t *game(size_t prg_kib, size_t chr_kib, uint8_t flags6, int nes2_sub, uint8_t byte10) {
    size_t len;
    uint8_t *rom = nestu_rom(prg_kib, chr_kib, 4, flags6, &len);
    if (nes2_sub >= 0) {
        rom[7] |= 0x08;
        rom[8] = (uint8_t)(nes2_sub << 4);
        rom[10] = byte10;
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

static void bank(nes_t *n, uint8_t select, uint8_t v) {
    wr(n, 0x8000, select);
    wr(n, 0x8001, v);
}

/* A read through the CPU's bus with `bus` as the last value on it: what open bus returns. */
static uint8_t rd(nes_t *n, uint16_t addr, uint8_t bus) {
    n->open_bus = bus;
    return nes_bus_read(n, addr);
}

TEST(nes_mmc3_banking) {
    nes_t *n = game(128, 64, 0, -1, 0);
    bank(n, 6, 3);
    bank(n, 7, 5);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 3);
    CHECK_EQ(nes_debug_peek(n, 0xA000), 5);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 14); /* the second-to-last bank */
    CHECK_EQ(nes_debug_peek(n, 0xE000), 15);
    wr(n, 0x8000, 0x46); /* PRG mode 1: $8000 and $C000 swap */
    CHECK_EQ(nes_debug_peek(n, 0x8000), 14);
    CHECK_EQ(nes_debug_peek(n, 0xA000), 5);
    CHECK_EQ(nes_debug_peek(n, 0xC000), 3);
    CHECK_EQ(nes_debug_peek(n, 0xE000), 15);
    bank(n, 0, 0x0B); /* 2 KiB banks: bit 0 ignored */
    bank(n, 1, 0x14);
    for (uint8_t r = 2; r < 6; r++) bank(n, r, (uint8_t)(28 + r));
    static const uint8_t mode0[8] = {10, 11, 20, 21, 30, 31, 32, 33}, mode1[8] = {30, 31, 32, 33, 10, 11, 20, 21};
    for (int i = 0; i < 8; i++) CHECK_EQ(nes_debug_ppu_peek(n, (uint16_t)(i * 0x400)), mode0[i]);
    wr(n, 0x8000, 0x80); /* CHR A12 inversion */
    for (int i = 0; i < 8; i++) CHECK_EQ(nes_debug_ppu_peek(n, (uint16_t)(i * 0x400)), mode1[i]);
    CHECK_EQ(nes_debug_peek(n, 0x8000), 3); /* and PRG mode 0 again */
    wr(n, 0xA000, 0);
    CHECK_EQ(n->mirroring, MIRROR_V);
    wr(n, 0xBFFF, 1); /* odd address: $A001, not mirroring */
    CHECK_EQ(n->mirroring, MIRROR_V);
    wr(n, 0xBFFE, 1);
    CHECK_EQ(n->mirroring, MIRROR_H);
    nes_destroy(n);

    n = game(32, 8, 0x08, -1, 0); /* four-screen: $A000 does nothing */
    wr(n, 0xA000, 1);
    CHECK_EQ(n->mirroring, MIRROR_FOUR);
    nes_destroy(n);
}

TEST(nes_mmc3_prg_ram) {
    nes_t *n = game(32, 8, 0, 0, 0x07); /* NES 2.0 MMC3, 8 KiB PRG-RAM: $A001 counts */
    wr(n, 0xA001, 0x80);
    wr(n, 0x6000, 0x12);
    CHECK_EQ(rd(n, 0x6000, 0), 0x12);
    wr(n, 0xA001, 0xC0); /* write-protected */
    wr(n, 0x6000, 0x34);
    CHECK_EQ(rd(n, 0x6000, 0), 0x12);
    wr(n, 0xA001, 0x00); /* off: open bus */
    CHECK_EQ(rd(n, 0x6000, 0x5A), 0x5A);
    nes_destroy(n);

    n = game(32, 8, 0x02, -1, 0); /* iNES: $A001 ignored, as MMC6 games in iNES dumps need */
    wr(n, 0xA001, 0x00);
    wr(n, 0x6000, 0x56);
    CHECK_EQ(rd(n, 0x6000, 0), 0x56);
    nes_destroy(n);
}

TEST(nes_mmc6_ram) {
    nes_t *n = game(32, 8, 0x02, 1, 0x40); /* 1 KiB battery RAM */
    CHECK_EQ(rd(n, 0x7000, 0x5A), 0x5A); /* power-on: off */
    wr(n, 0x8000, 0x20); /* RAM on */
    wr(n, 0xA001, 0xF0);
    wr(n, 0x7000, 0x11);
    wr(n, 0x7200, 0x22);
    CHECK_EQ(rd(n, 0x7400, 0), 0x11); /* 1 KiB mirrored to $7FFF */
    CHECK_EQ(rd(n, 0x7E00, 0), 0x22);
    CHECK_EQ(rd(n, 0x6000, 0x5A), 0x5A); /* nothing at $6000-$6FFF */
    wr(n, 0xA001, 0x80); /* only the high half readable: the low half reads 0, writes need both bits */
    CHECK_EQ(rd(n, 0x7000, 0x5A), 0);
    CHECK_EQ(rd(n, 0x7200, 0), 0x22);
    wr(n, 0x7200, 0x33);
    CHECK_EQ(rd(n, 0x7200, 0), 0x22);
    wr(n, 0xA001, 0x90); /* the low half writable but not readable: not writable */
    wr(n, 0x7000, 0x44);
    wr(n, 0xA001, 0x20);
    CHECK_EQ(rd(n, 0x7000, 0), 0x11);
    wr(n, 0xA001, 0x00); /* neither readable: open bus */
    CHECK_EQ(rd(n, 0x7000, 0x5A), 0x5A);
    wr(n, 0xA001, 0xF0);
    wr(n, 0x8000, 0x00); /* RAM off: $A001 held at 0, its writes ignored */
    wr(n, 0xA001, 0xF0);
    wr(n, 0x8000, 0x20);
    CHECK_EQ(rd(n, 0x7000, 0x5A), 0x5A);
    nes_destroy(n);
}

static void a12(nes_t *n, bool high) {
    nes_mapper_ppu_addr(n, high ? 0x1000 : 0x0FFF, n->cycles);
}

/* A12 low for 3 CPU cycles, then a rise: one clock. */
static void clock(nes_t *n) {
    a12(n, false);
    for (int i = 0; i < 3; i++) nes_tick(n);
    a12(n, true);
}

static bool irq(const nes_t *n) {
    return n->cpu.irq & NES_IRQ_MAPPER;
}

TEST(nes_mmc3_a12_filter) {
    nes_t *n = game(32, 8, 0, -1, 0);
    wr(n, 0xC000, 5);
    wr(n, 0xC001, 0);
    a12(n, true); /* low since power-on: counts, reloads 5 */
    CHECK_EQ(n->mapper.counter, 5);
    a12(n, false);
    nes_tick(n);
    nes_tick(n);
    a12(n, true); /* low for 2 cycles: filtered */
    CHECK_EQ(n->mapper.counter, 5);
    nes_tick(n);
    nes_tick(n);
    nes_tick(n);
    a12(n, true); /* high all along: no rise */
    CHECK_EQ(n->mapper.counter, 5);
    clock(n);
    CHECK_EQ(n->mapper.counter, 4);
    nes_destroy(n);
}

TEST(nes_mmc3_counter) {
    nes_t *n = game(32, 8, 0, -1, 0);
    wr(n, 0xC000, 3);
    wr(n, 0xC001, 0);
    wr(n, 0xE001, 0);
    for (int i = 0; i < 3; i++) { /* reload 3, then 2, 1 */
        clock(n);
        CHECK(!irq(n));
    }
    clock(n); /* the (N + 1)th clock: 0, IRQ */
    CHECK_EQ(n->mapper.counter, 0);
    CHECK(irq(n));
    wr(n, 0xE000, 0); /* acknowledged and off */
    CHECK(!irq(n));
    clock(n); /* reload 3 */
    clock(n);
    clock(n);
    clock(n); /* 0 again with the IRQ off: no IRQ */
    CHECK_EQ(n->mapper.counter, 0);
    CHECK(!irq(n));

    wr(n, 0xE001, 0);
    wr(n, 0xC000, 0); /* latch 0: an IRQ on every clock */
    for (int i = 0; i < 3; i++) {
        clock(n);
        CHECK(irq(n));
        wr(n, 0xE000, 0);
        wr(n, 0xE001, 0);
        CHECK(!irq(n));
    }

    wr(n, 0xC000, 9);
    clock(n); /* reload 9 */
    clock(n);
    CHECK_EQ(n->mapper.counter, 8);
    wr(n, 0xC001, 0); /* a reload at the next clock */
    CHECK_EQ(n->mapper.counter, 0);
    CHECK(!irq(n)); /* the write itself raises nothing */
    clock(n);
    CHECK_EQ(n->mapper.counter, 9);
    CHECK(!irq(n));
    nes_destroy(n);
}

/* Ticks the machine (no CPU) through PPU line `line`; returns the counter's clocks seen there and, in *dot, the dot
 * after the tick that showed the first. The latch is high, so every clock changes the counter. */
static int clocks_on_line(nes_t *n, int line, int *dot) {
    for (long i = 0; i < 200000 && n->ppu.line != line; i++) nes_tick(n);
    int count = 0;
    while (n->ppu.line == line) {
        uint8_t before = n->mapper.counter;
        nes_tick(n);
        if (n->mapper.counter != before && !count++) *dot = n->ppu.dot;
    }
    return count;
}

/* Rendering on, the counter's latch 200, line 0 run (its pipeline starts cold). */
static nes_t *rendering(uint8_t ctrl) {
    nes_t *n = game(32, 0, 0, -1, 0);
    memset(n->ppu.oam, 0xF0, sizeof n->ppu.oam);
    wr(n, 0xC000, 200);
    wr(n, 0xC001, 0);
    nes_ppu_write(n, 0x2000, ctrl);
    nes_ppu_write(n, 0x2001, 0x18);
    int dot;
    clocks_on_line(n, 0, &dot);
    return n;
}

TEST(nes_mmc3_scanline_irq) {
    nes_t *n = rendering(0x08); /* backgrounds at $0000, sprites at $1000 */
    for (int line = 0; line < 240; line += 37) {
        int dot = -1;
        CHECK_EQ(clocks_on_line(n, line, &dot), 1);
        CHECK(dot >= 262 && dot <= 264); /* clocked at dot 261, the first sprite pattern address: a tick ends 262-264 */
    }
    int dot;
    CHECK_EQ(clocks_on_line(n, 241, &dot), 0); /* VBlank: no fetches */
    CHECK_EQ(clocks_on_line(n, 261, &dot), 1); /* the pre-render line fetches sprites too */
    nes_destroy(n);

    /* 8x16 sprites take their table from the tile number; empty slots fetch tile $FF ($1FF0). Sprite 0 from $1000
     * and sprite 1 from $0000 on the same lines: A12 rises at slot 0 and again at slot 2. */
    n = rendering(0x20);
    uint8_t *s = n->ppu.oam;
    s[0] = 50, s[1] = 0x01, s[2] = 0, s[3] = 10;
    s[4] = 50, s[5] = 0x00, s[6] = 0, s[7] = 20;
    CHECK_EQ(clocks_on_line(n, 55, &dot), 2);
    CHECK_EQ(clocks_on_line(n, 100, &dot), 1);
    nes_destroy(n);
}

TEST(nes_mmc3_a12_from_ppuaddr) {
    nes_t *n = game(32, 8, 0, -1, 0);
    wr(n, 0xC000, 5);
    wr(n, 0xC001, 0);
    wr(n, 0x2006, 0x10); /* rendering off: the bus shows v, so $2006 can raise A12 */
    wr(n, 0x2006, 0x00);
    CHECK_EQ(n->mapper.counter, 5);
    wr(n, 0x2006, 0x0F);
    wr(n, 0x2006, 0xFF);
    for (int i = 0; i < 4; i++) nes_tick(n);
    (void)nes_bus_read(n, 0x2007); /* v steps from $0FFF to $1000 */
    CHECK_EQ(n->mapper.counter, 4);
    nes_destroy(n);
}

/* Review Focus 2: every register 0xFF on a 32 KiB PRG / 8 KiB CHR-RAM game, both boards. */
TEST(nes_mmc3_banks_wrap) {
    for (int sub = -1; sub <= 1; sub += 2) {
        nes_t *n = game(32, 0, 0, sub, 0x07);
        for (uint16_t a = 0x8000; a >= 0x8000; a = (uint16_t)(a + 0x1000)) {
            wr(n, a, 0xFF);
            wr(n, (uint16_t)(a + 1), 0xFF);
        }
        for (uint8_t r = 0; r < 8; r++) bank(n, (uint8_t)(0xE0 | r), 0xFF);
        for (uint32_t a = 0x6000; a <= 0xFFFF; a++) (void)rd(n, (uint16_t)a, 0);
        for (uint32_t a = 0; a < 0x4000; a++) {
            nes_cart_chr_write(n, (uint16_t)(a & 0x1FFF), 0);
            (void)nes_debug_ppu_peek(n, (uint16_t)a);
        }
        for (uint32_t a = 0x6000; a < 0x8000; a++) wr(n, (uint16_t)a, 0xFF);
        for (uint16_t a = 0x8000; a >= 0x8000; a = (uint16_t)(a + 0x2000)) CHECK(nes_debug_peek(n, a) < 4);
        nes_destroy(n);
    }
}
