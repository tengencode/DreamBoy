/* The SN76489 sound chip (SMS Power!, "SN76489"): the latch / data writes, the tone counters, a period of 0 on each
 * chip, the noise shift registers, the 2 dB volume steps, the Game Gear's stereo register ($06), the 32,768 Hz
 * output. */
#include <math.h>
#include <stdlib.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c, sms_tv_t tv) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs everywhere */
    sms_t *s = sms_create(c);
    sms_set_tv(s, tv);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

static void psg(sms_t *s, uint8_t v) {
    sms_debug_out(s, 0x7F, v);
}

TEST(sms_psg_latch_data) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    psg(s, 0x80 | 0x0A); /* tone 0, low 4 bits */
    psg(s, 0x3F);        /* data: the high 6 bits */
    CHECK_EQ(s->psg.period[0], 0x3FA);
    psg(s, 0xA0 | 0x05); /* tone 1 */
    psg(s, 0x01);
    CHECK_EQ(s->psg.period[1], 0x015);
    psg(s, 0x80 | 0x0C); /* tone 0's low bits again, the high ones kept */
    CHECK_EQ(s->psg.period[0], 0x3FC);
    psg(s, 0x90 | 0x03); /* volume 0 */
    CHECK_EQ(s->psg.vol[0], 3);
    psg(s, 0x07); /* a data byte after a volume latch: the low bits again */
    CHECK_EQ(s->psg.vol[0], 7);
    psg(s, 0xF0 | 0x0F); /* volume 3 (noise) */
    CHECK_EQ(s->psg.vol[3], 15);
    psg(s, 0xE0 | 0x05); /* noise: white, rate 1 */
    CHECK_EQ(s->psg.noise, 5);
    CHECK_EQ(s->psg.lfsr, 0x8000);
    sms_destroy(s);
}

/* The level of channel ch after running `cycles` CPU cycles more. */
static int level_after(sms_t *s, int ch, int cycles) {
    for (int i = 0; i < cycles / 4; i++) sms_debug_step(s);
    sms_sync(s);
    return s->psg.out[ch];
}

/* A tone of period N flips every N clocks of CPU / 16: a whole cycle is N x 32 CPU cycles. */
TEST(sms_psg_tone_period) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    psg(s, 0x80 | 0x04), psg(s, 0x00); /* period 4: flips every 64 CPU cycles */
    sms_sync(s);
    int flips = 0, last = s->psg.out[0];
    for (int t = 0; t < 64 * 40; t += 4) {
        int now = level_after(s, 0, 4);
        flips += now != last;
        last = now;
    }
    CHECK(flips >= 39 && flips <= 41);
    sms_destroy(s);
}

/* A period of 0 acts as 1 on the Sega chip (Master System, Game Gear), as $400 on the TI chip (SG-1000). */
TEST(sms_psg_period_zero) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    psg(s, 0x80), psg(s, 0x00);
    sms_sync(s);
    int flips = 0, last = s->psg.out[0];
    for (int t = 0; t < 16 * 100; t += 4) {
        int now = level_after(s, 0, 4);
        flips += now != last;
        last = now;
    }
    CHECK(flips >= 95); /* every clock */
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SG, SMS_NTSC);
    psg(s, 0x80), psg(s, 0x00);
    sms_sync(s);
    flips = 0, last = s->psg.out[0];
    for (int t = 0; t < 16 * 0x400 * 3; t += 4) {
        int now = level_after(s, 0, 4);
        flips += now != last;
        last = now;
    }
    CHECK(flips >= 2 && flips <= 4);
    sms_destroy(s);
}

/* The first 32 bits each noise shift register puts out, worked out by hand from the taps (SMS Power!, "SN76489"):
 * Sega: 16 bits, reset $8000, white feedback bit 0 ^ bit 3 into bit 15; TI: 15 bits, reset $4000, bit 0 ^ bit 1 into
 * bit 14; periodic noise feeds bit 0 back. The output is bit 0, read before each shift. */
