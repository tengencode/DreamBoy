/* The sound chip without the sample channel (NESdev wiki: "APU", "APU Pulse", "APU Sweep", "APU Envelope", "APU
 * Length Counter", "APU Triangle", "APU Noise", "APU Frame Counter", "APU Mixer"): the channels, the frame counter
 * and its IRQ, $4015, the mixer, the output filters and the samples at 32,768 Hz. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "nestestutil.h"
#include "test.h"

static nes_t *boot(void) {
    static const uint8_t loop[] = {0x4C, 0x00, 0x80}; /* JMP $8000 */
    return nestu_boot(loop, sizeof loop);
}

static void wr(nes_t *n, uint16_t addr, uint8_t v) {
    nes_bus_write(n, addr, v);
}

/* CPU cycles until channel ch's sequencer (or the noise's shift register) moves; 100,000 if it never does. */
static long to_step(nes_t *n, int ch) {
    const nes_apu_ch_t *c = &n->apu.ch[ch];
    uint8_t step = c->step;
    uint16_t lfsr = c->lfsr;
    long k = 0;
    while (c->step == step && c->lfsr == lfsr && k < 100000) {
        nes_tick(n);
        k++;
    }
    return k;
}

TEST(nes_apu_pulse_duty) {
    static const char *const want[4] = {"01000000", "01100000", "01111000", "10011111"};
    for (int d = 0; d < 4; d++) {
        nes_t *n = boot();
        wr(n, 0x4015, 0x01);
        wr(n, 0x4000, (uint8_t)(d << 6 | 0x30 | 15)); /* halt, constant volume 15 */
        wr(n, 0x4002, 0x08);
        n->apu.ch[0].timer = 100;
        wr(n, 0x4003, 0x08); /* the sequencer starts again at step 0 */
        nes_apu_cycle(n);    /* the length lands */
        char got[9] = {0};
        for (int i = 0; i < 8; i++) {
            if (i) to_step(n, 0);
            uint8_t level = nes_apu_level(n, 0);
            got[i] = level == 15 ? '1' : level == 0 ? '0' : '?';
        }
        CHECK(!strcmp(got, want[d]));
        nes_destroy(n);
    }
}

TEST(nes_apu_pulse_timer) {
    static const uint16_t periods[] = {8, 0x155, 0x7FF};
    for (int i = 0; i < 3; i++) {
        nes_t *n = boot();
        wr(n, 0x4006, (uint8_t)periods[i]);
        wr(n, 0x4007, (uint8_t)(periods[i] >> 8));
        to_step(n, 1);
        CHECK_EQ(to_step(n, 1), (periods[i] + 1) * 2);
        nes_destroy(n);
    }
}

/* Pulse 1 with duty 3 (high at step 0) and a timer far from running out, so its level is its volume. A length or
 * halt flag written lands one cycle later (nes_apu_cycle). */
static nes_t *pulse_at_step0(void) {
    nes_t *n = boot();
    n->apu.ch[0].timer = 30000;
    wr(n, 0x4015, 0x01);
    wr(n, 0x4002, 0x80);
    return n;
}

TEST(nes_apu_envelope) {
    nes_t *n = pulse_at_step0();
    wr(n, 0x4000, 0xC0 | 0x30 | 7); /* constant volume 7 */
    wr(n, 0x4003, 0x08);
    nes_apu_cycle(n);
    CHECK_EQ(nes_apu_level(n, 0), 7);
    nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 7);

    wr(n, 0x4000, 0xC0 | 2); /* the envelope, divider period 3, no loop */
    wr(n, 0x4003, 0x08);     /* start */
    nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 15);
    nes_apu_quarter(n);
    nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 15);
    nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 14);
    for (int i = 0; i < 14 * 3; i++) nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 0);
    for (int i = 0; i < 9; i++) nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 0); /* stays at 0 */

    wr(n, 0x4000, 0xC0 | 0x20 | 2); /* loop */
    nes_apu_cycle(n);
    for (int i = 0; i < 3; i++) nes_apu_quarter(n);
    CHECK_EQ(nes_apu_level(n, 0), 15);
    nes_destroy(n);
}

