/* The NES's memory as RetroAchievements addresses it (spec §7.2; 19a plan Task 13): rcheevos' layout for console 7
 * (third_party/rcheevos/src/rcheevos/consoleinfo.c, _rc_memory_regions_nes) is the CPU's address space. Served:
 * the 2 KiB RAM and its mirrors ($0000-$1FFF), the PRG-RAM ($6000-$7FFF) and the PRG-ROM as mapped ($8000-$FFFF);
 * not the registers and the cartridge space between ($2000-$5FFF), whose reads have side effects or differ by
 * board. */
#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

static int peek1(const nes_t *n, uint32_t address) { /* the byte, or -1: nothing there */
    uint8_t b = 0;
    return nes_ra_peek(n, address, &b, 1) == 1 ? b : -1;
}

TEST(nes_ra_peek_map) {
    static const uint8_t SPIN[] = {0x4C, 0x00, 0x80};
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    n->ram[5] = 0xAB;
    n->prg_ram[0] = 0x5C;
    n->prg_ram[0x1FFF] = 0x5D;
    CHECK_EQ(peek1(n, 0x0005), 0xAB);
    CHECK_EQ(peek1(n, 0x0805), 0xAB); /* the mirrors */
    CHECK_EQ(peek1(n, 0x1805), 0xAB);
    CHECK_EQ(peek1(n, 0x6000), 0x5C);
    CHECK_EQ(peek1(n, 0x7FFF), 0x5D);
    CHECK_EQ(peek1(n, 0x8000), 0x4C); /* the ROM */
    CHECK_EQ(peek1(n, 0xFFFD), 0x80); /* the reset vector's high byte */
    CHECK_EQ(peek1(n, 0x2000), -1);
    CHECK_EQ(peek1(n, 0x4016), -1);
    CHECK_EQ(peek1(n, 0x5FFF), -1);
    CHECK_EQ(peek1(n, 0x10000), -1);
    uint8_t buf[8];
    CHECK_EQ(nes_ra_peek(n, 0x1FFC, buf, 8), 4); /* stops at the first address not served */
    CHECK_EQ(buf[0], n->ram[0x7FC]);
    CHECK_EQ(nes_ra_peek(n, 0x7FFC, buf, 8), 8); /* PRG-RAM into the ROM */
    CHECK_EQ(buf[3], 0x5D);
    CHECK_EQ(nes_ra_peek(n, 0xFFFC, buf, 8), 4);
    CHECK_EQ(nes_ra_peek(n, 0x5000, buf, 8), 0);
    nes_destroy(n);
}

TEST(nes_ra_peek_follows_the_bank) {
    size_t size;
    uint8_t *rom = nestu_rom(64, 0, 2, 0, &size); /* UxROM: the first byte of each 8 KiB bank is its number */
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    CHECK_EQ(peek1(n, 0x8000), 0);
    nes_bus_write(n, 0x8000, 2);
    CHECK_EQ(peek1(n, 0x8000), 4);
    CHECK_EQ(peek1(n, 0xC000), 6); /* the last 16 KiB, fixed */
    nes_destroy(n);
}

TEST(nes_ra_peek_no_side_effects) {
    /* A program that reads $2002 and writes the scroll, so the picture chip's latches matter: LDA $2002; STA $2005;
     * INC $10; JMP $8000. */
    static const uint8_t PROG[] = {0xAD, 0x02, 0x20, 0x8D, 0x05, 0x20, 0xE6, 0x10, 0x4C, 0x00, 0x80};
    nes_t *n = nestu_boot(PROG, sizeof PROG);
    nes_run_frame(n);
    nes_run_frame(n);
    for (int i = 0; i < 1234; i++) nes_debug_step(n); /* somewhere inside a frame */
    size_t size = nes_state_size(n);
    uint8_t *before = malloc(size), *after = malloc(size), *buf = malloc(0x10000);
    CHECK_EQ(nes_state_save(n, before, size), size);
    uint32_t served = 0;
    for (int round = 0; round < 1000; round++) {
        uint32_t at = (uint32_t)round * 0x41 & 0xFFFF;
        nes_ra_peek(n, at, buf, 0x10000 - at);
    }
    for (uint32_t a = 0; a < 0x10000; a++) served += peek1(n, a) >= 0;
    CHECK_EQ(served, 0x2000u + 0x2000u + 0x8000u);
    CHECK_EQ(nes_state_save(n, after, size), size);
    CHECK(memcmp(before, after, size) == 0);
    free(before);
    free(after);
    free(buf);
    nes_destroy(n);
}
