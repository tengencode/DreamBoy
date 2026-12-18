#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 14: the S-DSP. The SMP is not run: the tests write the DSP's registers and sound RAM directly and step the
 * DSP a sample at a time. */

static void reg(snes_t *s, uint8_t r, uint8_t v) {
    snes_dsp_write(s, r, v);
}

static void samples(snes_t *s, int n) {
    for (int i = 0; i < n; i++) s->apu.cycles += 32, snes_dsp_run(s);
}

/* A machine with the directory at $0100: sample 0 starts at $0200 and loops to `loop`; FLG = $20 (no reset, no
 * mute, echo writes off); voice 0 at pitch `pitch`, both volumes $7F, GAIN `gain`, ADSR1 `adsr1`. */
static snes_t *voice_scene(uint16_t loop, uint16_t pitch, uint8_t gain, uint8_t adsr1, uint8_t adsr2) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    uint8_t *ram = s->apu.aram;
    ram[0x100] = 0x00, ram[0x101] = 0x02, ram[0x102] = (uint8_t)loop, ram[0x103] = (uint8_t)(loop >> 8);
    reg(s, 0x5D, 0x01);
    reg(s, 0x6C, 0x20);
    reg(s, 0x00, 0x7F), reg(s, 0x01, 0x7F);
    reg(s, 0x02, (uint8_t)pitch), reg(s, 0x03, (uint8_t)(pitch >> 8));
    reg(s, 0x04, 0x00), reg(s, 0x05, adsr1), reg(s, 0x06, adsr2), reg(s, 0x07, gain);
    reg(s, 0x0C, 0x7F), reg(s, 0x1C, 0x7F);
    return s;
}

/* `n` BRR blocks at addr: each header hdr (the last one's flags last_flags), every nibble `nib`. */
static void brr_blocks(snes_t *s, uint16_t addr, int n, uint8_t hdr, uint8_t last_flags, int nib) {
    for (int b = 0; b < n; b++) {
        uint8_t *p = s->apu.aram + (uint16_t)(addr + b * 9);
        p[0] = (uint8_t)(hdr | (b == n - 1 ? last_flags : 0));
        memset(p + 1, (nib & 15) * 0x11, 8);
    }
}

TEST(snes_dsp_brr_filters) {
    /* Worked out from fullsnes's formula: sample = (nibble SHL shift) SAR 1, the filter, clamp to 16 bits, then the
     * 15-bit wrap (+4000h..+7FFFh become -4000h..-1). */
    CHECK_EQ(snes_brr_decode(7, 12, 0, 0, 0), 14336);
    CHECK_EQ(snes_brr_decode(8, 12, 0, 0, 0), -16384);
    CHECK_EQ(snes_brr_decode(1, 0, 0, 0, 0), 0);
    CHECK_EQ(snes_brr_decode(15, 0, 0, 0, 0), -1);
    CHECK_EQ(snes_brr_decode(7, 13, 0, 0, 0), 0);                /* shifts 13-15: nibble SAR 3, shift 12 */
    CHECK_EQ(snes_brr_decode(15, 15, 0, 0, 0), -2048);
    CHECK_EQ(snes_brr_decode(0, 4, 1, 1000, 0), 937);            /* 1000 + (-1000 SAR 4 = -63) */
    CHECK_EQ(snes_brr_decode(0, 4, 2, 1000, 500), 1437);         /* 2000 - 94 - 500 + 31 */
    CHECK_EQ(snes_brr_decode(0, 4, 3, 1000, 500), 1389);         /* 2000 - 204 - 500 + 93 */
    CHECK_EQ(snes_brr_decode(2, 4, 1, -1000, 0), -922);  /* 16 - 1000 + 62 */
    CHECK_EQ(snes_brr_decode(7, 12, 1, 16383, 0), -3073); /* 29,695: wraps in 15 bits */
    CHECK_EQ(snes_brr_decode(7, 12, 2, 16383, -16384), -1); /* clamped to +7FFFh, then wrapped */
    CHECK_EQ(snes_brr_decode(8, 12, 2, -16384, 16383), 0);           /* clamped to -8000h, then wrapped */
}

