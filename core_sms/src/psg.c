/* The sound chip: the SN76489 family. SMS Power!, "SN76489": three square-wave channels and a noise channel counted at
 * the CPU clock / 16, the latch / data writes, a period of 0 (1 on Sega's chips, $400 on TI's), the noise shift
 * registers (Sega: 16 bits, taps 0 and 3, reset $8000; TI, the SG-1000: 15 bits, taps 0 and 1, reset $4000), the
 * 2 dB volume steps (15 off); the Game Gear's $06 (bit n: channel n on the right, bit n + 4 on the left). The output
 * is box-averaged to 32,768 Hz; a channel's output is its volume while its level is 1, else 0, and the sum goes through
 * a DC block (a one-pole high-pass at about 10 Hz, as the console's output capacitor) so a channel parked at a steady
 * level leaves no offset. */
#include <string.h>

#include "sms_internal.h"

/* 8191 x 10^(-step / 10): 2 dB a step (four channels at full volume fit in 32767); 15 is off. */
const int16_t sms_psg_volume[16] = {8191, 6506, 5168, 4105, 3261, 2590, 2057, 1634,
                                    1298, 1031, 819,  651,  517,  411,  326,  0};

static bool ti(const sms_t *s) {
    return s->console == SMS_CONSOLE_SG;
}

void sms_psg_reset(sms_t *s) {
    memset(&s->psg, 0, sizeof s->psg);
    for (int i = 0; i < 4; i++) s->psg.vol[i] = 15; /* off until a game sets it */
    s->psg.lfsr = ti(s) ? 0x4000 : 0x8000;
    s->psg.at = s->cycles;
    s->audio.head = s->audio.count = 0;
}

void sms_psg_shift(sms_t *s) {
    sms_psg_t *p = &s->psg;
    unsigned l = p->lfsr, fb;
    if (!(p->noise & 4)) fb = l & 1; /* periodic */
    else if (ti(s)) fb = (l ^ l >> 1) & 1;
    else fb = (l ^ l >> 3) & 1;
    p->lfsr = (uint16_t)(l >> 1 | fb << (ti(s) ? 14 : 15));
}

void sms_psg_write(sms_t *s, uint8_t v) {
    sms_psg_t *p = &s->psg;
    sms_sync(s);
    if (v & 0x80) p->latch = v >> 4 & 7;
    int ch = p->latch >> 1;
    if (p->latch & 1) {
        p->vol[ch] = v & 15; /* a data byte after a volume latch writes the low bits again */
    } else if (ch == 3) {
        p->noise = v & 7;
        p->lfsr = ti(s) ? 0x4000 : 0x8000;
    } else if (v & 0x80) {
        p->period[ch] = (uint16_t)((p->period[ch] & 0x3F0) | (v & 15));
    } else {
        p->period[ch] = (uint16_t)((p->period[ch] & 15) | (v & 0x3F) << 4);
    }
}

/* The DC block on one side: y = x - x_prev + y_prev * (1 - 1/512), y kept x 256; the decay rounds away from 0, so a
 * steady input ends at exactly 0. */
static int16_t dc_block(sms_psg_t *p, int side, int32_t x) {
    int32_t prev = p->hp_y[side];
    int32_t y = (x - p->hp_x[side]) * 256 + prev - (prev > 0 ? prev + 511 : prev < 0 ? prev - 511 : 0) / 512;
    p->hp_x[side] = x, p->hp_y[side] = y;
    y /= 256;
    return (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
}

static void push(sms_t *s, int16_t l, int16_t r) {
    unsigned at = (s->audio.head + s->audio.count) % SMS_AUDIO_BUF;
    s->audio.buf[at * 2] = l, s->audio.buf[at * 2 + 1] = r;
    if (s->audio.count < SMS_AUDIO_BUF) s->audio.count++;
    else s->audio.head = (s->audio.head + 1) % SMS_AUDIO_BUF; /* nobody reads: the oldest go */
}

/* One clock of CPU / 16. */
static void clock(sms_t *s) {
    sms_psg_t *p = &s->psg;
    for (int ch = 0; ch < 3; ch++) {
        if (p->count[ch] > 1) {
            p->count[ch]--;
            continue;
        }
        unsigned period = p->period[ch];
        p->count[ch] = (uint16_t)(period ? period : ti(s) ? 0x400 : 1);
        p->out[ch] ^= 1;
    }
    if (p->count[3] > 1) {
        p->count[3]--;
    } else {
        unsigned rate = p->noise & 3;
        unsigned period = rate == 3 ? p->period[2] : 0x10u << rate;
        p->count[3] = (uint16_t)(period ? period : ti(s) ? 0x400 : 1);
        p->toggle ^= 1;
        if (p->toggle) sms_psg_shift(s); /* the register shifts on the toggle's rising edge */
    }
    p->out[3] = p->lfsr & 1;
    uint8_t pan = s->console == SMS_CONSOLE_GG ? s->gg_stereo : 0xFF;
    for (int ch = 0; ch < 4; ch++) {
        int level = p->out[ch] ? sms_psg_volume[p->vol[ch]] : 0;
        if (pan >> (ch + 4) & 1) p->sum_l += level;
        if (pan >> ch & 1) p->sum_r += level;
    }
    p->n++;
    p->acc += SMS_AUDIO_RATE * 16u;
    if (p->acc >= sms_timings[s->run_tv].cpu_hz) {
        p->acc -= sms_timings[s->run_tv].cpu_hz;
        push(s, dc_block(p, 0, p->sum_l / (int32_t)p->n), dc_block(p, 1, p->sum_r / (int32_t)p->n));
        p->sum_l = p->sum_r = 0, p->n = 0;
    }
}

void sms_psg_run(sms_t *s) {
    sms_psg_t *p = &s->psg;
    while (s->cycles - p->at >= 16) {
        p->at += 16;
        clock(s);
    }
}

size_t sms_audio_read(sms_t *s, int16_t *out, size_t max_frames) {
    sms_psg_run(s);
    size_t n = s->audio.count < max_frames ? s->audio.count : max_frames;
    for (size_t i = 0; i < n; i++) {
        unsigned at = (s->audio.head + (unsigned)i) % SMS_AUDIO_BUF;
        out[i * 2] = s->audio.buf[at * 2], out[i * 2 + 1] = s->audio.buf[at * 2 + 1];
    }
    s->audio.head = (s->audio.head + (unsigned)n) % SMS_AUDIO_BUF;
    s->audio.count -= (unsigned)n;
    return n;
}