TEST(nes_apu_sweep) {
    for (int ch = 0; ch < 2; ch++) {
        nes_t *n = boot();
        uint16_t r = (uint16_t)(0x4000 + 4 * ch);
        wr(n, 0x4015, 0x03);
        wr(n, r + 2, 0x00);
        wr(n, r + 3, 0x09);    /* period $100 */
        wr(n, r + 1, 0x89);    /* on, divider 0, negate, shift 1 */
        nes_apu_half(n);
        CHECK_EQ(n->apu.ch[ch].period, ch == 0 ? 0x7F : 0x80); /* ones' complement on pulse 1, two's on pulse 2 */
        wr(n, r + 1, 0x88);    /* shift 0: never updated */
        nes_apu_half(n);
        CHECK_EQ(n->apu.ch[ch].period, ch == 0 ? 0x7F : 0x80);
        wr(n, r + 1, 0x81);    /* up by half */
        nes_apu_half(n);
        CHECK_EQ(n->apu.ch[ch].period, ch == 0 ? 0xBE : 0xC0);
        nes_destroy(n);
    }

    nes_t *n = pulse_at_step0();
    wr(n, 0x4000, 0xF0 | 15);
    wr(n, 0x4001, 0x00);       /* the sweep off */
    wr(n, 0x4002, 0x07);
    wr(n, 0x4003, 0x08);
    nes_apu_cycle(n);
    CHECK_EQ(nes_apu_level(n, 0), 0); /* period < 8: muted */
    wr(n, 0x4002, 0x08);
    CHECK_EQ(nes_apu_level(n, 0), 15);
    wr(n, 0x4002, 0x00);
    wr(n, 0x4003, 0x0C);       /* $400: the target $400 + ($400 >> 0) > $7FF: muted with the sweep off */
    CHECK_EQ(nes_apu_level(n, 0), 0);
    wr(n, 0x4001, 0x01);       /* shift 1: the target $600 */
    CHECK_EQ(nes_apu_level(n, 0), 15);
    wr(n, 0x4002, 0xFF);
    wr(n, 0x4003, 0x0F);       /* $7FF */
    CHECK_EQ(nes_apu_level(n, 0), 0);
    wr(n, 0x4001, 0x09);       /* negated: the target goes down, never muted */
    CHECK_EQ(nes_apu_level(n, 0), 15);
    nes_destroy(n);
}

TEST(nes_apu_length_table) {
    static const uint8_t table[32] = {10, 254, 20, 2,  40, 4,  80, 6,  160, 8,  60, 10, 14, 12, 26, 14,
                                      12, 16,  24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
    for (int i = 0; i < 32; i++) {
        nes_t *n = boot();
        wr(n, 0x4015, 0x01);
        wr(n, 0x4000, 0x10);
        wr(n, 0x4003, (uint8_t)(i << 3));
        int halves = 0;
        while ((nes_bus_read(n, 0x4015) & 1) && halves < 300) {
            nes_apu_half(n);
            halves++;
        }
        CHECK_EQ(halves, table[i]);
        nes_destroy(n);
    }

    nes_t *n = boot();
    wr(n, 0x4015, 0x01);
    wr(n, 0x4000, 0x30);       /* halt */
    wr(n, 0x4003, 0x18);       /* 2 */
    nes_apu_cycle(n);
    for (int i = 0; i < 10; i++) nes_apu_half(n);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 1, 1);
    wr(n, 0x4015, 0x00);       /* off: the counter goes to 0 */
    CHECK_EQ(nes_bus_read(n, 0x4015) & 1, 0);
    wr(n, 0x4003, 0x18);       /* not loaded while off */
    CHECK_EQ(nes_bus_read(n, 0x4015) & 1, 0);
    nes_destroy(n);
}

/* Pulse 1 at length 254 in 4-step mode, stopped so that the next write lands `before` cycles before the first
 * half-frame clock. */
static nes_t *before_half_clock(int before) {
    nes_t *n = boot();
    wr(n, 0x4015, 0x01);
    wr(n, 0x4000, 0x00);
    wr(n, 0x4003, 0x08);
    wr(n, 0x4017, 0x00);
    uint64_t clock = n->cycles + (n->cycles & 1 ? 3 : 4) + 14913;
    while (n->cycles + 1 < clock - before) nes_tick(n);
    return n;
}

