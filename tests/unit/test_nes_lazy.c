/* The lazy picture and sound chips (nes.c's catch-up): a machine that catches its chips up in batches between
 * events must end every frame byte for byte where one running everything each CPU cycle (lockstep) does. */
#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

TEST(nes_dots_and_cycles) {
    static const uint8_t idle[] = {0x4C, 0x00, 0x80};
    nes_t *n = nestu_boot(idle, sizeof idle);
    CHECK_EQ(nes_dots_through(n, 4), 12);
    CHECK_EQ(nes_cycle_of_dot(n, 12), 4);
    CHECK_EQ(nes_cycle_of_dot(n, 13), 5);
    for (uint64_t d = 1; d <= 400; d++) {
        uint64_t c = nes_cycle_of_dot(n, d);
        CHECK(nes_dots_through(n, c - 1) < d && d <= nes_dots_through(n, c));
    }
    nes_set_timing(n, NES_PAL);
    nes_reset(n);
    CHECK_EQ(nes_dots_through(n, 5), 16);
    CHECK_EQ(nes_dots_through(n, 6), 19);
    CHECK_EQ(nes_cycle_of_dot(n, 16), 5);
    CHECK_EQ(nes_cycle_of_dot(n, 17), 6);
    for (uint64_t d = 1; d <= 400; d++) {
        uint64_t c = nes_cycle_of_dot(n, d);
        CHECK(nes_dots_through(n, c - 1) < d && d <= nes_dots_through(n, c));
    }
    nes_destroy(n);
}

/* Runs a (lazy) and b (lockstep) frame by frame; their states must match after every frame. */
static void same_frames(nes_t *a, nes_t *b, int frames) {
    b->lockstep = true;
    size_t size = nes_state_size(a);
    uint8_t *sa = malloc(size), *sb = malloc(size);
    for (int f = 0; f < frames; f++) {
        nes_run_frame(a);
        nes_run_frame(b);
        CHECK_EQ(a->cycles, b->cycles);
        CHECK_EQ(nes_state_save(a, sa, size), size);
        CHECK_EQ(nes_state_save(b, sb, size), size);
        CHECK(memcmp(sa, sb, size) == 0);
        if (memcmp(sa, sb, size) != 0) break;
    }
    free(sa);
    free(sb);
}

/* Rendering on and off, scroll and address writes, $2007, $2002 and $4015 reads, a pulse note, $4017, the looping
 * sample channel's DMA and the sprite DMA, with a delay that grows by one loop each time round. */
static const uint8_t busy_program[] = {
    0xA9, 0x1E, 0x8D, 0x01, 0x20, 0xA9, 0x80, 0x8D, 0x00, 0x20, 0xA9, 0x4F, 0x8D, 0x10, 0x40, 0xA9, 0x1F, 0x8D,
    0x15, 0x40,                                     /* $8014: */
    0xAD, 0x02, 0x20, 0xA9, 0x03, 0x8D, 0x05, 0x20, 0x8D, 0x05, 0x20, 0xA9, 0x21, 0x8D, 0x06, 0x20, 0xA9, 0x00,
    0x8D, 0x06, 0x20, 0xA9, 0x55, 0x8D, 0x07, 0x20, 0xAD, 0x15, 0x40, 0xA9, 0xBF, 0x8D, 0x00, 0x40, 0xA9, 0x08,
    0x8D, 0x03, 0x40, 0xA5, 0x10, 0x8D, 0x17, 0x40, 0xE6, 0x10, 0xA6, 0x10, 0x9D, 0x00, 0x02,
    0xCA, 0xD0, 0xFD,                               /* DEX, BNE */
    0xA9, 0x02, 0x8D, 0x14, 0x40, 0xA5, 0x10, 0x29, 0x18, 0x09, 0x06, 0x8D, 0x01, 0x20, 0x4C, 0x14, 0x80,
};

TEST(nes_lazy_matches_lockstep) {
    for (int t = 0; t < 2; t++) {
        nes_t *a = nestu_boot(busy_program, sizeof busy_program), *b = nestu_boot(busy_program, sizeof busy_program);
        nes_set_timing(a, t ? NES_PAL : NES_NTSC);
        nes_set_timing(b, t ? NES_PAL : NES_NTSC);
        nes_reset(a);
        nes_reset(b);
        same_frames(a, b, 20);
        nes_destroy(a);
        nes_destroy(b);
    }
}

/* MMC3: rendering with sprites at $1000 (A12 rises clock the line counter), the IRQ on, a latch that changes every
 * time round, $2002 reads; the IRQ handler acknowledges it. */
