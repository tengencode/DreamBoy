/* European (PAL) timing (NESdev wiki: "Cycle reference chart", "APU Noise", "APU DMC", "APU Frame Counter"): 16 dots
 * every 5 CPU cycles, 312 lines with VBlank from line 241 to the pre-render line 311 and no odd-frame skip, the PAL
 * noise and DMC period tables and frame-counter steps, 50.0070 frames a second; and NTSC exactly as before. */
#include <math.h>
#include <stdlib.h>

#include "nestestutil.h"
#include "test.h"

/* The scene for nes_ntsc_unchanged: the sound channels on, then a loop writing a counter to $2001 (rendering,
 * greyscale and emphasis) and $4011 (the DMC's level) — so the picture and sound depend on every cycle's timing. */
static const uint8_t scene[] = {
    0xA9, 0x0F, 0x8D, 0x15, 0x40, /* LDA #$0F, STA $4015 */
    0xA9, 0xBF, 0x8D, 0x00, 0x40, /* LDA #$BF, STA $4000: duty 2, constant volume 15 */
    0xA9, 0x40, 0x8D, 0x02, 0x40, /* LDA #$40, STA $4002 */
    0xA9, 0x01, 0x8D, 0x03, 0x40, /* LDA #$01, STA $4003 */
    0xA9, 0x3F, 0x8D, 0x0C, 0x40, /* LDA #$3F, STA $400C: noise, constant volume 15 */
    0xA9, 0x04, 0x8D, 0x0E, 0x40, /* LDA #$04, STA $400E */
    0xA9, 0x08, 0x8D, 0x0F, 0x40, /* LDA #$08, STA $400F */
    0xE8,                         /* loop: INX */
    0x8E, 0x01, 0x20,             /* STX $2001 */
    0x8E, 0x11, 0x40,             /* STX $4011 */
    0x4C, 0x23, 0x80,             /* JMP loop */
};

static uint64_t fnv(uint64_t h, const void *p, size_t len) {
    for (size_t i = 0; i < len; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001B3ull;
    return h;
}

TEST(nes_ntsc_unchanged) {
    nes_t *n = nestu_boot(scene, sizeof scene);
    int16_t *buf = malloc(NES_AUDIO_FRAMES * 2 * sizeof *buf);
    uint64_t audio = 0xCBF29CE484222325ull;
    for (int f = 0; f < 120; f++) {
        nes_run_frame(n);
        size_t got = nes_audio_read(n, buf, NES_AUDIO_FRAMES);
        audio = fnv(audio, buf, got * 2 * sizeof *buf);
    }
    uint64_t frame = fnv(0xCBF29CE484222325ull, nes_framebuffer(n), NES_WIDTH * NES_HEIGHT * 2);
    /* Recorded before Task 11 changed anything. */
    CHECK_EQ(frame, 0x495381D2719D100Cull);
    CHECK_EQ(audio, 0x31E9FB94426F2F71ull);
    CHECK_EQ(nes_debug_cycles(n), 0x367DE0);
    free(buf);
    nes_destroy(n);
}

/* A powered-on PAL machine running JMP $8000. */
static nes_t *boot_pal(void) {
    static const uint8_t loop[] = {0x4C, 0x00, 0x80};
    nes_t *n = nestu_boot(loop, sizeof loop);
    nes_set_timing(n, NES_PAL);
    nes_reset(n);
    return n;
}

#define PAL_FRAME_DOTS 106392 /* 341 x 312 */

static long dot_pos(const nes_t *n) {
    return n->ppu.line * 341L + n->ppu.dot;
}

static void run_to(nes_t *n, int line, int dot) {
    for (long i = 0; n->ppu.line != line || n->ppu.dot != dot; i++) {
        if (i > 3 * PAL_FRAME_DOTS) {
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
    } while ((n->ppu.line != 240 || n->ppu.dot != 0) && dots < 3 * PAL_FRAME_DOTS);
    return dots;
}

TEST(nes_pal_frame_cycles) {
    nes_t *n = boot_pal();
    CHECK(fabs(nes_fps(n) - 50.0070) < 0.0001);
    /* 16 dots every 5 cycles, as 3, 3, 3, 3, 4. */
    int fours = 0;
    for (int k = 0; k < 5; k++) {
        long before = dot_pos(n);
        nes_tick(n);
        long d = dot_pos(n) - before;
        CHECK(d == 3 || d == 4);
        fours += d == 4;
    }
    CHECK_EQ(fours, 1);
    nes_run_frame(n); /* power-on's short first frame */
    uint64_t c0 = nes_debug_cycles(n), f0 = nes_debug_frames(n);
    for (int f = 0; f < 60; f++) nes_run_frame(n);
    CHECK_EQ(nes_debug_frames(n) - f0, 60);
    CHECK(fabs((double)(nes_debug_cycles(n) - c0) - 60 * 33247.5) <= 8);
    long dots = 0;
    for (int f = 0; f < 60; f++) dots += frame_dots(n);
    CHECK_EQ(dots, 60L * PAL_FRAME_DOTS);
    nes_destroy(n);
}

TEST(nes_pal_vblank_lines) {
    nes_t *n = boot_pal();
    run_to(n, 241, 1);
    CHECK_EQ(n->ppu.status & 0x80, 0);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.status & 0x80, 0x80);
    run_to(n, 261, 2); /* NTSC's pre-render line is still VBlank */
    CHECK_EQ(n->ppu.status & 0x80, 0x80);
    n->ppu.status |= 0x60;
    run_to(n, 311, 1);
    CHECK_EQ(n->ppu.status, 0xE0);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.status, 0x00);
    run_to(n, 311, 340);
    nes_ppu_dot(n);
    CHECK_EQ(n->ppu.line, 0);
    CHECK_EQ(n->ppu.dot, 0);
    nes_destroy(n);
}

