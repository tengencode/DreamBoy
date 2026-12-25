#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 5: the memory map of the four layouts, WRAM and its port, the access speeds, open bus, the reset state. */

enum { R_WRAM, R_ROM, R_SRAM, R_OPEN, R_IO };

/* What the CPU sees at bank:off, written from the SNESdev wiki "Memory map" tables (and fullsnes's LoROM / HiROM
 * mapping lists) region by region; *lin is the byte's place in WRAM, the ROM image or the cartridge RAM. */
static int ref_region(snes_map_t map, bool ram, unsigned bank, unsigned off, uint32_t *lin) {
    bool system = bank < 0x40 || (bank >= 0x80 && bank < 0xC0);
    if (bank == 0x7E || bank == 0x7F) return *lin = (bank - 0x7E) * 0x10000 + off, R_WRAM;
    if (system && off < 0x2000) return *lin = off, R_WRAM;
    if (system && off < 0x6000) return R_IO;
    bool lo = map == SNES_MAP_LOROM || map == SNES_MAP_EXLOROM;
    if (system && off < 0x8000) {
        bool hi_ram = map == SNES_MAP_HIROM ? (bank & 0x7F) >= 0x20 : map == SNES_MAP_EXHIROM && bank >= 0x80;
        if (!lo && ram && hi_ram) return *lin = (bank % 16) * 0x2000 + (off - 0x6000), R_SRAM;
        return R_OPEN;
    }
    if (lo) {
        if (off < 0x8000 && ram && (bank & 0x7F) >= 0x70) return *lin = (bank % 16) * 0x8000 + off, R_SRAM;
        *lin = (bank & 0x7F) * 0x8000 + off % 0x8000;
        if (map == SNES_MAP_EXLOROM && bank < 0x80) *lin += 0x400000;
        return R_ROM;
    }
    *lin = (bank & 0x3F) * 0x10000 + off;
    if (map == SNES_MAP_EXHIROM && bank < 0x80) *lin += 0x400000;
    return R_ROM;
}

/* Review Focus 2: every bank at the edges of each region, in all four layouts, with 0, 2 KiB and 128 KiB of RAM. */
TEST(snes_map_every_bank) {
    static const unsigned offs[] = {0x0000, 0x1FFF, 0x2000, 0x5FFF, 0x6000, 0x7FFF, 0x8000, 0xFFFF};
    static const uint8_t rams[] = {0, 1, 7};
    static const snes_map_t maps[] = {SNES_MAP_LOROM, SNES_MAP_HIROM, SNES_MAP_EXLOROM, SNES_MAP_EXHIROM};
    for (int m = 0; m < 4; m++) {
        for (int r = 0; r < 3; r++) {
            size_t kib = maps[m] == SNES_MAP_EXLOROM || maps[m] == SNES_MAP_EXHIROM ? 6144 : 4096;
            snes_t *s = snestu_machine(maps[m], kib, rams[r] ? 0x02 : 0x00, rams[r]);
            CHECK(s != NULL);
            if (!s) continue;
            CHECK_EQ(snes_debug_cart(s)->map, maps[m]);
            /* The bank-number bytes of snestu_rom where the layout puts them. */
            if (maps[m] == SNES_MAP_LOROM) {
                CHECK_EQ(snes_debug_peek(s, 0x058000), 5);
                CHECK_EQ(snes_debug_peek(s, 0x858000), 5);
                CHECK_EQ(snes_debug_peek(s, 0x7D8000), 0x7D);
            } else if (maps[m] == SNES_MAP_HIROM) {
                CHECK_EQ(snes_debug_peek(s, 0xC50000), 5);
                CHECK_EQ(snes_debug_peek(s, 0x450000), 5);
            } else if (maps[m] == SNES_MAP_EXHIROM) {
                CHECK_EQ(snes_debug_peek(s, 0xC50000), 5);
                CHECK_EQ(snes_debug_peek(s, 0x450000), 0x45);
            } else {
                CHECK_EQ(snes_debug_peek(s, 0x858000), 5);
                CHECK_EQ(snes_debug_peek(s, 0x058000), 0x85);
            }
            /* Distinct bytes everywhere, so a wrong place cannot read the right value by chance. */
            for (uint32_t i = 0; i <= s->rom_mask; i++) s->rom[i] = (uint8_t)(i ^ i >> 8 ^ i >> 16 ^ 0x5A);
            for (uint32_t i = 0; s->sram && i <= s->sram_mask; i++) s->sram[i] = (uint8_t)(i * 7 + (i >> 9) + 3);
            for (uint32_t i = 0; i < sizeof s->wram; i++) s->wram[i] = (uint8_t)(i * 13 + (i >> 8));
            s->mdr = 0xA5;
            for (unsigned bank = 0; bank < 0x100; bank++) {
                for (int k = 0; k < 8; k++) {
                    uint32_t lin = 0, a = bank << 16 | offs[k];
                    int kind = ref_region(maps[m], rams[r] != 0, bank, offs[k], &lin);
                    uint8_t got = snes_debug_peek(s, a), want = 0;
                    if (kind == R_IO) continue;
                    if (kind == R_WRAM) want = s->wram[lin];
                    if (kind == R_ROM) want = s->rom[lin & s->rom_mask];
                    if (kind == R_SRAM) want = s->sram[lin & s->sram_mask];
                    if (kind == R_OPEN) want = 0xA5;
                    if (got != want) fprintf(stderr, "  map %d ram %d: $%06X\n", m, r, a);
                    CHECK_EQ(got, want);
                }
            }
            /* Writes land in RAM and nowhere else. */
            uint32_t ram_at = maps[m] == SNES_MAP_LOROM || maps[m] == SNES_MAP_EXLOROM ? 0x700010 : 0xA06010;
            if (maps[m] == SNES_MAP_EXHIROM) ram_at = 0x806010;
            uint8_t before = snes_debug_peek(s, 0x808000);
            snes_debug_write(s, 0x808000, (uint8_t)~before);
            CHECK_EQ(snes_debug_peek(s, 0x808000), before);
            snes_debug_write(s, ram_at, 0x3C);
            if (rams[r]) CHECK_EQ(s->sram[0x10], 0x3C);
            snes_destroy(s);
        }
    }
}