static uint32_t noise_bits(sms_t *s, uint8_t ctrl) {
    psg(s, 0xE0 | ctrl);
    uint32_t bits = 0;
    for (int i = 0; i < 32; i++) {
        bits |= (uint32_t)(s->psg.lfsr & 1) << i;
        sms_psg_shift(s);
    }
    return bits;
}

TEST(sms_psg_noise_lfsr) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    /* Sega periodic: the one set bit walks down from bit 15 and comes round every 16 shifts */
    CHECK_EQ(noise_bits(s, 0x0), 0x80008000u);
    /* Sega white: bit 15's 1 reaches bit 3 at shift 12 and feeds a 1 back, which comes out at shift 28 */
    CHECK_EQ(noise_bits(s, 0x4), 0x90008000u);
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SG, SMS_NTSC);
    CHECK_EQ(noise_bits(s, 0x0), 0x20004000u); /* TI periodic: every 15 shifts */
    CHECK_EQ(noise_bits(s, 0x4), 0x30004000u); /* TI white: bit 0 ^ bit 1 */
    sms_destroy(s);
}

/* Noise rate 3 counts with tone 2's period; rates 0-2 with 16, 32, 64. The register shifts once every two counts. */
static int shifts_in(sms_t *s, int psg_clocks) {
    int shifts = 0;
    uint16_t last = s->psg.lfsr;
    for (int i = 0; i < psg_clocks * 4; i++) { /* 4 NOPs: 16 CPU cycles, one clock */
        sms_debug_step(s);
        sms_sync(s);
        if (s->psg.lfsr != last) shifts++, last = s->psg.lfsr;
    }
    return shifts;
}

TEST(sms_psg_noise_tone2_rate) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    psg(s, 0xC0 | 0x04), psg(s, 0x00); /* tone 2: period 4 */
    psg(s, 0xE0 | 0x07);               /* white noise at tone 2's rate: a shift every 8 clocks */
    int n = shifts_in(s, 800);
    CHECK(n >= 99 && n <= 101);
    psg(s, 0xE0 | 0x04); /* rate 0: a shift every 32 clocks */
    n = shifts_in(s, 800);
    CHECK(n >= 24 && n <= 26);
    psg(s, 0xE0 | 0x06); /* rate 2: every 128 */
    n = shifts_in(s, 1280);
    CHECK(n >= 9 && n <= 11);
    sms_destroy(s);
}

/* Each volume step is 2 dB down; 15 is off. */
TEST(sms_psg_volume_table) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    for (int v = 0; v < 14; v++) {
        double db = 20 * log10((double)sms_psg_volume[v] / sms_psg_volume[v + 1]);
        CHECK(fabs(db - 2.0) <= 0.05);
    }
    CHECK_EQ(sms_psg_volume[15], 0);
    CHECK(sms_psg_volume[0] * 4 <= 32767);
    sms_destroy(s);
}

/* A run of frames' samples: n frames, returning how many and whether left == right and all 0. */
static long run_audio(sms_t *s, int n, bool *same, bool *quiet, long *left, long *right) {
    int16_t buf[4096];
    long total = 0;
    *same = *quiet = true;
    *left = *right = 0;
    for (int f = 0; f < n; f++) {
        sms_run_frame(s);
        size_t got = sms_audio_read(s, buf, 2048);
        total += (long)got;
        for (size_t i = 0; i < got; i++) {
            *same &= buf[2 * i] == buf[2 * i + 1];
            *quiet &= buf[2 * i] == 0 && buf[2 * i + 1] == 0;
            *left += labs(buf[2 * i]), *right += labs(buf[2 * i + 1]);
        }
    }
    return total;
}