static uint8_t len_after(nes_t *n, uint16_t addr, uint8_t v) {
    wr(n, addr, v);
    for (int i = 0; i < 4; i++) nes_tick(n);
    return n->apu.ch[0].len;
}

TEST(nes_apu_length_write_timing) {
    static const struct { int before; uint16_t addr; uint8_t v; uint8_t len; } cases[] = {
        {2, 0x4000, 0x20, 254}, /* halted two cycles before the clock: not clocked */
        {1, 0x4000, 0x20, 253}, /* one cycle before: the halt lands after the clock */
        {2, 0x4003, 0x00, 9},   /* a reload two cycles before: 10, then clocked */
        {1, 0x4003, 0x00, 253}, /* one cycle before, the counter not 0: lost */
        {0, 0x4003, 0x00, 10},  /* in the clock's cycle: after it */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        nes_t *n = before_half_clock(cases[i].before);
        CHECK_EQ(len_after(n, cases[i].addr, cases[i].v), cases[i].len);
        nes_destroy(n);
    }
    nes_t *n = before_half_clock(1);
    n->apu.ch[0].len = 0;       /* the counter at 0: a reload one cycle before the clock works */
    CHECK_EQ(len_after(n, 0x4003, 0x00), 10);
    nes_destroy(n);
}

TEST(nes_apu_triangle) {
    nes_t *n = boot();
    nes_apu_ch_t *c = &n->apu.ch[2];
    wr(n, 0x4015, 0x04);
    wr(n, 0x4008, 0x05);       /* control clear, linear reload 5 */
    wr(n, 0x400A, 0x08);
    wr(n, 0x400B, 0x08);       /* length 254, the reload flag */
    uint8_t step = c->step;
    for (int i = 0; i < 100; i++) nes_apu_cycle(n);
    CHECK_EQ(c->step, step);   /* linear counter 0: silent */
    nes_apu_quarter(n);
    CHECK_EQ(c->lin, 5);
    CHECK(!c->lin_reload);     /* control clear: the flag goes */
    to_step(n, 2);
    CHECK_EQ(to_step(n, 2), 9); /* t + 1 */
    for (int i = 0; i < 5; i++) nes_apu_quarter(n);
    CHECK_EQ(c->lin, 0);
    step = c->step;
    uint8_t level = nes_apu_level(n, 2);
    for (int i = 0; i < 100; i++) nes_apu_cycle(n);
    CHECK_EQ(c->step, step);   /* holds its step: no pop */
    CHECK_EQ(nes_apu_level(n, 2), level);

    wr(n, 0x4008, 0x85);       /* control set: reloads every quarter frame */
    wr(n, 0x400B, 0x08);
    nes_apu_quarter(n);
    nes_apu_quarter(n);
    CHECK_EQ(c->lin, 5);
    CHECK(c->lin_reload);

    wr(n, 0x4015, 0x00);       /* length 0: silent though the linear counter is not */
    step = c->step;
    for (int i = 0; i < 100; i++) nes_apu_cycle(n);
    CHECK_EQ(c->step, step);

    wr(n, 0x4015, 0x04);
    wr(n, 0x400A, 0x00);
    wr(n, 0x400B, 0x08);       /* period 0: ultrasonic, kept running */
    nes_apu_quarter(n);
    to_step(n, 2);
    CHECK_EQ(to_step(n, 2), 1);
    wr(n, 0x400A, 0x01);
    to_step(n, 2);
    CHECK_EQ(to_step(n, 2), 2);
    nes_destroy(n);
}

static long lfsr_period(nes_t *n) {
    nes_apu_ch_t *c = &n->apu.ch[3];
    c->lfsr = 1;
    long k = 0;
    do {
        to_step(n, 3);
        k++;
    } while (c->lfsr != 1 && k < 40000);
    return k;
}

