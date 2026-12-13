/* The NES save file: the battery-kept PRG-RAM at $6000-$7FFF (spec §5.5; Review Focus 3 of the 19a plan). */
#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

static nes_t *game(int mapper, uint8_t flags6, bool nes2_battery) {
    size_t len;
    uint8_t *rom = nestu_rom(128, 0, mapper, flags6, &len);
    if (nes2_battery) { /* NES 2.0, 8 KiB of battery-kept PRG-RAM */
        rom[7] |= 0x08;
        rom[10] = 0x70;
    }
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, len), NES_OK);
    free(rom);
    return n;
}

/* A write a cycle after the last one (MMC1 ignores a write on the very next cycle). */
static void wr(nes_t *n, uint16_t addr, uint8_t v) {
    nes_tick(n);
    nes_bus_write(n, addr, v);
}

TEST(nes_save_battery_only) {
    nes_t *n = game(0, 0, false); /* PRG-RAM, but no battery: nothing to keep */
    uint8_t buf[16];
    CHECK_EQ(nes_save_size(n), 0);
    CHECK_EQ(nes_save_write(n, buf, sizeof buf), 0);
    wr(n, 0x6000, 0x12);
    CHECK_EQ(nes_save_dirty(n), 0);
    nes_save_read(n, buf, sizeof buf); /* nothing to put it in: ignored */
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0x12);
    nes_destroy(n);
    n = game(0, 0x02, false);
    CHECK_EQ(nes_save_size(n), 0x2000);
    nes_destroy(n);
}

TEST(nes_save_round_trip) {
    nes_t *a = game(0, 0x02, false), *b = game(0, 0x02, false);
    for (int i = 0; i < 0x2000; i += 97) wr(a, (uint16_t)(0x6000 + i), (uint8_t)(i * 7 + 1));
    size_t size = nes_save_size(a);
    uint8_t *save = malloc(size);
    CHECK_EQ(nes_save_write(a, save, size - 1), 0);
    CHECK_EQ(nes_save_write(a, save, size), size);
    nes_save_read(b, save, size);
    for (int i = 0; i < 0x2000; i++) CHECK_EQ(nes_debug_peek(b, (uint16_t)(0x6000 + i)), nes_debug_peek(a, (uint16_t)(0x6000 + i)));
    CHECK_EQ(nes_debug_peek(b, 0x6000 + 97), (uint8_t)(97 * 7 + 1));
    free(save);
    nes_destroy(a);
    nes_destroy(b);
}

TEST(nes_save_dirty_flag) {
    nes_t *n = game(0, 0x02, false);
    CHECK_EQ(nes_save_dirty(n), 0);
    wr(n, 0x5FFF, 1); /* not the RAM */
    wr(n, 0x8000, 1);
    CHECK_EQ(nes_save_dirty(n), 0);
    wr(n, 0x7FFF, 1);
    CHECK_EQ(nes_save_dirty(n), 1);
    CHECK_EQ(nes_save_dirty(n), 0); /* asking clears it */
    nes_destroy(n);

    n = game(1, 0x02, false); /* MMC1: PRG register bit 4 switches the RAM off */
    for (int i = 0; i < 5; i++) wr(n, 0xE000, (uint8_t)(0x10 >> i & 1));
    wr(n, 0x6000, 0x55);
    CHECK_EQ(nes_save_dirty(n), 0);
    for (int i = 0; i < 5; i++) wr(n, 0xE000, 0);
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0); /* the write never landed */
    wr(n, 0x6000, 0x55);
    CHECK_EQ(nes_save_dirty(n), 1);
    nes_destroy(n);

    n = game(4, 0x02, true); /* MMC3 on a NES 2.0 board: $A001 bit 7 off, then on but write-protected */
    wr(n, 0xA001, 0x00);
    wr(n, 0x6000, 0x55);
    CHECK_EQ(nes_save_dirty(n), 0);
    wr(n, 0xA001, 0xC0);
    wr(n, 0x6000, 0x55);
    CHECK_EQ(nes_save_dirty(n), 0);
    CHECK_EQ(nes_debug_peek(n, 0x6000), 0);
    wr(n, 0xA001, 0x80);
    wr(n, 0x6000, 0x55);
    CHECK_EQ(nes_save_dirty(n), 1);
    nes_destroy(n);
}

/* Review Focus 3: a save file of any length: what fits is copied, the rest is 0. */
TEST(nes_save_read_any_length) {
    nes_t *n = game(0, 0x02, false);
    size_t ram = nes_save_size(n);
    size_t lengths[] = {0, 1, ram - 1, ram + 1, 3 * ram};
    uint8_t *data = malloc(3 * ram), *out = malloc(ram);
    for (size_t i = 0; i < 3 * ram; i++) data[i] = (uint8_t)(i * 13 + 1) | 1;
    for (size_t k = 0; k < sizeof lengths / sizeof lengths[0]; k++) {
        size_t len = lengths[k];
        uint8_t *copy = len ? malloc(len) : NULL; /* exactly len bytes: the sanitizer sees any read past them */
        if (len) memcpy(copy, data, len);
        for (int i = 0; i < 0x2000; i += 61) wr(n, (uint16_t)(0x6000 + i), 0xEE); /* something to overwrite */
        nes_save_read(n, copy, len);
        CHECK_EQ(nes_save_write(n, out, ram), ram);
        for (size_t i = 0; i < ram; i++) CHECK_EQ(out[i], i < len ? data[i] : 0);
        free(copy);
    }
    free(data);
    free(out);
    nes_destroy(n);
}