TEST(sms_audio_samples_per_frame) {
    static const struct {
        sms_tv_t tv;
        double fps;
    } tvs[] = {{SMS_NTSC, 59.9227}, {SMS_PAL, 49.7015}};
    for (int i = 0; i < 2; i++) {
        sms_t *s = plain(SMS_CONSOLE_SMS, tvs[i].tv);
        bool same, quiet;
        long l, r;
        sms_run_frame(s);
        int16_t buf[4096];
        while (sms_audio_read(s, buf, 2048)) {}
        long total = run_audio(s, 600, &same, &quiet, &l, &r);
        CHECK(labs(total - lround(600 * 32768.0 / tvs[i].fps)) <= 2);
        CHECK(quiet); /* power-on: every channel off, silence is 0 */
        for (int f = 0; f < 5; f++) sms_run_frame(s); /* nobody reads: the oldest go */
        CHECK_EQ(sms_audio_read(s, buf, 2048), 2048);
        CHECK_EQ(sms_audio_read(s, buf, 2048), 0);
        sms_destroy(s);
    }
}

TEST(sms_audio_mono_equal_sides) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    psg(s, 0x80 | 0x0F), psg(s, 0x0F); /* tone 0 */
    psg(s, 0x90);                      /* full volume */
    bool same, quiet;
    long l, r;
    run_audio(s, 10, &same, &quiet, &l, &r);
    CHECK(same);
    CHECK(!quiet);
    sms_destroy(s);
}

/* The Game Gear's $06: bit n puts channel n on the right, bit n + 4 on the left. */
TEST(gg_stereo_register) {
    sms_t *s = plain(SMS_CONSOLE_GG, SMS_NTSC);
    psg(s, 0x80 | 0x0F), psg(s, 0x0F);
    psg(s, 0x90);
    sms_debug_out(s, 0x06, 0x01); /* channel 0: right only */
    bool same, quiet;
    long l, r;
    run_audio(s, 10, &same, &quiet, &l, &r);
    CHECK_EQ(l, 0);
    CHECK(r > 0);
    sms_debug_out(s, 0x06, 0x10); /* left only (the right side's DC block settles first) */
    run_audio(s, 30, &same, &quiet, &l, &r);
    run_audio(s, 10, &same, &quiet, &l, &r);
    CHECK(l > 0);
    CHECK_EQ(r, 0);
    sms_destroy(s);
}

/* The output has no steady offset: a channel parked at period 0 (a steady half level, as sample playback uses) settles
 * to 0 within a few frames, like the hardware's output capacitor makes it (final review, 2026-12-14: a game parking
 * channels left an offset of thousands, so every pause or rewind popped). A tone still swings both ways. */
TEST(sms_audio_no_dc) {
    sms_t *s = plain(SMS_CONSOLE_SMS, SMS_NTSC);
    psg(s, 0x80), psg(s, 0x00); /* tone 0: period 0 */
    psg(s, 0x90);               /* full volume */
    int16_t buf[4096];
    for (int f = 0; f < 30; f++) sms_run_frame(s), sms_audio_read(s, buf, 2048);
    sms_run_frame(s);
    size_t n = sms_audio_read(s, buf, 2048);
    long sum = 0;
    for (size_t i = 0; i < n; i++) sum += buf[2 * i];
    CHECK(n > 500);
    CHECK(labs(sum / (long)n) < 40);
    psg(s, 0x80 | 0x0F), psg(s, 0x0F); /* a tone of period $FF */
    for (int f = 0; f < 30; f++) sms_run_frame(s), sms_audio_read(s, buf, 2048);
    sms_run_frame(s);
    n = sms_audio_read(s, buf, 2048);
    int lo = 0, hi = 0;
    sum = 0;
    for (size_t i = 0; i < n; i++) sum += buf[2 * i], lo = buf[2 * i] < lo ? buf[2 * i] : lo, hi = buf[2 * i] > hi ? buf[2 * i] : hi;
    CHECK(lo < -3000 && hi > 3000);
    CHECK(labs(sum / (long)n) < 200);
    sms_destroy(s);
}