TEST(snes_wram_mirrors_port) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    snes_debug_write(s, 0x7E0005, 0x42);
    CHECK_EQ(snes_debug_peek(s, 0x000005), 0x42);
    CHECK_EQ(snes_debug_peek(s, 0x3F0005), 0x42);
    CHECK_EQ(snes_debug_peek(s, 0x800005), 0x42);
    snes_debug_write(s, 0xBF1FFF, 0x43);
    CHECK_EQ(s->wram[0x1FFF], 0x43);
    snes_debug_write(s, 0x7F0005, 0x44);
    CHECK_EQ(snes_debug_peek(s, 0x000005), 0x42); /* $7F is the upper 64 KiB, not mirrored low */
    /* $2180 with its 17-bit address $2181-$2183, counting up and wrapping at 128 KiB. */
    snes_debug_write(s, 0x002181, 0xFE);
    snes_debug_write(s, 0x002182, 0xFF);
    snes_debug_write(s, 0x002183, 0xFF); /* only bit 0 counts: $1FFFE */
    snes_debug_write(s, 0x002180, 0x11);
    snes_debug_write(s, 0x802180, 0x22);
    snes_debug_write(s, 0x002180, 0x33);
    CHECK_EQ(s->wram[0x1FFFE], 0x11);
    CHECK_EQ(s->wram[0x1FFFF], 0x22);
    CHECK_EQ(s->wram[0x00000], 0x33);
    snes_debug_write(s, 0x002181, 0x05);
    snes_debug_write(s, 0x002182, 0x00);
    snes_debug_write(s, 0x002183, 0x00);
    CHECK_EQ(snes_debug_read(s, 0x002180), 0x42);
    CHECK_EQ(snes_debug_read(s, 0x002180), s->wram[6]);
    snes_destroy(s);
}

/* One LDA long from WRAM: four fetches of 8 clocks and the read of the address under test. */
static uint64_t lda_long_clocks(snes_t *s, uint32_t a) {
    const uint8_t code[] = {0xAF, (uint8_t)a, (uint8_t)(a >> 8), (uint8_t)(a >> 16)};
    snestu_code(s, 0x7E1000, code, sizeof code);
    snestu_go(s, 20, 0); /* well before the line's refresh pause */
    uint64_t t = snes_debug_clock(s);
    snes_debug_step(s);
    return snes_debug_clock(s) - t - 4 * 8;
}

