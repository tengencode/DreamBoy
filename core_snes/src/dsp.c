/* The S-DSP, a sample at a time (32,000 a second, one per 32 SMP cycles), run in batches up to the SMP's clock.
 * Sources: nocash's fullsnes, "SNES APU DSP BRR Samples", "SNES APU DSP BRR Pitch" (pitch, pitch modulation, the
 * 4-point Gaussian interpolation and its order of 16-bit overflow), "SNES APU DSP ADSR/Gain Envelope" (the rate
 * table, the steps), "SNES APU DSP Control Registers" (KON / KOFF polled every other sample, the 5 empty samples, FLG,
 * ENDX, the noise generator), "SNES APU DSP Echo Registers" (the buffer, the FIR filter and its overflow, feedback);
 * the SNESdev wiki, "S-DSP", "BRR samples", "DSP envelopes" (the counter and its offsets). */
#include <string.h>

#include "snes_internal.h"

enum { ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

/* The registers (a voice's at $x0-$x9, x = 0-7). */
enum { V_VOLL, V_VOLR, V_PITCHL, V_PITCHH, V_SRCN, V_ADSR1, V_ADSR2, V_GAIN, V_ENVX, V_OUTX };
enum { R_MVOLL = 0x0C, R_MVOLR = 0x1C, R_EVOLL = 0x2C, R_EVOLR = 0x3C, R_KON = 0x4C, R_KOFF = 0x5C, R_FLG = 0x6C,
       R_ENDX = 0x7C, R_EFB = 0x0D, R_PMON = 0x2D, R_NON = 0x3D, R_EON = 0x4D, R_DIR = 0x5D, R_ESA = 0x6D,
       R_EDL = 0x7D };

/* The rate table: a rate's period in samples (0: never), and when in the shared counter it fires. */
static const uint16_t period[32] = {0,   2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
                                    64,  48,   40,   32,   24,   20,  16,  12,  10,  8,   6,   5,   4,   3,   2,  1};

static inline int clamp16(int v) {
    return v < -0x8000 ? -0x8000 : v > 0x7FFF ? 0x7FFF : v;
}

/* Whether rate r fires on this sample: the counter counts down from $77FF, each period offset by 0 (2^n), 1,040
 * (3 x 2^n) or 536 (5 x 2^n). */
static bool fires(const snes_dsp_t *d, unsigned r) {
    unsigned p = period[r & 31];
    if (!p) return false;
    unsigned off = p % 5 == 0 ? 536 : p % 3 == 0 ? 1040 : 0;
    return (d->counter + off) % p == 0;
}

int snes_brr_decode(int nibble, int shift, int filter, int old, int older) {
    int n = ((nibble & 15) ^ 8) - 8;
    int s = shift <= 12 ? (n * (1 << shift)) >> 1 : ((n >> 3) * (1 << 12)) >> 1; /* 13-15: as 12 with nibble SAR 3 */
    switch (filter & 3) {
    case 1: s += old + ((-old) >> 4); break;
    case 2: s += old * 2 + ((-old * 3) >> 5) - older + (older >> 4); break;
    case 3: s += old * 2 + ((-old * 13) >> 6) - older + ((older * 3) >> 4); break;
    default: break;
    }
    s = clamp16(s);
    return (int16_t)(uint16_t)(s * 2) >> 1; /* 15 bits: +4000h..+7FFFh wrap to -4000h..-1 */
}

int snes_gauss_interp(const int16_t h[4], unsigned i) {
    i &= 0xFF;
    int out = (snes_gauss[0xFF - i] * h[0]) >> 10;
    out += (snes_gauss[0x1FF - i] * h[1]) >> 10;
    out = (int16_t)(uint16_t)(out + ((snes_gauss[0x100 + i] * h[2]) >> 10)); /* no overflow handling: it wraps */
    out = clamp16(out + ((snes_gauss[i] * h[3]) >> 10));                    /* the last one saturates */
    return out >> 1;
}

static uint16_t dir_word(const snes_t *s, unsigned srcn, unsigned which) {
    unsigned a = (unsigned)s->dsp.reg[R_DIR] * 0x100 + srcn * 4 + which * 2;
    return (uint16_t)(s->apu.aram[a & 0xFFFF] | s->apu.aram[(a + 1) & 0xFFFF] << 8);
}

/* The voice's next BRR sample into its history (oldest first). */
static void brr_next(snes_t *s, int x) {
    snes_voice_t *v = &s->dsp.v[x];
    if (v->nib == 16) { /* the block is done */
        if (v->hdr & 1) { /* the end: ENDX, the loop address; without the loop bit, release at once and silent */
            s->dsp.reg[R_ENDX] |= (uint8_t)(1 << x);
            v->brr = dir_word(s, s->dsp.reg[x << 4 | V_SRCN], 1);
            if (!(v->hdr & 2)) v->mode = ENV_RELEASE, v->env = 0;
        } else {
            v->brr = (uint16_t)(v->brr + 9);
        }
        v->hdr = s->apu.aram[v->brr];
        v->nib = 0;
    }
    uint8_t b = s->apu.aram[(uint16_t)(v->brr + 1 + v->nib / 2)];
    int n = v->nib & 1 ? b & 15 : b >> 4;
    v->nib++;
    int16_t smp = (int16_t)snes_brr_decode(n, v->hdr >> 4, v->hdr >> 2 & 3, v->hist[3], v->hist[2]);
    memmove(v->hist, v->hist + 1, 3 * sizeof v->hist[0]);
    v->hist[3] = smp;
}

static void key_on(snes_t *s, int x) {
    snes_voice_t *v = &s->dsp.v[x];
    v->brr = dir_word(s, s->dsp.reg[x << 4 | V_SRCN], 0);
    v->hdr = s->apu.aram[v->brr];
    v->nib = 0, v->cnt = 0, v->env = 0, v->mode = ENV_ATTACK, v->kon_delay = 5;
    memset(v->hist, 0, sizeof v->hist);
    s->dsp.reg[R_ENDX] &= (uint8_t)~(1 << x);
}

static void envelope(snes_dsp_t *d, snes_voice_t *v, const uint8_t *r) {
    int env = v->env;
    if (v->mode == ENV_RELEASE) {
        env -= 8;
    } else if (r[V_ADSR1] & 0x80) { /* ADSR */
        int sl = r[V_ADSR2] >> 5;
        if (v->mode == ENV_ATTACK) {
            unsigned rate = (r[V_ADSR1] & 15u) * 2 + 1;
            if (fires(d, rate)) env += rate == 31 ? 1024 : 32;
            if (env > 0x7FF) env = 0x7FF;
            if (env >= 0x7E0) v->mode = ENV_DECAY;
        } else if (v->mode == ENV_DECAY) {
            if (fires(d, (r[V_ADSR1] >> 4 & 7u) * 2 + 16)) env -= ((env - 1) >> 8) + 1;
            if (env <= (sl + 1) * 0x100) v->mode = ENV_SUSTAIN;
        } else if (fires(d, r[V_ADSR2] & 31u)) {
            env -= ((env - 1) >> 8) + 1;
        }
    } else { /* GAIN */
        uint8_t g = r[V_GAIN];
        if (!(g & 0x80)) env = (g & 0x7F) << 4; /* direct */
        else if (fires(d, g & 31u)) {
            switch (g >> 5 & 3) {
            case 0: env -= 32; break;                         /* linear decrease */
            case 1: env -= ((env - 1) >> 8) + 1; break;       /* exponential decrease */
            case 2: env += 32; break;                         /* linear increase */
            default: env += env < 0x600 ? 32 : 8; break;      /* bent increase */
            }
        }
    }
    v->env = (uint16_t)(env < 0 ? 0 : env > 0x7FF ? 0x7FF : env);
}

/* One sample: every voice, the mix, the echo; the stereo pair goes to the converter. */
static void sample(snes_t *s) {
    snes_dsp_t *d = &s->dsp;
    uint8_t *R = d->reg;
    d->counter = d->counter ? d->counter - 1 : 0x77FF;
    if (!(d->sample++ & 1)) { /* KON and KOFF are polled every other sample */
        for (int x = 0; x < 8; x++) {
            if ((R[R_KOFF] >> x & 1) || (R[R_FLG] & 0x80)) d->v[x].mode = ENV_RELEASE;
            if (d->kon_new >> x & 1) key_on(s, x);
        }
        d->kon_new = 0;
    }
    if (R[R_FLG] & 0x80) /* soft reset: every voice off at once (polled every sample) */
        for (int x = 0; x < 8; x++) d->v[x].mode = ENV_RELEASE, d->v[x].env = 0;
    if (fires(d, R[R_FLG] & 31u)) /* the 15-bit noise generator */
        d->noise = (uint16_t)(((d->noise >> 1) & 0x3FFF) | ((d->noise ^ d->noise >> 1) & 1) << 14);
    int main_l = 0, main_r = 0, echo_l = 0, echo_r = 0, prev = 0;
    for (int x = 0; x < 8; x++) {
        snes_voice_t *v = &d->v[x];
        uint8_t *r = R + (x << 4);
        int out = 0;
        if (v->kon_delay) {
            v->kon_delay--;
        } else {
            int smp = (R[R_NON] >> x & 1) ? (int16_t)(uint16_t)(d->noise << 1) >> 1 : snes_gauss_interp(v->hist, v->cnt >> 4);
            out = (smp * v->env) >> 11;
            envelope(d, v, r);
            int step = (r[V_PITCHL] | r[V_PITCHH] << 8) & 0x3FFF;
            if (x && (R[R_PMON] >> x & 1)) step = (step * ((prev >> 4) + 0x400)) >> 10;
            unsigned c = v->cnt + (unsigned)step;
            for (; c >= 0x1000; c -= 0x1000) brr_next(s, x);
            v->cnt = (uint16_t)c;
        }
        prev = v->out = (int16_t)out;
        r[V_ENVX] = (uint8_t)(v->env >> 4);
        r[V_OUTX] = (uint8_t)(out >> 7);
        main_l = clamp16(main_l + ((out * (int8_t)r[V_VOLL]) >> 6));
        main_r = clamp16(main_r + ((out * (int8_t)r[V_VOLR]) >> 6));
        if (R[R_EON] >> x & 1) {
            echo_l = clamp16(echo_l + ((out * (int8_t)r[V_VOLL]) >> 6));
            echo_r = clamp16(echo_r + ((out * (int8_t)r[V_VOLR]) >> 6));
        }
    }
    /* Echo: the buffer's oldest pair in, through the 8-tap filter (FIR0 on the oldest, FIR7 on the newest: the first
     * seven sums wrap at 16 bits, the last saturates), out to the mix and back with the feedback. */
    if (!d->echo_pos) d->echo_len = (uint16_t)((R[R_EDL] & 15) ? (R[R_EDL] & 15) * 2048 : 4);
    unsigned a = (unsigned)R[R_ESA] * 0x100 + d->echo_pos;
    uint8_t *ram = s->apu.aram;
    d->echo_slot = (d->echo_slot + 1) & 7;
    d->echo_hist[d->echo_slot][0] = (int16_t)(ram[a & 0xFFFF] | ram[(a + 1) & 0xFFFF] << 8) >> 1;
    d->echo_hist[d->echo_slot][1] = (int16_t)(ram[(a + 2) & 0xFFFF] | ram[(a + 3) & 0xFFFF] << 8) >> 1;
    int fir[2];
    for (int c = 0; c < 2; c++) {
        int sum = 0;
        for (int k = 0; k < 7; k++)
            sum = (int16_t)(uint16_t)(sum + ((d->echo_hist[(d->echo_slot + 1 + k) & 7][c] * (int8_t)R[k << 4 | 0x0F]) >> 6));
        fir[c] = clamp16(sum + ((d->echo_hist[d->echo_slot][c] * (int8_t)R[0x7F]) >> 6));
    }
    int out_l = clamp16(((main_l * (int8_t)R[R_MVOLL]) >> 7) + ((fir[0] * (int8_t)R[R_EVOLL]) >> 7));
    int out_r = clamp16(((main_r * (int8_t)R[R_MVOLR]) >> 7) + ((fir[1] * (int8_t)R[R_EVOLR]) >> 7));
    if (!(R[R_FLG] & 0x20)) {
        int fl = clamp16(echo_l + ((fir[0] * (int8_t)R[R_EFB]) >> 7)) & ~1;
        int fr = clamp16(echo_r + ((fir[1] * (int8_t)R[R_EFB]) >> 7)) & ~1;
        ram[a & 0xFFFF] = (uint8_t)fl, ram[(a + 1) & 0xFFFF] = (uint8_t)(fl >> 8);
        ram[(a + 2) & 0xFFFF] = (uint8_t)fr, ram[(a + 3) & 0xFFFF] = (uint8_t)(fr >> 8);
    }
    d->echo_pos = (uint16_t)(d->echo_pos + 4);
    if (d->echo_pos >= d->echo_len) d->echo_pos = 0;
    if (R[R_FLG] & 0x40) out_l = out_r = 0; /* mute */
    snes_resample_push(s, (int16_t)out_l, (int16_t)out_r);
}

void snes_dsp_reset(snes_t *s) {
    snes_dsp_t *d = &s->dsp;
    memset(d, 0, sizeof *d);
    d->reg[R_FLG] = 0xE0; /* soft reset, mute, echo writes off */
    d->noise = 0x4000;    /* -4000h */
}

void snes_dsp_run(snes_t *s) {
    snes_dsp_t *d = &s->dsp;
    while (s->apu.cycles - d->done >= 32) {
        d->done += 32;
        sample(s);
    }
}

uint8_t snes_dsp_read(snes_t *s, uint8_t addr) {
    snes_dsp_run(s);
    return s->dsp.reg[addr & 0x7F];
}

void snes_dsp_write(snes_t *s, uint8_t addr, uint8_t v) {
    if (addr >= 0x80) return; /* $80-$FF: read-only mirrors */
    snes_dsp_run(s);
    if (addr == R_KON) s->dsp.kon_new |= v;
    s->dsp.reg[addr] = addr == R_ENDX ? 0 : v; /* any write clears ENDX */
}