TEST(snes_dsp_brr_loop_end) {
    /* Two blocks, the second with end + loop; the loop address from the directory ($0209). */
    snes_t *s = voice_scene(0x0209, 0x1000, 0x7F, 0x00, 0x00);
    brr_blocks(s, 0x0200, 2, 0xB0, 0x03, 3);
    reg(s, 0x4C, 0x01);
    samples(s, 5 + 32);
    CHECK_EQ(snes_dsp_read(s, 0x7C) & 1, 0); /* 32 decoded: the end block is not done yet */
    samples(s, 1);
    CHECK_EQ(snes_dsp_read(s, 0x7C) & 1, 1);
    CHECK_EQ(s->dsp.v[0].brr, 0x0209);
    CHECK_EQ(s->dsp.v[0].mode, 0); /* still in its attack: GAIN direct */
    reg(s, 0x7C, 0xFF);           /* any write clears ENDX */
    CHECK_EQ(snes_dsp_read(s, 0x7C), 0);
    samples(s, 16);
    CHECK_EQ(snes_dsp_read(s, 0x7C) & 1, 1); /* the loop block ended again */
    snes_destroy(s);
    /* End without loop: the voice releases at once with its envelope at 0. */
    s = voice_scene(0x0200, 0x1000, 0x7F, 0x00, 0x00);
    brr_blocks(s, 0x0200, 1, 0xB0, 0x01, 3);
    reg(s, 0x4C, 0x01);
    samples(s, 5 + 10);
    CHECK(s->dsp.v[0].env > 0);
    samples(s, 7);
    CHECK_EQ(s->dsp.v[0].mode, 3);
    CHECK_EQ(s->dsp.v[0].env, 0);
    CHECK_EQ(snes_dsp_read(s, 0x7C) & 1, 1);
    snes_destroy(s);
}

TEST(snes_dsp_pitch) {
    /* Pitch $1000: one BRR sample per output sample (32,000 a second); $0800: one every other. */
    static const uint16_t pitch[2] = {0x1000, 0x0800};
    for (int k = 0; k < 2; k++) {
        snes_t *s = voice_scene(0x0200, pitch[k], 0x7F, 0x00, 0x00);
        brr_blocks(s, 0x0200, 300, 0xB0, 0, 1);
        reg(s, 0x4C, 0x01);
        samples(s, 5 + 3200);
        const snes_voice_t *v = &s->dsp.v[0];
        unsigned decoded = (v->brr - 0x0200u) / 9 * 16 + v->nib;
        CHECK_EQ(decoded, k ? 1600 : 3200);
        snes_destroy(s);
    }
}

TEST(snes_dsp_gauss) {
    /* The generated table against fullsnes's listed weights: phase i takes gauss[0FFh-i], [1FFh-i], [100h+i], [i]. */
    static const int phase[3] = {0, 128, 255};
    static const int want[3][4] = {{0x172, 0x519, 0x176, 0x000}, {0x038, 0x3C5, 0x3C9, 0x03A}, {0x000, 0x176, 0x519, 0x172}};
    for (int p = 0; p < 3; p++) {
        int i = phase[p];
        CHECK_EQ(snes_gauss[0xFF - i], want[p][0]);
        CHECK_EQ(snes_gauss[0x1FF - i], want[p][1]);
        CHECK_EQ(snes_gauss[0x100 + i], want[p][2]);
        CHECK_EQ(snes_gauss[i], want[p][3]);
    }
    /* A constant comes back as itself within |C| / 1024 + 2: the four weights sum to 7FFh-801h and each product is
     * rounded down. */
    static const int16_t cs[] = {1000, -5000, 12345, -12000, 1, -1, 0};
    for (size_t k = 0; k < sizeof cs / sizeof cs[0]; k++)
        for (unsigned i = 0; i < 256; i++) {
            int16_t h[4] = {cs[k], cs[k], cs[k], cs[k]};
            int d = snes_gauss_interp(h, i) - cs[k];
            CHECK(abs(d) <= abs(cs[k]) / 1024 + 2);
        }
}

/* Samples from the key-on's poll until the envelope's mode is `mode`. */
static int until_mode(snes_t *s, int mode, int limit) {
    int n = 0;
    while (s->dsp.v[0].mode != mode && n < limit) samples(s, 1), n++;
    return n;
}

TEST(snes_dsp_adsr) {
    /* Attack 10 (rate 21: every 20 samples, +32) to 7E0h: 63 steps. Decay 7 (rate 30: every 2) to sustain level 4
     * (boundary 500h). Sustain rate 31 (every sample) to 0. */
    snes_t *s = voice_scene(0x0200, 0x1000, 0x00, 0x80 | 7 << 4 | 10, 4 << 5 | 31);
    brr_blocks(s, 0x0200, 1, 0xB0, 0x03, 1);
    reg(s, 0x4C, 0x01);
    samples(s, 5);
    int n = until_mode(s, 1, 100000);
    CHECK(n >= 62 * 20 && n <= 63 * 20 + 1);
    CHECK_EQ(s->dsp.v[0].env, 0x7E0);
    int steps = 0;
    for (int e = 0x7E0; e > 0x500; steps++) e -= ((e - 1) >> 8) + 1;
    n = until_mode(s, 2, 100000);
    CHECK(n >= steps * 2 - 1 && n <= steps * 2 + 1);
    CHECK(s->dsp.v[0].env <= 0x500 && s->dsp.v[0].env > 0x4F0);
    int left = 0;
    for (int e = s->dsp.v[0].env; e > 0; left++) e -= ((e - 1) >> 8) + 1;
    samples(s, left);
    CHECK_EQ(s->dsp.v[0].env, 0);
    snes_destroy(s);
    /* Attack 15 (rate 31): +1,024 a sample, so two samples reach 7FFh. */
    s = voice_scene(0x0200, 0x1000, 0x00, 0x80 | 15, 7 << 5);
    brr_blocks(s, 0x0200, 1, 0xB0, 0x03, 1);
    reg(s, 0x4C, 0x01);
    samples(s, 5 + 2);
    CHECK_EQ(s->dsp.v[0].env, 0x7FF);
    snes_destroy(s);
}