TEST(nes_apu_noise) {
    static const uint16_t ntsc[16] = {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068};
    nes_t *n = boot();
    nes_apu_ch_t *c = &n->apu.ch[3];
    CHECK_EQ(lfsr_period(n), 32767);
    wr(n, 0x400E, 0x80);
    CHECK_EQ(lfsr_period(n), 93);

    c->lfsr = 0x0002;          /* bit 0 ^ bit 1 = 1; bit 0 ^ bit 6 = 0 */
    wr(n, 0x400E, 0x00);
    to_step(n, 3);
    CHECK_EQ(c->lfsr, 0x4001);
    c->lfsr = 0x0002;
    wr(n, 0x400E, 0x80);
    to_step(n, 3);
    CHECK_EQ(c->lfsr, 0x0001);

    for (int i = 0; i < 16; i++) {
        wr(n, 0x400E, (uint8_t)i);
        to_step(n, 3);
        CHECK_EQ(to_step(n, 3), ntsc[i]);
    }

    wr(n, 0x4015, 0x08);
    wr(n, 0x400C, 0x30 | 9);
    wr(n, 0x400F, 0x08);
    nes_apu_cycle(n);
    c->lfsr = 0x0002;
    CHECK_EQ(nes_apu_level(n, 3), 9);
    c->lfsr = 0x0001;
    CHECK_EQ(nes_apu_level(n, 3), 0);
    nes_destroy(n);
}

/* The CPU cycles after a $4017 write at which pulse 1's envelope (quarter frames) and length counter (half
 * frames) were clocked and the frame IRQ rose. */
typedef struct {
    long q[16], h[16], irq;
    int nq, nh, delay;
} fc_log_t;

/* Writes v to $4017 in a cycle of the given parity and follows the frame counter for `cycles` cycles. */
static fc_log_t follow(nes_t *n, uint8_t v, int parity, long cycles) {
    fc_log_t log = {.irq = -1};
    nes_apu_ch_t *c = &n->apu.ch[0];
    wr(n, 0x4015, 0x01);
    wr(n, 0x4000, 0x00);       /* envelope divider period 1: the volume falls once a quarter frame */
    wr(n, 0x4003, 0x08);
    while ((n->cycles + 1) % 2 != (uint64_t)parity) nes_tick(n);
    wr(n, 0x4017, v);
    uint64_t w = n->cycles;
    log.delay = w & 1 ? 3 : 4; /* written on a get (even) cycle: 4 */
    for (long k = 1; k <= cycles; k++) {
        uint8_t decay = c->env_decay, len = c->len;
        bool irq = n->cpu.irq & NES_IRQ_FRAME;
        nes_tick(n);
        if (c->env_decay != decay && log.nq < 16) log.q[log.nq++] = k;
        if (c->len != len && log.nh < 16) log.h[log.nh++] = k;
        if (!irq && (n->cpu.irq & NES_IRQ_FRAME) && log.irq < 0) log.irq = k;
    }
    return log;
}

TEST(nes_apu_frame_4step) {
    for (int parity = 0; parity < 2; parity++) {
        nes_t *n = boot();
        fc_log_t l = follow(n, 0x00, parity, 29830 + 7470);
        long d = l.delay;
        CHECK_EQ(d, parity ? 3 : 4);
        CHECK_EQ(l.nq, 5);
        CHECK_EQ(l.q[0], d + 7457);
        CHECK_EQ(l.q[1], d + 14913);
        CHECK_EQ(l.q[2], d + 22371);
        CHECK_EQ(l.q[3], d + 29829);
        CHECK_EQ(l.q[4], d + 29830 + 7457);
        CHECK_EQ(l.nh, 2);
        CHECK_EQ(l.h[0], d + 14913);
        CHECK_EQ(l.h[1], d + 29829);
        CHECK_EQ(l.irq, d + 29828);
        nes_destroy(n);
    }
}

TEST(nes_apu_frame_5step) {
    for (int parity = 0; parity < 2; parity++) {
        nes_t *n = boot();
        fc_log_t l = follow(n, 0x80, parity, 37282 + 7470);
        long d = l.delay;
        CHECK_EQ(l.nq, 6);
        CHECK_EQ(l.q[0], d); /* writing bit 7 clocks both at once */
        CHECK_EQ(l.q[1], d + 7457);
        CHECK_EQ(l.q[2], d + 14913);
        CHECK_EQ(l.q[3], d + 22371);
        CHECK_EQ(l.q[4], d + 37281);
        CHECK_EQ(l.q[5], d + 37282 + 7457);
        CHECK_EQ(l.nh, 3);
        CHECK_EQ(l.h[0], d);
        CHECK_EQ(l.h[1], d + 14913);
        CHECK_EQ(l.h[2], d + 37281);
        CHECK_EQ(l.irq, -1); /* no IRQ in 5-step mode */
        nes_destroy(n);
    }
}