static nes_t *mmc3_machine(void) {
    static const uint8_t code[] = {
        0xA9, 0x1E, 0x8D, 0x01, 0x20, 0xA9, 0x88, 0x8D, 0x00, 0x20, 0xA9, 0x14, 0x8D, 0x00, 0xC0, 0x8D, 0x01, 0xC0,
        0x8D, 0x01, 0xE0, 0x58,                       /* $E016: */
        0xE6, 0x10, 0xA6, 0x10, 0xCA, 0xD0, 0xFD, 0xA5, 0x10, 0x29, 0x1F, 0x09, 0x08, 0x8D, 0x00, 0xC0, 0xAD, 0x02,
        0x20, 0x4C, 0x16, 0xE0,
    };
    static const uint8_t irq[] = {0x8D, 0x00, 0xE0, 0x8D, 0x01, 0xE0, 0x40};
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 4, 0, &size), *last = rom + 16 + 0x6000;
    memcpy(last, code, sizeof code);
    memcpy(last + 0x100, irq, sizeof irq);
    last[0x200] = 0x40;                               /* NMI: RTI at $E200 */
    last[0x1FFA] = 0x00, last[0x1FFB] = 0xE2;
    last[0x1FFC] = 0x00, last[0x1FFD] = 0xE0;
    last[0x1FFE] = 0x00, last[0x1FFF] = 0xE1;
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    return n;
}

TEST(nes_lazy_matches_lockstep_mmc3) {
    nes_t *a = mmc3_machine(), *b = mmc3_machine();
    same_frames(a, b, 20);
    CHECK(a->mapper.counter != 0 || a->mapper.latch != 0); /* the counter ran */
    nes_destroy(a);
    nes_destroy(b);
}

TEST(nes_public_calls_leave_chips_caught_up) {
    nes_t *n = nestu_boot(busy_program, sizeof busy_program);
    for (int i = 0; i < 50; i++) {
        nes_debug_step(n);
        CHECK_EQ(n->ppu_at, n->cycles);
        CHECK_EQ(n->apu_at, n->cycles);
    }
    nes_run_frame(n);
    CHECK_EQ(n->ppu_at, n->cycles);
    CHECK_EQ(n->apu_at, n->cycles);
    nes_destroy(n);
}

/* CHR-RAM tiles, a nametable, 64 sprites over every line (flips, priorities, palettes; sprite 0 over an opaque
 * tile), and a program that changes $2001 (greyscale, the left-8-pixel masks) and $2000 (8x8 / 8x16, the sprite
 * table) at moving points of the frame, reads $2002, scrolls, and writes CHR-RAM and a palette entry through
 * $2006 / $2007. */
static nes_t *picture_machine(nes_timing_t t, const uint8_t *code, size_t len);

static nes_t *sprite_machine(nes_timing_t t) {
    static const uint8_t code[] = {
        0xE6, 0x10, 0xA6, 0x10, 0xCA, 0xD0, 0xFD, 0xA5, 0x10, 0x29, 0x1F, 0x09, 0x18, 0x8D, 0x01, 0x20, 0xA5, 0x10,
        0x29, 0x28, 0x8D, 0x00, 0x20, 0xAD, 0x02, 0x20, 0x8D, 0x05, 0x20, 0x8D, 0x05, 0x20, 0xA9, 0x00, 0x8D, 0x06,
        0x20, 0x8D, 0x06, 0x20, 0xA5, 0x10, 0x8D, 0x07, 0x20, 0xA9, 0x3F, 0x8D, 0x06, 0x20, 0xA5, 0x10, 0x29, 0x1F,
        0x8D, 0x06, 0x20, 0xA5, 0x10, 0x8D, 0x07, 0x20, 0x4C, 0x00, 0x80,
    };
    return picture_machine(t, code, sizeof code);
}

