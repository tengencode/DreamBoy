#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 6: lines, frames, the H / V counters, the refresh pause, NMI and the H / V IRQ. */

/* A read of $2137 that ends at line v, offset off: the latched H / V counters. */
static void latch_at(snes_t *s, int v, uint32_t off, int *h, int *vv) {
    snestu_go(s, v, off - 6);
    snes_debug_read(s, 0x002137);
    *h = s->io.lat_h;
    *vv = s->io.lat_v;
}

static int64_t diff(uint64_t a, uint64_t b) {
    return (int64_t)(a - b);
}

TEST(snes_frame_clocks) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0); /* STP at the reset address */
    CHECK(s != NULL);
    snes_run_frame(s);
    CHECK_EQ(s->io.v, 225);
    CHECK_EQ(s->clock, 225u * 1364);
    uint64_t t = s->clock;
    for (int f = 0; f < 6; f++) {
        snes_run_frame(s);
        CHECK_EQ(s->clock - t, f % 2 ? 357364u : 357368u); /* the short line V = 240 in every other frame */
        t = s->clock;
    }
    CHECK_EQ(snes_debug_frames(s), 6);
    /* A busy CPU (BRA to itself: 22 clocks) ends each frame within one instruction and a refresh pause. */
    const uint8_t loop[] = {0x80, 0xFE};
    snestu_code(s, 0x7E0100, loop, sizeof loop);
    snes_run_frame(s);
    t = s->clock;
    for (int f = 0; f < 4; f++) {
        snes_run_frame(s);
        int64_t d = diff(s->clock, t) - (s->io.field ? 357368 : 357364);
        CHECK(d > -62 && d < 62);
        t = s->clock;
        int v, hc;
        snes_debug_pos(s, &v, &hc);
        CHECK_EQ(v, 225);
        CHECK(hc < 62);
    }
    snes_destroy(s);
    /* PAL: 312 lines of 1,364 clocks, every frame the same. */
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    s = snes_create();
    snes_set_tv(s, SNES_PAL);
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    snes_run_frame(s);
    t = s->clock;
    for (int f = 0; f < 3; f++) {
        snes_run_frame(s);
        CHECK_EQ(s->clock - t, 425568u);
        t = s->clock;
    }
    snes_destroy(s);
    free(rom);
}

TEST(snes_hcounter) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    snes_debug_write(s, 0x004201, 0xFF); /* WRIO bit 7 set: $2137 latches */
    /* Four clocks a dot, except dots 323 and 327 (six clocks each). */
    static const struct { uint32_t off; int h; } before[] = {{6, 1}, {7, 1}, {8, 2}, {400, 100}, {537, 134}};
    static const struct { uint32_t off; int h; } after[] = {
        {1291, 322}, {1292, 323}, {1297, 323}, {1298, 324}, {1309, 326},
        {1310, 327}, {1315, 327}, {1316, 328}, {1363, 339}};
    int h, v;
    for (size_t i = 0; i < sizeof before / sizeof before[0]; i++) {
        latch_at(s, 5, before[i].off, &h, &v);
        CHECK_EQ(v, 5);
        CHECK_EQ(h, before[i].h);
    }
    for (size_t i = 0; i < sizeof after / sizeof after[0]; i++) {
        latch_at(s, 6, after[i].off, &h, &v);
        CHECK_EQ(v, 6);
        if (h != after[i].h) fprintf(stderr, "  offset %u\n", after[i].off);
        CHECK_EQ(h, after[i].h);
    }
    /* The short line (V = 240 of the second frame): four clocks for every dot. */
    snes_run_frame(s);
    snes_run_frame(s);
    CHECK_EQ(s->io.field, 1);
    latch_at(s, 240, 1356, &h, &v);
    CHECK_EQ(v, 240);
    CHECK_EQ(h, 339);
    CHECK_EQ(s->io.line_len, 1360);
    /* WRIO bit 7 clear: $2137 does not latch (the 1 -> 0 write itself does). */
    snes_debug_write(s, 0x004201, 0x7F);
    int lh = s->io.lat_h, lv = s->io.lat_v;
    latch_at(s, 250, 100, &h, &v);
    CHECK_EQ(v, lv);
    CHECK_EQ(h, lh);
    snes_destroy(s);
}

TEST(snes_refresh_pause) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t nops[] = {0xEA, 0xEA, 0xEA};
    snestu_code(s, 0x7E0200, nops, sizeof nops);
    snestu_go(s, 3, 530);
    uint64_t t = s->clock;
    snes_debug_step(s); /* fetch to 538, internal cycle to 544, then the 40-clock pause */
    CHECK_EQ(s->clock - t, 14 + 40);
    t = s->clock;
    snes_debug_step(s);
    CHECK_EQ(s->clock - t, 14);
    snes_destroy(s);
}