TEST(nes_apu_frame_irq) {
    nes_t *n = boot();
    fc_log_t l = follow(n, 0x00, 0, 29831 + 3);
    CHECK_EQ(l.irq, l.delay + 29828);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x40, 0x40);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x40, 0); /* the read cleared it */
    CHECK_EQ(n->cpu.irq & NES_IRQ_FRAME, 0);
    nes_destroy(n);

    n = boot();
    l = follow(n, 0x00, 1, 29831 + 4);
    CHECK(n->cpu.irq & NES_IRQ_FRAME);
    wr(n, 0x4017, 0x40);     /* the inhibit bit clears it at once */
    CHECK_EQ(n->cpu.irq & NES_IRQ_FRAME, 0);
    for (long k = 0; k < 2 * 29830; k++) nes_tick(n);
    CHECK_EQ(n->cpu.irq & NES_IRQ_FRAME, 0);
    nes_destroy(n);
}

TEST(nes_apu_status_read) {
    nes_t *n = boot();
    wr(n, 0x4015, 0x0A);       /* pulse 2 and noise on */
    wr(n, 0x4003, 0x08);
    wr(n, 0x4007, 0x08);
    wr(n, 0x400B, 0x08);
    wr(n, 0x400F, 0x08);
    n->open_bus = 0xFF;
    uint8_t v = nes_bus_read(n, 0x4015);
    CHECK_EQ(v & 0xDF, 0x0A);
    CHECK_EQ(v & 0x20, 0x20);  /* bit 5: open bus */
    CHECK_EQ(n->open_bus, 0xFF); /* the read does not reach the data bus */
    nes_cpu_set_irq(n, NES_IRQ_DMC, 1);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x80, 0x80);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x80, 0x80); /* not cleared by the read */
    nes_destroy(n);
}

TEST(nes_apu_mixer) {
    nes_t *n = boot();
    CHECK(n->mix_pulse[0] == 0.0f);
    CHECK(n->mix_tnd[0] == 0.0f);
    for (int i = 1; i < 31; i++) CHECK(fabs(n->mix_pulse[i] - 95.52 / (8128.0 / i + 100)) < 1e-6);
    for (int i = 1; i < 203; i++) CHECK(fabs(n->mix_tnd[i] - 163.67 / (24329.0 / i + 100)) < 1e-6);
    /* near the exact formula */
    CHECK(fabs(n->mix_pulse[30] - 95.88 / (8128.0 / 30 + 100)) < 0.01 * n->mix_pulse[30]);
    CHECK(fabs(n->mix_tnd[45] - 159.79 / (8227.0 / 15 + 100)) < 0.05 * n->mix_tnd[45]);
    CHECK(n->mix_pulse[30] < 2 * n->mix_pulse[15] * 0.9); /* not linear */

    /* the mix: pulse 1 at 15, nothing else */
    nes_destroy(n);
    n = pulse_at_step0();
    wr(n, 0x4000, 0xF0 | 15);
    wr(n, 0x4003, 0x08);
    nes_apu_cycle(n);
    n->apu.ch[2].step = 15;    /* the triangle at 0 */
    CHECK(fabs(nes_apu_mix(n) - n->mix_pulse[15]) < 1e-6);
    nes_destroy(n);
}

/* The output filters' gain for a sine of f Hz once they have settled. */
static double gain(nes_t *n, double f) {
    nes_apu_t *a = &n->apu;
    a->hp90_in = a->hp90 = a->hp440_in = a->hp440 = a->lp = 0;
    double peak = 0, w = 2 * 3.14159265358979 * f / NES_NTSC_CPU_HZ;
    for (long k = 0; k < NES_NTSC_CPU_HZ / 4; k++) {
        float y = nes_apu_filter(a, (float)sin(w * k));
        if (k > NES_NTSC_CPU_HZ / 5 && fabs(y) > peak) peak = fabs(y);
    }
    return peak;
}

static double analog(double f) {
    double h90 = f / 90, h440 = f / 440, l = f / 14000;
    return h90 / sqrt(1 + h90 * h90) * h440 / sqrt(1 + h440 * h440) / sqrt(1 + l * l);
}

