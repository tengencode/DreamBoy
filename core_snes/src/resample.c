/* The sound at 32,768 Hz (spec §5.1, plan 21a Task 14): the S-DSP makes 32,000 samples a second, and 32,000 /
 * 32,768 = 125 / 128 exactly, so each output sample moves 125 / 128 of an input sample on, an integer phase in 128ths.
 * Each output is a 4-point cubic Hermite (Catmull-Rom) of the four nearest inputs, its weights worked out in integers
 * (Q14), so every machine gives the same bits. */
#include "snes_internal.h"

/* The four weights at phase p (0-127, in 128ths between the second and the third input), summing to 16,384. With
 * t = p / 128 the Catmull-Rom weights are (-t^3 + 2t^2 - t) / 2, (3t^3 - 5t^2 + 2) / 2, (-3t^3 + 4t^2 + t) / 2 and
 * (t^3 - t^2) / 2; times 16,384 each is its polynomial in p over 256, rounded (the second takes what is left). */
void snes_resample_weights(unsigned p, int w[4]) {
    int q = (int)(p & 127), P = 128;
    int n0 = -q * q * q + 2 * P * q * q - P * P * q, n2 = -3 * q * q * q + 4 * P * q * q + P * P * q,
        n3 = q * q * q - P * q * q;
    w[0] = (n0 + 128) >> 8, w[2] = (n2 + 128) >> 8, w[3] = (n3 + 128) >> 8;
    w[1] = 16384 - w[0] - w[2] - w[3];
}

static void emit(snes_t *s, int16_t l, int16_t r) {
    snes_audio_t *a = &s->audio;
    unsigned at = (a->head + a->count) % SNES_AUDIO_BUF;
    a->buf[at * 2] = l, a->buf[at * 2 + 1] = r;
    if (a->count < SNES_AUDIO_BUF) a->count++;
    else a->head = (a->head + 1) % SNES_AUDIO_BUF; /* nobody reads: the oldest go */
}

void snes_resample_push(snes_t *s, int16_t l, int16_t r) {
    snes_dsp_t *d = &s->dsp;
    for (int i = 0; i < 3; i++) d->rs_hist[i][0] = d->rs_hist[i + 1][0], d->rs_hist[i][1] = d->rs_hist[i + 1][1];
    d->rs_hist[3][0] = l, d->rs_hist[3][1] = r;
    for (; d->rs_phase < 128; d->rs_phase += 125) {
        int w[4], out[2];
        snes_resample_weights(d->rs_phase, w);
        for (int c = 0; c < 2; c++) {
            int64_t y = 0;
            for (int k = 0; k < 4; k++) y += (int64_t)w[k] * d->rs_hist[k][c];
            y = (y + 8192) >> 14;
            out[c] = y < -32768 ? -32768 : y > 32767 ? 32767 : (int)y;
        }
        emit(s, (int16_t)out[0], (int16_t)out[1]);
    }
    d->rs_phase -= 128;
}

size_t snes_audio_read(snes_t *s, int16_t *out, size_t max_frames) {
    snes_audio_t *a = &s->audio;
    size_t n = a->count < max_frames ? a->count : max_frames;
    for (size_t i = 0; i < n; i++) {
        unsigned at = (a->head + (unsigned)i) % SNES_AUDIO_BUF;
        out[i * 2] = a->buf[at * 2], out[i * 2 + 1] = a->buf[at * 2 + 1];
    }
    a->head = (a->head + (unsigned)n) % SNES_AUDIO_BUF;
    a->count -= (unsigned)n;
    return n;
}