TEST(snes_dsp_gain_modes) {
    snes_t *s = voice_scene(0x0200, 0x1000, 0x40, 0x00, 0x00);
    brr_blocks(s, 0x0200, 1, 0xB0, 0x03, 1);
    reg(s, 0x4C, 0x01);
    samples(s, 6);
    CHECK_EQ(s->dsp.v[0].env, 0x400); /* direct: N x 16 */
    reg(s, 0x07, 0xC0 | 31);            /* linear increase, every sample: +32 */
    samples(s, 10);
    CHECK_EQ(s->dsp.v[0].env, 0x400 + 320);
    samples(s, 100);
    CHECK_EQ(s->dsp.v[0].env, 0x7FF);   /* clipped */
    reg(s, 0x07, 0x80 | 31);            /* linear decrease */
    samples(s, 3);
    CHECK_EQ(s->dsp.v[0].env, 0x7FF - 96);
    reg(s, 0x07, 0xA0 | 31);            /* exponential decrease: -(((E - 1) SAR 8) + 1) */
    int e = s->dsp.v[0].env;
    samples(s, 1);
    CHECK_EQ(s->dsp.v[0].env, e - (((e - 1) >> 8) + 1));
    reg(s, 0x07, 0x7F >> 2);            /* direct 1Fh: 1F0h */
    samples(s, 1);
    reg(s, 0x07, 0xE0 | 31);            /* bent increase: +32 below 600h, +8 from it */
    samples(s, 1);
    CHECK_EQ(s->dsp.v[0].env, 0x1F0 + 32);
    samples(s, 100);
    int before = s->dsp.v[0].env;
    CHECK(before >= 0x600);
    samples(s, 1);
    CHECK_EQ(s->dsp.v[0].env, before + 8 > 0x7FF ? 0x7FF : before + 8);
    snes_destroy(s);
}

TEST(snes_dsp_kon_koff_timing) {
    /* KON written after an even sample waits for the next poll (every other sample); then 5 empty samples; the
     * interpolation's first nonzero output comes 2 samples after the first decoded one. */
    snes_t *s = voice_scene(0x0200, 0x1000, 0x7F, 0x00, 0x00);
    brr_blocks(s, 0x0200, 4, 0xB0, 0x03, 3);
    samples(s, 1); /* the next sample is odd: no poll */
    reg(s, 0x4C, 0x01);
    samples(s, 1);
    CHECK_EQ(s->dsp.v[0].kon_delay, 0);
    samples(s, 1); /* the poll: key on */
    CHECK_EQ(s->dsp.v[0].kon_delay, 4);
    for (int i = 0; i < 7; i++) {
        CHECK_EQ(snes_dsp_read(s, 0x09), 0);
        samples(s, 1);
    }
    CHECK(snes_dsp_read(s, 0x09) != 0);
    /* KOFF: released at the next poll, then -8 a sample. */
    while (s->dsp.sample & 1) samples(s, 1);
    reg(s, 0x5C, 0x01);
    samples(s, 1);
    CHECK_EQ(s->dsp.v[0].mode, 3);
    int e = s->dsp.v[0].env;
    samples(s, 4);
    CHECK_EQ(s->dsp.v[0].env, e - 32);
    snes_destroy(s);
}