TEST(nes_apu_filters) {
    nes_t *n = boot();
    static const double freqs[] = {90, 440, 1000, 14000};
    for (int i = 0; i < 4; i++) {
        double g = gain(n, freqs[i]), want = analog(freqs[i]);
        CHECK(fabs(g - want) < 0.03 * want);
    }
    nes_apu_t *a = &n->apu;
    a->hp90_in = a->hp90 = a->hp440_in = a->hp440 = a->lp = 0;
    float y = 0;
    for (long k = 0; k < NES_NTSC_CPU_HZ; k++) y = nes_apu_filter(a, 1.0f);
    CHECK(fabs(y) < 1e-5);     /* a steady level goes to 0 */
    nes_destroy(n);
}

TEST(nes_audio_samples_per_frame) {
    nes_t *n = boot();
    int16_t *buf = malloc(NES_AUDIO_FRAMES * 2 * sizeof *buf);
    nes_run_frame(n);          /* power-on's short first frame */
    while (nes_audio_read(n, buf, NES_AUDIO_FRAMES)) {}
    long total = 0;
    bool same = true, quiet = true;
    for (int f = 0; f < 600; f++) {
        nes_run_frame(n);
        size_t got = nes_audio_read(n, buf, NES_AUDIO_FRAMES);
        total += (long)got;
        for (size_t i = 0; i < got; i++) {
            same &= buf[2 * i] == buf[2 * i + 1];
            if (f >= 500) quiet &= buf[2 * i] == 0;
        }
    }
    long want = lround(600 * 32768.0 / 60.0988);
    CHECK(labs(total - want) <= 2);
    CHECK(same);               /* the mono signal on both sides */
    CHECK(quiet);              /* silence is 0 once the filters settle */

    for (int f = 0; f < 5; f++) nes_run_frame(n); /* nobody reads: the oldest go */
    CHECK_EQ(nes_audio_read(n, buf, NES_AUDIO_FRAMES), NES_AUDIO_FRAMES);
    CHECK_EQ(nes_audio_read(n, buf, NES_AUDIO_FRAMES), 0);
    free(buf);
    nes_destroy(n);
}

TEST(nes_apu_power_on) {
    nes_t *n = boot();
    nes_apu_sync(n, &n->apu); /* (quiet cycles count the frame counter later) */
    n->apu_lag = 0;
    CHECK_EQ(n->apu.fc, n->cycles); /* the frame counter started as the reset sequence began */
    CHECK_EQ(n->apu.fc_delay, 0);
    CHECK_EQ(n->apu.ch[3].lfsr != 0, 1);
    nes_debug_press_reset(n);
    nes_apu_sync(n, &n->apu);
    n->apu_lag = 0;
    CHECK_EQ(n->apu.fc, 7);    /* again with the reset button's sequence */
    CHECK_EQ(n->cpu.irq & NES_IRQ_FRAME, 0);
    nes_destroy(n);
}

/* --- The sample channel (NESdev wiki: "APU DMC", "DMA") -------------------------------------------------------- */

/* CPU steps (JMP $8000: three reads each) until cond holds; 0 if it never does within 100,000 steps. */
#define RUN_UNTIL(n, cond)                                                                                          \
    do {                                                                                                            \
        long k_ = 0;                                                                                                \
        while (!(cond) && k_ < 100000) nestu_step(n), k_++;                                                         \
        CHECK(cond);                                                                                                \
    } while (0)

/* Ticks until the DMC's output level moves. */
static long to_level_change(nes_t *n) {
    uint8_t level = n->apu.dmc_level;
    long k = 0;
    while (n->apu.dmc_level == level && k < 100000) {
        nes_tick(n);
        k++;
    }
    return k;
}

TEST(nes_dmc_rates) {
    static const uint16_t rates[16] = {428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54};
    for (int r = 0; r < 16; r++) {
        nes_t *n = boot();
        wr(n, 0x4010, (uint8_t)r);
        wr(n, 0x4011, 127);
        wr(n, 0x4012, 0x01); /* $C040: zeros, so every bit takes the level down 2 */
        wr(n, 0x4013, 0x00); /* one byte */
        wr(n, 0x4015, 0x10);
        RUN_UNTIL(n, !n->apu.dmc_silent); /* the byte is in the shift register: 8 clocks of bits */
        to_level_change(n);
        uint8_t before = n->apu.dmc_level;
        CHECK_EQ(to_level_change(n), rates[r]);
        CHECK_EQ(n->apu.dmc_level, before - 2);
        nes_destroy(n);
    }
}