TEST(snes_nmi_timing) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* The flag rises at V = 225, clock 2 (dot 0.5): a read ending a CPU cycle before sees 0, one ending at it 1. */
    snestu_go(s, 224, 1364 - 10);
    CHECK_EQ(snes_debug_read(s, 0x004210) & 0x80, 0); /* ends at V = 224, clock 1,360 */
    uint8_t v = snes_debug_read(s, 0x004210);       /* ends at V = 225, clock 2 */
    CHECK_EQ(s->io.v, 225);
    CHECK_EQ(v & 0x80, 0x80);
    CHECK_EQ(v & 0x0F, 2); /* the CPU's version */
    CHECK_EQ(snes_debug_read(s, 0x004210) & 0x80, 0); /* cleared by the read */
    /* HVBJOY: VBlank from V = 225 to the frame's end. */
    CHECK_EQ(snes_debug_read(s, 0x004212) & 0x80, 0x80);
    snestu_go(s, 261, 1000);
    CHECK_EQ(snes_debug_read(s, 0x004212) & 0x80, 0x80);
    snestu_go(s, 0, 100);
    CHECK_EQ(snes_debug_read(s, 0x004212) & 0x80, 0);
    /* HBlank: from dot 274 to dot 1. */
    snestu_go(s, 10, 1096 - 7);
    CHECK_EQ(snes_debug_read(s, 0x004212) & 0x40, 0); /* ends at 1,095: dot 273 */
    snestu_go(s, 10, 1096 - 6 + 4);
    CHECK_EQ(snes_debug_read(s, 0x004212) & 0x40, 0x40);
    snestu_go(s, 11, 2);
    CHECK_EQ(snes_debug_read(s, 0x004212) & 0x40, 0); /* ends at 8: dot 2 */
    snes_destroy(s);

    /* Entered at the next instruction boundary when NMITIMEN bit 7 is set: the vector $FFFA (emulation mode) points
     * at an STP in WRAM. */
    s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    s->rom[0x7FFA] = 0x00, s->rom[0x7FFB] = 0x03; /* $0300 */
    s->wram[0x300] = 0xDB;
    const uint8_t loop[] = {0x80, 0xFE};
    snestu_code(s, 0x7E0100, loop, sizeof loop);
    snes_debug_write(s, 0x004200, 0x80);
    snes_run_frame(s); /* to V = 225 */
    CHECK(!s->cpu.stp);
    snes_run_frame(s);
    CHECK(s->cpu.stp);
    CHECK_EQ(s->cpu.pc, 0x0301);
    snes_destroy(s);

    /* Enabling NMI while the flag is up raises one at once. */
    s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    s->rom[0x7FFA] = 0x00, s->rom[0x7FFB] = 0x03;
    s->wram[0x300] = 0xDB;
    snestu_code(s, 0x7E0100, loop, sizeof loop);
    snestu_go(s, 230, 100);
    snes_debug_write(s, 0x004200, 0x80);
    snes_debug_step(s);
    snes_debug_step(s);
    CHECK(s->cpu.pc == 0x0301 || s->cpu.pc == 0x0300);
    snes_destroy(s);
}

static uint8_t timeup(snes_t *s) {
    return snes_debug_read(s, 0x004211) & 0x80;
}

TEST(snes_irq_htime_vtime) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* H only: every line at dot HTIME. */
    snes_debug_write(s, 0x004207, 100);
    snes_debug_write(s, 0x004208, 0);
    snes_debug_write(s, 0x004200, 0x10);
    snestu_go(s, 20, 300);
    CHECK_EQ(timeup(s), 0x80); /* left from line 19 */
    snestu_go(s, 20, 400 - 6 - 6);
    CHECK_EQ(timeup(s), 0);
    CHECK_EQ(timeup(s), 0x80); /* this read ends at clock 400 */
    CHECK_EQ(timeup(s), 0);    /* cleared by the read */
    snestu_go(s, 21, 400 + 1);
    snes_debug_write(s, 0x004200, 0x00); /* IRQs off: the flag is dropped */
    CHECK_EQ(timeup(s), 0);
    /* V only: line VTIME at dot 0. */
    snes_debug_write(s, 0x004209, 50);
    snes_debug_write(s, 0x00420A, 0);
    snes_debug_write(s, 0x004200, 0x20);
    snestu_go(s, 49, 1000);
    CHECK_EQ(timeup(s), 0);
    snestu_go(s, 50, 0);
    CHECK_EQ(timeup(s), 0x80);
    snestu_go(s, 51, 10);
    CHECK_EQ(timeup(s), 0);
    /* H and V: line VTIME at dot HTIME only. */
    snes_debug_write(s, 0x004207, 50);
    snes_debug_write(s, 0x004209, 60);
    snes_debug_write(s, 0x004200, 0x30);
    snestu_go(s, 59, 300);
    CHECK_EQ(timeup(s), 0);
    snestu_go(s, 60, 200 - 6 - 6);
    CHECK_EQ(timeup(s), 0);
    CHECK_EQ(timeup(s), 0x80);
    snestu_go(s, 61, 300);
    CHECK_EQ(timeup(s), 0);
    /* HTIME past the line's last dot never fires. */
    snes_debug_write(s, 0x004207, 0xFF);
    snes_debug_write(s, 0x004208, 0x01);
    snes_debug_write(s, 0x004200, 0x10);
    snestu_go(s, 100, 1300);
    CHECK_EQ(timeup(s), 0);
    snes_destroy(s);
}