TEST(snes_access_speeds) {
    static const struct { uint32_t a; uint8_t slow, fast; } rows[] = {
        {0x000000, 8, 8},  {0x001FFF, 8, 8},  {0x002000, 6, 6},  {0x003FFF, 6, 6},  {0x004000, 12, 12},
        {0x004016, 12, 12}, {0x0041FF, 12, 12}, {0x004200, 6, 6}, {0x005FFF, 6, 6},  {0x006000, 8, 8},
        {0x007FFF, 8, 8},  {0x008000, 8, 8},  {0x3FFFFF, 8, 8},  {0x801FFF, 8, 8},  {0x804100, 12, 12},
        {0x808000, 8, 6},  {0xBFFFFF, 8, 6},  {0x400000, 8, 8},  {0x7DFFFF, 8, 8},  {0x7E0000, 8, 8},
        {0x7FFFFF, 8, 8},  {0xC00000, 8, 6},  {0xFFFFFF, 8, 6},  {0xBF6000, 8, 8},
    };
    snes_t *s = snestu_machine(SNES_MAP_HIROM, 512, 0, 0);
    CHECK(s != NULL);
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        CHECK_EQ(lda_long_clocks(s, rows[i].a), rows[i].slow);
    }
    snes_debug_write(s, 0x00420D, 0x01); /* MEMSEL: FastROM */
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        if (lda_long_clocks(s, rows[i].a) != rows[i].fast) fprintf(stderr, "  fast $%06X\n", rows[i].a);
        CHECK_EQ(lda_long_clocks(s, rows[i].a), rows[i].fast);
    }
    /* An internal cycle is 6 clocks: NOP is one fetch and one internal cycle. */
    const uint8_t nop[] = {0xEA};
    snestu_code(s, 0x7E2000, nop, 1);
    snestu_go(s, 20, 0);
    uint64_t t = snes_debug_clock(s);
    snes_debug_step(s);
    CHECK_EQ(snes_debug_clock(s) - t, 8 + 6);
    snes_destroy(s);
}

TEST(snes_open_bus) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    s->wram[0x1234] = 0x77;
    const uint8_t code[] = {0xAD, 0x34, 0x12, 0xAD, 0x00, 0x50}; /* LDA $1234; LDA $5000 */
    snestu_code(s, 0x7E0400, code, sizeof code);
    snes_debug_step(s);
    CHECK_EQ(snes_debug_cpu(s)->a & 0xFF, 0x77);
    snes_debug_step(s);
    CHECK_EQ(snes_debug_cpu(s)->a & 0xFF, 0x50); /* the operand's high byte was the last on the bus */
    CHECK_EQ(snes_debug_peek(s, 0x005000), 0x50);
    snes_destroy(s);
}

TEST(snes_reset_state) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const w65816_regs_t *r = snes_debug_cpu(s);
    CHECK(r->e);
    CHECK(r->p & W65_I);
    CHECK(!(r->p & W65_D));
    CHECK_EQ(r->pc, 0x8010);
    CHECK_EQ(r->s, 0x01FF);
    CHECK_EQ(r->pbr, 0);
    CHECK_EQ(r->d, 0);
    CHECK(!r->stp);
    snes_debug_step(s); /* STP at $8010 */
    CHECK(snes_debug_cpu(s)->stp);
    snes_run_frame(s); /* a stopped CPU still lets the frame end */
    snes_reset(s);
    CHECK(!snes_debug_cpu(s)->stp);
    CHECK_EQ(snes_debug_cpu(s)->pc, 0x8010);
    snes_destroy(s);
}

/* SNESdev wiki, "Timing": banks $00-$3F and $80-$BF by offset, their upper halves and the banks above as memory; with
 * MEMSEL the banks from $80 on are fast there. */
static unsigned expected_speed(unsigned bank, unsigned off, bool memsel) {
    unsigned rom = bank >= 0x80 && memsel ? 6 : 8;
    if (bank % 0x80 >= 0x40 || off >= 0x8000) return rom;
    if (off < 0x2000 || off >= 0x6000) return 8;
    return off >= 0x4000 && off <= 0x41FF ? 12 : 6;
}

/* The clocks a read takes on every page, with both MEMSEL values, and after a state load that changes MEMSEL. */
TEST(snes_bus_time_of_every_page) {
    static const unsigned offs[] = {0x0000, 0x0001, 0x01FF, 0x0200, 0x1FFF};
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    int bad = 0;
    for (int memsel = 0; memsel < 2; memsel++)
        for (unsigned page = 0; page < 2048; page++)
            for (int i = 0; i < 5; i++) {
                uint32_t a = page << 13 | offs[i];
                unsigned want = expected_speed(a >> 16, a & 0xFFFF, memsel);
                s->memsel = memsel, s->io.next_event = UINT64_MAX; /* no line event takes clocks of its own */
                uint64_t before = s->clock;
                snes_bus_read(s, a);
                bad += s->clock - before != want;
            }
    CHECK_EQ(bad, 0);
    snes_reset(s);
    size_t n = snes_state_size(s);
    uint8_t *state = malloc(n);
    s->memsel = true;
    CHECK_EQ(snes_state_save(s, state, n), n);
    s->memsel = false;
    CHECK_EQ(snes_state_load(s, state, n), SNES_OK);
    s->io.next_event = UINT64_MAX;
    uint64_t before = s->clock;
    snes_bus_read(s, 0x808000);
    CHECK_EQ(s->clock - before, 6);
    free(state);
    snes_destroy(s);
}