TEST(nes_dmc_irq) {
    nes_t *n = boot(); /* I is set after reset: the IRQ line is only watched */
    wr(n, 0x4010, 0x8F);
    wr(n, 0x4012, 0x01);
    wr(n, 0x4013, 0x00);
    wr(n, 0x4015, 0x10);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x10, 0x10); /* bytes left */
    CHECK_EQ(n->cpu.irq & NES_IRQ_DMC, 0);
    RUN_UNTIL(n, n->cpu.irq & NES_IRQ_DMC); /* the last byte read */
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x90, 0x80);
    CHECK_EQ(n->cpu.irq & NES_IRQ_DMC, NES_IRQ_DMC); /* a read keeps it */
    wr(n, 0x4015, 0x00);
    CHECK_EQ(n->cpu.irq & NES_IRQ_DMC, 0);

    RUN_UNTIL(n, n->apu.dmc_full == false && n->apu.dmc_dma == false);
    wr(n, 0x4015, 0x10);
    RUN_UNTIL(n, n->cpu.irq & NES_IRQ_DMC);
    wr(n, 0x4010, 0x0F); /* clearing the enable clears the flag */
    CHECK_EQ(n->cpu.irq & NES_IRQ_DMC, 0);

    wr(n, 0x4010, 0xCF); /* loop: never an IRQ */
    wr(n, 0x4015, 0x10);
    for (int i = 0; i < 3000; i++) nestu_step(n);
    CHECK_EQ(n->cpu.irq & NES_IRQ_DMC, 0);
    CHECK_EQ(nes_bus_read(n, 0x4015) & 0x10, 0x10);
    nes_destroy(n);
}

TEST(nes_dmc_loop_and_wrap) {
    nes_t *n = boot();
    wr(n, 0x4010, 0x4F); /* loop, rate 15 */
    wr(n, 0x4012, 0xFF); /* $FFC0 */
    wr(n, 0x4013, 0x04); /* 65 bytes: $FFC0-$FFFF, then $8000 */
    wr(n, 0x4015, 0x10);
    RUN_UNTIL(n, n->apu.dmc_left == 1);
    CHECK_EQ(n->apu.dmc_addr, 0x8000); /* after $FFFF */
    CHECK_EQ(n->apu.dmc_buf, 0x91);    /* the byte at $FFFF */
    RUN_UNTIL(n, n->apu.dmc_left != 1);
    CHECK_EQ(n->apu.dmc_buf, 0x4C);    /* $8000: the JMP's opcode */
    CHECK_EQ(n->apu.dmc_left, 65);     /* looped: started again */
    CHECK_EQ(n->apu.dmc_addr, 0xFFC0);
    nes_destroy(n);
}

TEST(nes_dmc_steals_cycles) {
    nes_t *n = boot(); /* JMP $8000: every cycle a read, so no halt waits for a write */
    wr(n, 0x4010, 0x0F);
    wr(n, 0x4012, 0x01);
    wr(n, 0x4013, 0x01); /* 17 bytes */
    uint64_t start = n->cycles;
    wr(n, 0x4015, 0x10);
    long steps = 0;
    while (n->apu.dmc_left || n->apu.dmc_dma) nestu_step(n), steps++;
    /* the write's cycle, 3 per JMP, the first fetch 3 (it halts on a get cycle), the 16 others 4 (on a put) */
    CHECK_EQ(n->cycles - start, 1 + 3 * steps + 3 + 16 * 4);

    /* The halted cycles repeat the CPU's read: LDA $2007 read 3 more times, then the fetch, then the real read. */
    nes_t *m = boot();
    if (!((m->cycles + 4) & 1)) nestu_exec(m, (const uint8_t[]){0x24, 0x00}, 2); /* BIT $00: 3 cycles */
    m->apu.dmc_left = 1;
    m->apu.dmc_addr = 0xC040;
    m->apu.dmc_dma = true;
    m->apu.dmc_halt_at = m->cycles + 4; /* LDA's read of $2007, on a put cycle */
    memcpy(&m->ram[0x700], (const uint8_t[]){0xAD, 0x07, 0x20}, 3); /* LDA $2007 */
    nes_debug_set_reg(m, NES_REG_PC, 0x700);
    uint16_t v = m->ppu.v;
    nestu_log_on(m);
    CHECK_EQ(nestu_step(m), 4 + 4);
    m->debug_hook = NULL;
    static const uint16_t want[8] = {0x700, 0x701, 0x702, 0x2007, 0x2007, 0x2007, 0xC040, 0x2007};
    CHECK_EQ(nestu_logged, 8);
    for (int i = 0; i < 8; i++) CHECK_EQ(nestu_log[i].addr, want[i]);
    CHECK_EQ(m->ppu.v, (uint16_t)(v + 4)); /* each read of $2007 moved the address */
    CHECK_EQ(m->apu.dmc_left, 0);
    nes_destroy(m);
    nes_destroy(n);
}