TEST(snes_irq_level_held) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    s->rom[0x7FFE] = 0x00, s->rom[0x7FFF] = 0x04; /* IRQ / BRK vector $0400 (emulation mode) */
    const uint8_t handler[] = {0xEE, 0x10, 0x00, 0x40}; /* INC $0010; RTI (never reads TIMEUP) */
    memcpy(s->wram + 0x400, handler, sizeof handler);
    s->wram[0x10] = 0;
    const uint8_t main[] = {0x58, 0x80, 0xFE}; /* CLI; BRA to itself */
    snestu_code(s, 0x7E0100, main, sizeof main);
    snes_debug_write(s, 0x004207, 10);
    snes_debug_write(s, 0x004208, 0);
    snes_debug_write(s, 0x004209, 5);
    snes_debug_write(s, 0x00420A, 0);
    snes_debug_write(s, 0x004200, 0x30); /* once a frame, at V = 5 */
    for (int i = 0; i < 4000 && s->wram[0x10] < 3; i++) snes_debug_step(s);
    CHECK(s->wram[0x10] >= 3); /* the line stays low: the handler runs again after each RTI */
    CHECK_EQ(s->io.v, 5);
    /* Acknowledged: it stops. */
    timeup(s);
    uint8_t n = s->wram[0x10];
    for (int i = 0; i < 200; i++) snes_debug_step(s);
    CHECK(s->wram[0x10] - n <= 1);
    snes_destroy(s);
}

/* Review Focus 4: a game that never lets go still gives one frame per call, ending at VBlank. */
static void frames_end(snes_t *s, int count) {
    snes_run_frame(s);
    uint64_t t = s->clock;
    for (int f = 0; f < count; f++) {
        uint64_t frames = snes_debug_frames(s);
        snes_run_frame(s);
        CHECK_EQ(snes_debug_frames(s), frames + 1);
        int64_t d = diff(s->clock, t) - (s->io.field ? 357368 : 357364);
        if (!(d > -100 && d < 100)) fprintf(stderr, "  frame %d: %lld\n", f, (long long)d);
        CHECK(d > -100 && d < 100);
        CHECK_EQ(s->io.v, 225);
        t = s->clock;
    }
}

TEST(snes_frame_always_ends) {
    /* STP. */
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    frames_end(s, 4);
    snes_destroy(s);
    /* WAI with every interrupt off. */
    s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    const uint8_t wai[] = {0xCB, 0x80, 0xFD};
    snestu_code(s, 0x7E0100, wai, sizeof wai);
    frames_end(s, 4);
    CHECK(s->cpu.wai);
    snes_destroy(s);
    /* An NMI handler that never reads $4210, with forced blank on, for 600 frames. */
    s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    s->rom[0x7FFA] = 0x00, s->rom[0x7FFB] = 0x03;
    s->wram[0x300] = 0xEE, s->wram[0x301] = 0x20, s->wram[0x302] = 0x00, s->wram[0x303] = 0x40; /* INC $20; RTI */
    s->wram[0x20] = 0;
    const uint8_t loop[] = {0x80, 0xFE};
    snestu_code(s, 0x7E0100, loop, sizeof loop);
    snes_debug_write(s, 0x002100, 0x80);
    snes_debug_write(s, 0x004200, 0x80);
    frames_end(s, 600);
    CHECK_EQ(s->wram[0x20], (uint8_t)600);
    snes_destroy(s);
}

/* Overscan switched on before line 225 and off again after it: that frame has no VBlank line, and the frame still
 * ends where the next one begins (final review, 21a Task 18). */
TEST(snes_frame_ends_without_vblank) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    snes_run_frame(s);
    snestu_go(s, 200, 0); /* the next frame */
    s->io.overscan = true;
    snestu_go(s, 230, 0); /* line 225 passed with VBlank at 240 */
    s->io.overscan = false; /* now VBlank would be at 225: passed already */
    uint64_t c0 = snes_debug_clock(s), f0 = snes_debug_frames(s);
    snes_run_frame(s);
    CHECK_EQ(snes_debug_frames(s), f0 + 1);
    CHECK(snes_debug_clock(s) - c0 < 40 * 1364); /* it ended as line 0 began, not at the next frame's 225 */
    snes_destroy(s);
}