TEST(snes_dsp_noise_lfsr) {
    snes_t *s = voice_scene(0x0200, 0x1000, 0x7F, 0x00, 0x00);
    brr_blocks(s, 0x0200, 1, 0xB0, 0x03, 0);
    reg(s, 0x3D, 0x01);
    reg(s, 0x6C, 0x20 | 31); /* noise every sample */
    /* From -4000h: Level = ((Level SHR 1) AND 3FFFh) OR ((bit 0 XOR bit 1) SHL 14). */
    uint16_t want = 0x4000;
    for (int i = 0; i < 32; i++) {
        want = (uint16_t)(((want >> 1) & 0x3FFF) | ((want ^ want >> 1) & 1) << 14);
        samples(s, 1);
        CHECK_EQ(s->dsp.noise, want);
    }
    /* A voice playing noise outputs the level (15 bits, signed) times its envelope (direct 7Fh: 7F0h). */
    reg(s, 0x4C, 0x01);
    samples(s, 9);
    int lvl = (int16_t)(uint16_t)(s->dsp.noise << 1) >> 1;
    CHECK_EQ(s->dsp.v[0].out, (lvl * 0x7F0) >> 11);
    snes_destroy(s);
}

TEST(snes_dsp_pitch_mod) {
    /* Voice 1 at $1000 with PMON: its step = ($1000 x ((voice 0's output SAR 4) + 400h)) SAR 10. */
    snes_t *s = voice_scene(0x0200, 0x1000, 0x7F, 0x00, 0x00);
    brr_blocks(s, 0x0200, 8, 0xB0, 0x03, 4);
    reg(s, 0x12, 0x00), reg(s, 0x13, 0x10), reg(s, 0x14, 0x00), reg(s, 0x17, 0x7F);
    reg(s, 0x2D, 0x02);
    reg(s, 0x4C, 0x03);
    samples(s, 20);
    int out0 = s->dsp.v[0].out;
    CHECK(out0 > 0);
    unsigned before = s->dsp.v[1].cnt;
    samples(s, 1);
    int step = (0x1000 * ((s->dsp.v[0].out >> 4) + 0x400)) >> 10;
    CHECK_EQ(s->dsp.v[1].cnt, (before + (unsigned)step) & 0xFFF);
    CHECK(step > 0x1000);
    snes_destroy(s);
}

TEST(snes_dsp_echo) {
    /* EDL = 1: 2,048 bytes, 512 stereo samples. An impulse in the buffer comes back 512 samples later, through FIR7
     * = $7F (the newest tap) and the feedback EFB. */
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    uint8_t *ram = s->apu.aram;
    reg(s, 0x6C, 0x00);
    reg(s, 0x6D, 0x40), reg(s, 0x7D, 0x01);
    reg(s, 0x7F, 0x7F);
    reg(s, 0x0D, 0x40);
    reg(s, 0x2C, 0x40), reg(s, 0x3C, 0x40);
    ram[0x4000] = 0x00, ram[0x4001] = 0x40; /* left 4000h */
    samples(s, 1);
    int fir = (0x2000 * 127) >> 6;
    CHECK_EQ(s->dsp.rs_hist[3][0], (fir * 0x40) >> 7); /* the echo in the output */
    int fb = ((fir * 0x40) >> 7) & ~1;
    CHECK_EQ(ram[0x4000] | ram[0x4001] << 8, (unsigned)fb);
    samples(s, 511);
    CHECK_EQ(s->dsp.rs_hist[3][0], 0);
    samples(s, 1); /* 512 samples on: it comes back, scaled by the feedback */
    int fir2 = ((fb >> 1) * 127) >> 6;
    CHECK_EQ(s->dsp.rs_hist[3][0], (fir2 * 0x40) >> 7);
    CHECK_EQ(ram[0x4000] | ram[0x4001] << 8, (unsigned)(((fir2 * 0x40) >> 7) & ~1));
    for (unsigned a = 0x4004; a < 0x4800; a++) CHECK_EQ(ram[a], 0); /* the rest of the buffer: echoes of silence */
    /* FLG bit 5: no more writes. */
    reg(s, 0x6C, 0x20);
    ram[0x4002] = 0x34;
    samples(s, 512);
    CHECK_EQ(ram[0x4002], 0x34);
    CHECK_EQ(ram[0x4800], 0);
    snes_destroy(s);
}

TEST(snes_dsp_mute_reset) {
    snes_t *s = voice_scene(0x0200, 0x1000, 0x7F, 0x00, 0x00);
    brr_blocks(s, 0x0200, 4, 0xB0, 0x03, 3);
    reg(s, 0x4C, 0x01);
    samples(s, 20);
    CHECK(s->dsp.rs_hist[3][0] != 0);
    reg(s, 0x6C, 0x60); /* mute */
    samples(s, 1);
    CHECK_EQ(s->dsp.rs_hist[3][0], 0);
    CHECK(s->dsp.v[0].out != 0); /* the voice still plays */
    reg(s, 0x6C, 0xA0); /* soft reset: every voice off at once */
    samples(s, 1);
    CHECK_EQ(s->dsp.v[0].env, 0);
    CHECK_EQ(s->dsp.v[0].mode, 3);
    snes_destroy(s);
}
