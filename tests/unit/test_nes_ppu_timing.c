/* The picture chip's timing (NESdev wiki: "PPU frame timing", "PPU rendering", "PPU scrolling", "NMI"): 341 dots x
 * 262 lines, the VBlank flag and the NMI, the $2002 read races, the odd frame's skipped dot, the copies of t into v
 * and the coarse X / Y increments, and where nes_run_frame stops. */
#include "nestestutil.h"
#include "test.h"

#define NTSC_FRAME_DOTS 89342 /* 341 x 262 */

static nes_t *boot(void) {
    static const uint8_t loop[] = {0x4C, 0x00, 0x80}; /* JMP $8000 */
    return nestu_boot(loop, sizeof loop);
}

/* CPU cycles (reads of RAM) until the chip's next dot is at or past (line, dot) on that line. */
static void cycles_to(nes_t *n, int line, int dot) {
    while (n->ppu.line != line || n->ppu.dot < dot) nes_bus_read(n, 0x0000);
}

static void run_to(nes_t *n, int line, int dot) {
    for (long i = 0; n->ppu.line != line || n->ppu.dot != dot; i++) {
        if (i > 200000) { /* more than two frames: never reached */
            CHECK(!"position reached");
            return;
        }
        nes_ppu_dot(n);
    }
}

/* Dots from the next (240, 0) to the one after. */
static long frame_dots(nes_t *n) {
    run_to(n, 240, 0);
    long dots = 0;
    do {
        nes_ppu_dot(n);
        dots++;
    } while ((n->ppu.line != 240 || n->ppu.dot != 0) && dots < 200000);
    return dots;
}

TEST(nes_ppu_frame_shape) {
    nes_t *n = boot();
    int line, dot;
    nes_debug_ppu_pos(n, &line, &dot);
    CHECK_EQ(line, 0);
    CHECK_EQ(dot, 21); /* the reset sequence's 7 cycles (nestest's log: PPU 0, 21 at CYC 7) */
    run_to(n, 5, 0);
    for (int i = 0; i < 341; i++) nes_ppu_dot(n);
    CHECK_EQ(n->ppu.line, 6);
    CHECK_EQ(n->ppu.dot, 0);
    run_to(n, 261, 340);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.line, 0);
    CHECK_EQ(n->ppu.dot, 0);
    frame_dots(n);
    uint64_t frames = nes_debug_frames(n);
    CHECK_EQ(frame_dots(n), NTSC_FRAME_DOTS); /* rendering off: every frame whole */
    CHECK_EQ(frame_dots(n), NTSC_FRAME_DOTS);
    CHECK_EQ(nes_debug_frames(n), frames + 2);
    nes_destroy(n);
}

TEST(nes_ppu_vbl_flag) {
    nes_t *n = boot();
    run_to(n, 241, 1);
    CHECK_EQ(n->ppu.status & 0x80, 0);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.status & 0x80, 0x80);
    n->ppu.status |= 0x60; /* sprite 0 hit and overflow (Task 6 sets them) are cleared with it */
    run_to(n, 261, 1);
    CHECK_EQ(n->ppu.status, 0xE0);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.status, 0x00);
    nes_destroy(n);
}

TEST(nes_ppu_nmi_edge) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2000, 0x80);
    run_to(n, 241, 1);
    nes_ppu_dot(n);
    CHECK(n->cpu.nmi_line);
    CHECK(!n->cpu.nmi_edge); /* the CPU has not looked yet */
    nes_bus_read(n, 0x0000);
    CHECK(n->cpu.nmi_edge);
    cycles_to(n, 261, 2);
    CHECK(!n->cpu.nmi_line); /* the flag cleared: the line drops */

    nes_bus_write(n, 0x2000, 0x00); /* NMI off: VBlank raises nothing */
    n->cpu.nmi_edge = false;
    cycles_to(n, 241, 10);
    CHECK(!n->cpu.nmi_edge);
    nes_destroy(n);
}

/* The CPU looks at the NMI line once a cycle, after the cycle's first dot (ppu_vbl_nmi's 05, 07 and 08): the line
 * must be high then. The $2000 write's cycle runs the 3 dots from (line, dot). */
static bool nmi_after_write(int line, int dot, uint8_t ctrl) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2000, ctrl ^ 0x80);
    run_to(n, line, dot);
    nes_bus_write(n, 0x2000, ctrl);
    for (int i = 0; i < 10; i++) nes_bus_read(n, 0x0000);
    bool edge = n->cpu.nmi_edge;
    nes_destroy(n);
    return edge;
}

TEST(nes_ppu_nmi_sampled_once_a_cycle) {
    /* NMI off in the cycle whose dots are ... */
    CHECK(!nmi_after_write(240, 340, 0x00)); /* (240, 340), (241, 0), (241, 1): the flag after the look */
    CHECK(!nmi_after_write(241, 0, 0x00));   /* (241, 0), (241, 1), (241, 2): the same */
    CHECK(nmi_after_write(241, 1, 0x00));    /* (241, 1) ...: the flag at the first dot, seen */
    /* NMI on with the flag up; the next cycle's first dot ... */
    CHECK(nmi_after_write(260, 338, 0x80));  /* is (261, 0): the flag still up, seen */
    CHECK(!nmi_after_write(260, 339, 0x80)); /* is (261, 1): the flag cleared before the look */
}

/* A $2002 read whose CPU cycle leaves the chip at (241, dot_after): the flag is set while dot 1 runs. One dot before
 * (dot_after 1) reads clear and stops the flag and the NMI for this frame; on the dot or one after (2, 3) reads set
 * and stops the NMI; later reads set and the NMI stays. */