/* LDA $4016 with a fetch: the halted cycles read $4016 again, but the controller sees back-to-back reads as one, so it
 * moves one button too far in all (dma_4016_read). */
TEST(nes_dmc_4016_read) {
    nes_t *n = boot();
    nes_set_keys(n, NES_KEY_A | NES_KEY_SELECT);
    wr(n, 0x4016, 1);
    wr(n, 0x4016, 0);
    if (!((n->cycles + 4) & 1)) nestu_exec(n, (const uint8_t[]){0x24, 0x00}, 2); /* BIT $00: 3 cycles */
    n->apu.dmc_left = 1;
    n->apu.dmc_addr = 0xC040;
    n->apu.dmc_dma = true;
    n->apu.dmc_halt_at = n->cycles + 4; /* LDA's read of $4016, on a put cycle */
    CHECK_EQ(nestu_exec(n, (const uint8_t[]){0xAD, 0x16, 0x40}, 3), 4 + 4); /* LDA $4016 */
    CHECK_EQ(nes_debug_reg(n, NES_REG_A) & 1, 0); /* B, not A */
    CHECK_EQ(nes_bus_read(n, 0x4016) & 1, 1);     /* Select */
    nes_destroy(n);
}

/* A fetch waiting for the bus while the sprite DMA runs takes its get cycle; the sprite DMA loses 2 cycles (the get
 * and one to line up again), 1 when the fetch comes on its second-to-last put, 3 on its last. */
TEST(nes_dmc_during_oam_dma) {
    static const int puts[3] = {100, 254, 255}, extra[3] = {2, 1, 3};
    for (int t = 0; t < 3; t++) {
        nes_t *n = boot();
        if ((n->cycles + 4) & 1) nestu_exec(n, (const uint8_t[]){0x24, 0x00}, 2); /* BIT $00: now 513 cycles */
        uint64_t s = n->cycles;
        n->apu.dmc_left = 1;
        n->apu.dmc_addr = 0xC040;
        n->apu.dmc_dma = true;
        n->apu.dmc_halt_at = s + 7 + 2 * (uint64_t)puts[t]; /* the sprite DMA's put of byte puts[t] */
        CHECK_EQ(nestu_exec(n, (const uint8_t[]){0x8D, 0x14, 0x40}, 3), 4 + 513 + extra[t]); /* STA $4014 */
        CHECK_EQ(n->apu.dmc_left, 0);
        CHECK(!n->apu.dmc_dma);
        nes_destroy(n);
    }
}

TEST(nes_dmc_direct_load) {
    nes_t *n = boot();
    wr(n, 0x4011, 0x45);
    CHECK_EQ(n->apu.dmc_level, 0x45);
    wr(n, 0x4011, 0xFF);
    CHECK_EQ(n->apu.dmc_level, 0x7F); /* 7 bits */
    n->apu.ch[2].step = 15;           /* the triangle at 0 */
    CHECK(fabs(nes_apu_mix(n) - n->mix_tnd[127]) < 1e-6);
    for (int i = 0; i < 2000; i++) nes_tick(n); /* silent: the output unit leaves the level alone */
    CHECK_EQ(n->apu.dmc_level, 0x7F);
    nes_destroy(n);
}