TEST(nes_pal_no_odd_skip) {
    nes_t *n = boot_pal();
    n->ppu.mask = 0x08; /* rendering on: NTSC would drop a dot every other frame */
    CHECK_EQ(frame_dots(n), PAL_FRAME_DOTS);
    CHECK_EQ(frame_dots(n), PAL_FRAME_DOTS);
    CHECK_EQ(frame_dots(n), PAL_FRAME_DOTS);
    nes_destroy(n);
}

/* CPU cycles until the noise's shift register or the DMC's level moves. */
static long to_change(nes_t *n, int dmc) {
    uint16_t lfsr = n->apu.ch[3].lfsr;
    uint8_t level = n->apu.dmc_level;
    long k = 0;
    while ((dmc ? n->apu.dmc_level == level : n->apu.ch[3].lfsr == lfsr) && k < 100000) {
        nes_tick(n);
        k++;
    }
    return k;
}

TEST(nes_pal_noise_dmc_tables) {
    static const uint16_t noise[16] = {4, 8, 14, 30, 60, 88, 118, 148, 188, 236, 354, 472, 708, 944, 1890, 3778};
    static const uint16_t dmc[16] = {398, 354, 316, 298, 276, 236, 210, 198, 176, 148, 132, 118, 98, 78, 66, 50};
    nes_t *n = boot_pal();
    for (int i = 0; i < 16; i++) {
        nes_bus_write(n, 0x400E, (uint8_t)i);
        to_change(n, 0);
        CHECK_EQ(to_change(n, 0), noise[i]);
    }
    nes_destroy(n);
    for (int r = 0; r < 16; r++) {
        n = boot_pal();
        nes_bus_write(n, 0x4010, (uint8_t)r);
        nes_bus_write(n, 0x4011, 127);
        nes_bus_write(n, 0x4012, 0x01); /* $C040: zeros, so every bit takes the level down 2 */
        nes_bus_write(n, 0x4013, 0x00);
        nes_bus_write(n, 0x4015, 0x10);
        for (long k = 0; n->apu.dmc_silent && k < 100000; k++) nestu_step(n);
        to_change(n, 1);
        CHECK_EQ(to_change(n, 1), dmc[r]);
        nes_destroy(n);
    }
}

/* The CPU cycles after a $4017 write (on an odd cycle: 3 cycles' delay) at which the quarter-frame clock (pulse 1's
 * envelope), the half-frame clock (its length) and the frame IRQ came. */
static void follow(nes_t *n, uint8_t v, long cycles, long *q, int *nq, long *h, int *nh, long *irq) {
    nes_apu_ch_t *c = &n->apu.ch[0];
    nes_bus_write(n, 0x4015, 0x01);
    nes_bus_write(n, 0x4000, 0x00);
    nes_bus_write(n, 0x4003, 0x08);
    while ((n->cycles + 1) % 2 != 1) nes_tick(n);
    nes_bus_write(n, 0x4017, v);
    *nq = *nh = 0;
    *irq = -1;
    for (long k = 1; k <= cycles; k++) {
        uint8_t decay = c->env_decay, len = c->len;
        bool was = n->cpu.irq & NES_IRQ_FRAME;
        nes_tick(n);
        if (c->env_decay != decay && *nq < 16) q[(*nq)++] = k;
        if (c->len != len && *nh < 16) h[(*nh)++] = k;
        if (!was && (n->cpu.irq & NES_IRQ_FRAME) && *irq < 0) *irq = k;
    }
}

TEST(nes_pal_frame_counter) {
    long q[16], h[16], irq;
    int nq, nh;
    nes_t *n = boot_pal();
    follow(n, 0x00, 33254 + 8320, q, &nq, h, &nh, &irq);
    CHECK_EQ(nq, 5);
    CHECK_EQ(q[0], 3 + 8313);
    CHECK_EQ(q[1], 3 + 16627);
    CHECK_EQ(q[2], 3 + 24939);
    CHECK_EQ(q[3], 3 + 33253);
    CHECK_EQ(q[4], 3 + 33254 + 8313);
    CHECK_EQ(nh, 2);
    CHECK_EQ(h[0], 3 + 16627);
    CHECK_EQ(h[1], 3 + 33253);
    CHECK_EQ(irq, 3 + 33252);
    nes_destroy(n);

    n = boot_pal();
    follow(n, 0x80, 41566 + 8320, q, &nq, h, &nh, &irq);
    CHECK_EQ(nq, 6);
    CHECK_EQ(q[0], 3);
    CHECK_EQ(q[1], 3 + 8313);
    CHECK_EQ(q[2], 3 + 16627);
    CHECK_EQ(q[3], 3 + 24939);
    CHECK_EQ(q[4], 3 + 41565);
    CHECK_EQ(q[5], 3 + 41566 + 8313);
    CHECK_EQ(nh, 3);
    CHECK_EQ(h[2], 3 + 41565);
    CHECK_EQ(irq, -1);
    nes_destroy(n);
}

TEST(nes_pal_samples_per_frame) {
    nes_t *n = boot_pal();
    int16_t *buf = malloc(NES_AUDIO_FRAMES * 2 * sizeof *buf);
    nes_run_frame(n);
    while (nes_audio_read(n, buf, NES_AUDIO_FRAMES)) {}
    long total = 0;
    for (int f = 0; f < 600; f++) {
        nes_run_frame(n);
        total += (long)nes_audio_read(n, buf, NES_AUDIO_FRAMES);
    }
    CHECK(labs(total - lround(600 * 32768.0 / 50.0070)) <= 2);
    free(buf);
    nes_destroy(n);
}