static void race(int dot_after, uint8_t want_read, bool want_flag_later, bool want_nmi) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2000, 0x80);
    if (dot_after >= 3) run_to(n, 241, dot_after - 3);
    else run_to(n, 240, 338 + dot_after);
    CHECK_EQ(nes_bus_read(n, 0x2002) & 0x80, want_read);
    CHECK_EQ(n->ppu.line, 241);
    CHECK_EQ(n->ppu.dot, dot_after);
    cycles_to(n, 241, 10);
    CHECK_EQ((n->ppu.status & 0x80) != 0, want_flag_later);
    CHECK_EQ(n->cpu.nmi_edge, want_nmi);
    nes_destroy(n);
}

TEST(nes_ppu_vbl_read_races) {
    race(0, 0x00, true, true);   /* two dots before: the flag comes as usual */
    race(1, 0x00, false, false); /* one dot before */
    race(2, 0x80, false, false); /* on the dot */
    race(3, 0x80, false, false); /* one after */
    race(4, 0x80, false, true);  /* two after: read and cleared, but the NMI already went */
}

TEST(nes_ppu_odd_frame_dot) {
    nes_t *n = boot();
    n->ppu.mask = 0x08; /* rendering on: every other frame is one dot short */
    long a = frame_dots(n), b = frame_dots(n);
    CHECK(a + b == 2 * NTSC_FRAME_DOTS - 1);
    CHECK(a == NTSC_FRAME_DOTS - 1 || b == NTSC_FRAME_DOTS - 1);
    if (!n->ppu.odd) frame_dots(n); /* the skip: (261, 339) goes straight to (0, 0) */
    run_to(n, 261, 339);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.line, 0);
    CHECK_EQ(n->ppu.dot, 0);

    n->ppu.mask = 0x00; /* rendering off: never */
    CHECK_EQ(frame_dots(n), NTSC_FRAME_DOTS);
    CHECK_EQ(frame_dots(n), NTSC_FRAME_DOTS);

    /* Decided while dot 338 runs (ppu_vbl_nmi's 10): rendering switched on or off after it is too late. */
    if (!n->ppu.odd) frame_dots(n);
    run_to(n, 261, 339);
    n->ppu.mask = 0x08;
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.dot, 340);
    frame_dots(n);
    if (!n->ppu.odd) frame_dots(n);
    run_to(n, 261, 339);
    n->ppu.mask = 0x00;
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.line, 0);
    CHECK_EQ(n->ppu.dot, 0);
    nes_destroy(n);
}

/* With rendering on, v takes t's horizontal bits at dot 257 and its vertical bits at dots 280-304 of the pre-render
 * line; coarse X steps at dots 8, 16 ... 256, 328 and 336, and Y at dot 256. */
TEST(nes_ppu_scroll_copies) {
    nes_t *n = boot();
    n->ppu.mask = 0x08;
    run_to(n, 261, 0);
    n->ppu.t = 0;
    n->ppu.v = 0x7FFF;
    run_to(n, 261, 305);
    CHECK_EQ(n->ppu.v, 0x0000);
    run_to(n, 0, 0);
    CHECK_EQ(n->ppu.v, 0x0002); /* the next line's first two tiles */
    run_to(n, 0, 257);
    CHECK_EQ(n->ppu.v, 0x1402); /* 32 coarse X steps (past the nametable's edge) and fine Y + 1 */
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.v, 0x1000);

    run_to(n, 1, 256);
    n->ppu.v = 0x7000 | 29 << 5; /* fine Y 7, coarse Y 29: the next nametable down */
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.v, 0x0801);
    run_to(n, 2, 256);
    n->ppu.v = 0x7000 | 31 << 5; /* coarse Y 31 (the attribute rows): back to 0, same nametable */
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.v, 0x0001);

    n->ppu.mask = 0x00; /* rendering off: v stays */
    n->ppu.v = 0x1234;
    run_to(n, 3, 300);
    CHECK_EQ(n->ppu.v, 0x1234);
    nes_destroy(n);
}

/* Review Focus 4: a game with rendering off for 100 frames, then on. Every nes_run_frame returns at line 240 with one
 * frame counted; the frames' lengths are the picture chip's. */
TEST(nes_ppu_rendering_off_frames) {
    static const uint8_t code[] = {0xA9, 0x00, 0x8D, 0x01, 0x20, 0x4C, 0x05, 0x80}; /* $2001 = 0; JMP to itself */
    nes_t *n = nestu_boot(code, sizeof code);
    for (int pass = 0; pass < 2; pass++) {
        if (pass) nes_bus_write(n, 0x2001, 0x08);
        uint64_t start = 0;
        for (int f = 0; f < 100; f++) {
            uint64_t frames = nes_debug_frames(n);
            if (f == 40) start = nes_debug_cycles(n);
            nes_run_frame(n);
            CHECK_EQ(nes_debug_frames(n), frames + 1);
            int line, dot;
            nes_debug_ppu_pos(n, &line, &dot);
            CHECK_EQ(line, 240);
            CHECK(dot < 9); /* JMP: 3 cycles */
        }
        long dots = (long)(nes_debug_cycles(n) - start) * 3;
        long want = pass ? 60 * NTSC_FRAME_DOTS - 30 : 60 * NTSC_FRAME_DOTS;
        CHECK(dots >= want - 8 && dots <= want + 8);
    }
    nes_destroy(n);
}