/* The sprite machine's CHR-RAM tiles, nametables, palette and sprites, running `code` at $8000. */
static nes_t *picture_machine(nes_timing_t t, const uint8_t *code, size_t len) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 0, 0, 0, &size);
    memcpy(rom + 16, code, len);
    nes_t *n = nes_create();
    nes_set_timing(n, t);
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    static const char *tiles[5][8] = {
        {"33333333", "33333333", "33333333", "33333333", "33333333", "33333333", "33333333", "33333333"},
        {"01230123", "12301230", "23012301", "30123012", "01230123", "12301230", "23012301", "30123012"},
        {"00011000", "00122100", "01233210", "12333321", "12333321", "01233210", "00122100", "00011000"},
        {"10000001", "02000020", "00300300", "00033000", "00033000", "00300300", "02000020", "10000001"},
        {"11110000", "11110000", "22220000", "22220000", "00003333", "00003333", "00001111", "00001111"},
    };
    for (int table = 0; table < 2; table++)
        for (int i = 0; i < 5; i++) nestu_tile(n, table, i, tiles[i]);
    for (int i = 0; i < 0x800; i++) n->ppu.ciram[i] = (uint8_t)(i * 7 % 5);
    for (int i = 0; i < 32; i++) n->ppu.palette[i] = (uint8_t)(i * 7 & 0x3F);
    for (int s = 0; s < 64; s++) {
        n->ppu.oam[s * 4] = (uint8_t)(s * 37 % 232);
        n->ppu.oam[s * 4 + 1] = (uint8_t)(s % 5);
        n->ppu.oam[s * 4 + 2] = (uint8_t)(s * 0x23 & 0xE3);
        n->ppu.oam[s * 4 + 3] = (uint8_t)(s * 53);
    }
    n->ppu.oam[0] = 20, n->ppu.oam[1] = 0, n->ppu.oam[3] = 40; /* sprite 0 over tile 0, opaque everywhere */
    return n;
}

TEST(nes_lazy_matches_lockstep_sprites) {
    for (int t = 0; t < 2; t++) {
        nes_t *a = sprite_machine(t ? NES_PAL : NES_NTSC), *b = sprite_machine(t ? NES_PAL : NES_NTSC);
        same_frames(a, b, 20);
        nes_destroy(a);
        nes_destroy(b);
    }
}

/* The sound chip's quiet runs (a channel whose output cannot change is advanced in closed form when synced) end
 * where running every cycle as a busy one does: a muted pulse at period 0, a playing pulse, a triangle held by its
 * linear counter, the noise; lengths run out at different times, so channels go quiet one by one. */
TEST(nes_apu_quiet_runs_match_every_cycle) {
    static const uint8_t idle[] = {0x4C, 0x00, 0x80};
    static const uint16_t regs[][2] = {
        {0x4015, 0x0F}, {0x4000, 0xBF}, {0x4002, 0x00}, {0x4003, 0x18}, {0x4004, 0x1F}, {0x4006, 0xFD},
        {0x4007, 0x00}, {0x4008, 0x00}, {0x400A, 0x40}, {0x400B, 0x08}, {0x400C, 0x1F}, {0x400E, 0x02},
        {0x400F, 0x30},
    };
    for (int t = 0; t < 2; t++) {
        nes_t *a = nestu_boot(idle, sizeof idle), *b = nestu_boot(idle, sizeof idle);
        nes_t *m[2] = {a, b};
        for (int k = 0; k < 2; k++) {
            nes_set_timing(m[k], t ? NES_PAL : NES_NTSC);
            nes_reset(m[k]);
            for (size_t r = 0; r < sizeof regs / sizeof regs[0]; r++) {
                nes_apu_write(m[k], regs[r][0], (uint8_t)regs[r][1]);
                nes_apu_cycle(m[k]);
            }
        }
        for (int i = 1; i <= 200000; i++) {
            nes_apu_cycle(a);
            b->apu_quiet = 0; /* every cycle a busy one */
            nes_apu_cycle(b);
            if (i % 997) continue;
            nes_apu_t now = a->apu;
            nes_apu_sync(a, &now);
            CHECK(memcmp(&now, &b->apu, sizeof now) == 0);
            CHECK(a->apu_mix == b->apu_mix);
            if (memcmp(&now, &b->apu, sizeof now) != 0) break;
        }
        nes_destroy(a);
        nes_destroy(b);
    }
}

/* Rendering switched on at every dot of a tile in turn (the delay grows 15 dots a round) while v, and so the picture
 * chip's bus, holds a CHR address: the tile's next read takes whatever the bus shows, as the chip does. */
TEST(nes_lazy_matches_lockstep_rendering_switched_on) {
    static const uint8_t code[] = {
        0xA9, 0x00, 0x8D, 0x06, 0x20, 0xA9, 0x09, 0x8D, 0x06, 0x20, 0xA9, 0x00, 0x8D, 0x01, 0x20, 0xE6, 0x10, 0xA6,
        0x10, 0xCA, 0xD0, 0xFD, 0xA9, 0x1E, 0x8D, 0x01, 0x20, 0xA0, 0x40, 0x88, 0xD0, 0xFD, 0x4C, 0x00, 0x80,
    };
    for (int t = 0; t < 2; t++) {
        nes_t *a = picture_machine(t ? NES_PAL : NES_NTSC, code, sizeof code);
        nes_t *b = picture_machine(t ? NES_PAL : NES_NTSC, code, sizeof code);
        same_frames(a, b, 20);
        nes_destroy(a);
        nes_destroy(b);
    }
}
