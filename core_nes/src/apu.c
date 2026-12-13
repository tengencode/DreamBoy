/* The sound chip (NESdev wiki: "APU" and its pages for each part): two pulses, the triangle, the noise, the frame
 * counter and its IRQ, the non-linear mixer, the console's output filters, and the box average down to 32,768 Hz.
 * Everything runs once a CPU cycle (nes_apu_cycle from nes_tick); timers count CPU cycles, so a pulse's period is
 * (t + 1) x 2 of them. The sample channel (DMC) asks the CPU for its bytes (nes_apu_dmc_fill; cpu.c's DMA).
 * The noise and DMC periods and the frame counter's steps have an NTSC and a PAL row (nes_timing_t). */
#include <math.h>
#include <string.h>

#include "nes_internal.h"

static const uint8_t length_table[32] = {10, 254, 20, 2,  40, 4,  80, 6,  160, 8,  60, 10, 14, 12, 26, 14,
                                         12, 16,  24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};
static const uint8_t duty_table[4] = {0x80, 0xC0, 0xF0, 0x3F}; /* bit s: the output at sequencer step s */
static const uint16_t noise_table[2][16] = {
    {4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068},
    {4, 8, 14, 30, 60, 88, 118, 148, 188, 236, 354, 472, 708, 944, 1890, 3778},
};
static const uint16_t dmc_rates[2][16] = {
    {428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54},
    {398, 354, 316, 298, 276, 236, 210, 198, 176, 148, 132, 118, 98, 78, 66, 50},
};

#define TWO_PI 6.283185307179586

/* The frame counter's steps, in CPU cycles after its reset ("APU Frame Counter": twice the APU cycle, + 1 for a
 * PUT step): quarter, quarter + half, quarter, the 4-step IRQ, quarter + half + IRQ, IRQ + wrap; 5-step quarter +
 * half, wrap. */
enum { FC_Q1, FC_H1, FC_Q3, FC_IRQ, FC_H2, FC_END4, FC_H2_5, FC_END5 };
static const uint16_t fc_steps[2][8] = {
    {7457, 14913, 22371, 29828, 29829, 29830, 37281, 37282},
    {8313, 16627, 24939, 33252, 33253, 33254, 41565, 41566},
};

void nes_apu_init(nes_t *n) {
    n->mix_pulse[0] = n->mix_tnd[0] = 0;
    for (int i = 1; i < 31; i++) n->mix_pulse[i] = (float)(95.52 / (8128.0 / i + 100));
    for (int i = 1; i < 203; i++) n->mix_tnd[i] = (float)(163.67 / (24329.0 / i + 100));
}

void nes_apu_reset(nes_t *n, bool power) {
    nes_apu_t *a = &n->apu;
    if (power) {
        memset(a, 0, sizeof *a);
        a->ch[3].lfsr = 1;
        a->dmc_bits = 8;
        a->dmc_silent = true;
        a->dmc_timer = dmc_rates[n->run_timing][0] - 1;
        /* first-order filters at the CPU rate: RC / (RC + dt) for the high-passes, dt / (RC + dt) for the low-pass */
        double dt = 1.0 / nes_regions[n->run_timing].cpu_hz, rc90 = 1 / (TWO_PI * 90), rc440 = 1 / (TWO_PI * 440),
               rc14k = 1 / (TWO_PI * 14000);
        a->k90 = (float)(rc90 / (rc90 + dt));
        a->k440 = (float)(rc440 / (rc440 + dt));
        a->k14k = (float)(dt / (rc14k + dt));
    } else {
        nes_apu_write(n, 0x4015, 0x00); /* the reset button: silenced, the triangle back to its first step */
        a->ch[2].step = 0;
    }
    /* As if $4017 was written (power-on: $00; reset: the last value) 9-12 cycles before the first instruction: the
     * sequence starts as the CPU's 7-cycle reset sequence begins (09.reset_timing passes from 1 cycle before to
     * here). */
    a->fc = 0;
    a->fc_delay = 0;
    nes_cpu_set_irq(n, NES_IRQ_FRAME, 0);
    nes_apu_changed(n);
}

void nes_apu_changed(nes_t *n) {
    n->apu_dirty = true;
    n->apu_fc_next = 0;
    n->apu_quiet = n->apu_lag = 0; /* (the counters were just set: nothing to take off) */
    n->apu_inert = 0;
}

/* What a channel's timer reloads with when it runs out: pulse (t + 1) x 2 - 1 cycles, triangle t, noise its table. */
static uint16_t reload(nes_timing_t t, const nes_apu_ch_t *c, int i) {
    return (uint16_t)(i == 2 ? c->period : i == 3 ? noise_table[t][c->period] - 1 : c->period * 2 + 1);
}

static void noise_shift(nes_apu_ch_t *c) {
    uint16_t fb = (c->lfsr ^ c->lfsr >> (c->noise_mode ? 6 : 1)) & 1;
    c->lfsr = (uint16_t)(c->lfsr >> 1 | fb << 14);
}

/* k cycles of an inert channel (timers() on it k times): a pulse's sequencer steps back once per run-out, the
 * noise's shift register shifts, a held triangle keeps its step. */
static void advance(nes_timing_t t, nes_apu_ch_t *c, int i, uint32_t k) {
    if (k <= c->timer) {
        c->timer = (uint16_t)(c->timer - k);
        return;
    }
    uint32_t r = reload(t, c, i), rem = k - c->timer - 1u, runs = 1 + rem / (r + 1);
    c->timer = (uint16_t)(r - rem % (r + 1));
    if (i < 2) c->step = (uint8_t)((c->step - runs) & 7);
    else if (i == 3)
        while (runs--) noise_shift(c);
}

/* Quiet cycles (nes_apu_cycle) only count: the timers down, the frame counter up. They are taken off in one go
 * before anything else looks at those counters. */
void nes_apu_sync(const nes_t *n, nes_apu_t *a) {
    uint32_t k = n->apu_lag;
    if (!k) return;
    for (int i = 0; i < 4; i++) {
        if (n->apu_inert >> i & 1) advance(n->run_timing, &a->ch[i], i, k);
        else a->ch[i].timer = (uint16_t)(a->ch[i].timer - k);
    }
    a->dmc_timer = (uint16_t)(a->dmc_timer - k);
    a->fc = (uint16_t)(a->fc + k);
}

static void sync(nes_t *n) {
    nes_apu_sync(n, &n->apu);
    n->apu_quiet = n->apu_lag = 0;
}

void nes_apu_settle(nes_t *n) {
    sync(n);
}

/* --- The channels ---------------------------------------------------------------------------------------------- */

static int sweep_target(const nes_apu_ch_t *c, int ch) {
    int change = c->period >> (c->sweep & 7);
    if (!(c->sweep & 0x08)) return c->period + change;
    int t = c->period - change - (ch == 0); /* pulse 1 negates with ones' complement */
    return t < 0 ? 0 : t;
}

static bool muted(const nes_apu_ch_t *c, int ch) {
    return c->period < 8 || sweep_target(c, ch) > 0x7FF; /* even with the sweep off */
}

uint8_t nes_apu_level(const nes_t *n, int ch) {
    const nes_apu_ch_t *c = &n->apu.ch[ch];
    if (ch == 2) return c->step < 16 ? 15 - c->step : c->step - 16; /* holds its step when stopped: no pop */
    if (!c->len) return 0;
    if (ch == 3 ? c->lfsr & 1 : muted(c, ch) || !(duty_table[c->duty] >> c->step & 1)) return 0;
    return c->env_const ? c->env_vol : c->env_decay;
}

float nes_apu_mix(const nes_t *n) {
    int p = nes_apu_level(n, 0) + nes_apu_level(n, 1);
    return n->mix_pulse[p] + n->mix_tnd[3 * nes_apu_level(n, 2) + 2 * nes_apu_level(n, 3) + n->apu.dmc_level];
}

static void timers(nes_t *n, nes_apu_t *a, nes_timing_t t) {
    for (int i = 0; i < 4; i++) {
        nes_apu_ch_t *c = &a->ch[i];
        if (c->timer) {
            c->timer--;
            continue;
        }
        n->apu_dirty = true;
        c->timer = reload(t, c, i);
        if (i == 2) { /* the triangle: t + 1 cycles; ultrasonic periods keep running, as the chip does */
            if (c->len && c->lin) c->step = (c->step + 1) & 31;
        } else if (i == 3) {
            noise_shift(c);
        } else { /* a pulse: (t + 1) x 2 cycles, the sequencer counting down */
            c->step = (c->step - 1) & 7;
        }
    }
}

void nes_apu_quarter(nes_t *n) {
    n->apu_dirty = true;
    for (int i = 0; i < 4; i++) {
        nes_apu_ch_t *c = &n->apu.ch[i];
        if (i == 2) {
            if (c->lin_reload) c->lin = c->lin_load;
            else if (c->lin) c->lin--;
            if (!c->halt) c->lin_reload = false;
        } else if (c->env_start) {
            c->env_start = false;
            c->env_decay = 15;
            c->env_div = c->env_vol;
        } else if (c->env_div) {
            c->env_div--;
        } else {
            c->env_div = c->env_vol;
            if (c->env_decay) c->env_decay--;
            else if (c->halt) c->env_decay = 15; /* the loop flag */
        }
    }
}

void nes_apu_half(nes_t *n) {
    nes_apu_t *a = &n->apu;
    a->half_now = true;
    n->apu_dirty = true;
    for (int i = 0; i < 4; i++) {
        nes_apu_ch_t *c = &a->ch[i];
        c->len_pre = c->len;
        if (c->len && !c->halt) c->len--;
        if (i > 1) continue;
        if (!c->sweep_div && (c->sweep & 0x80) && (c->sweep & 7) && !muted(c, i))
            c->period = (uint16_t)sweep_target(c, i);
        if (!c->sweep_div || c->sweep_reload) {
            c->sweep_div = c->sweep >> 4 & 7;
            c->sweep_reload = false;
        } else {
            c->sweep_div--;
        }
    }
}

/* --- The sample channel (NESdev wiki: "APU DMC", "DMA") -------------------------------------------------------- */

/* The memory reader wants a byte when the buffer is empty and the sample is not over; the CPU halts for it at its
 * first read from cycle `at` on. */
static void dmc_want(nes_apu_t *a, uint64_t at) {
    if (a->dmc_full || !a->dmc_left || a->dmc_dma) return;
    a->dmc_dma = true;
    a->dmc_halt_at = at;
}

static void dmc_restart(nes_apu_t *a) {
    a->dmc_addr = (uint16_t)(0xC000 | a->dmc[2] << 6);
    a->dmc_left = (uint16_t)(a->dmc[3] * 16 + 1);
}

void nes_apu_dmc_fill(nes_t *n, uint8_t v) {
    nes_apu_t *a = &n->apu;
    nes_apu_run_to(n, n->cycles); /* (the DMA's own cycles ran with the old buffer) */
    n->sync_at = n->cycles + 1;    /* the next refill may ask again: look for it */
    a->dmc_dma = false;
    a->dmc_buf = v;
    a->dmc_full = true;
    a->dmc_addr = a->dmc_addr == 0xFFFF ? 0x8000 : (uint16_t)(a->dmc_addr + 1);
    if (--a->dmc_left) return;
    if (a->dmc[0] & 0x40) dmc_restart(a);
    else if (a->dmc[0] & 0x80) nes_cpu_set_irq(n, NES_IRQ_DMC, 1);
}

/* The output unit: one bit a clock, the level up or down 2 within 0-127; a new byte from the buffer every 8. */
static void dmc_clock(nes_t *n) {
    nes_apu_t *a = &n->apu;
    if (a->dmc_timer) {
        a->dmc_timer--;
        return;
    }
    a->dmc_timer = (uint16_t)(dmc_rates[n->run_timing][a->dmc[0] & 15] - 1);
    n->apu_dirty = true;
    if (!a->dmc_silent) {
        if (a->dmc_shift & 1) {
            if (a->dmc_level <= 125) a->dmc_level += 2;
        } else if (a->dmc_level >= 2) {
            a->dmc_level -= 2;
        }
    }
    a->dmc_shift >>= 1;
    if (--a->dmc_bits) return;
    a->dmc_bits = 8;
    a->dmc_silent = !a->dmc_full;
    if (!a->dmc_full) return;
    a->dmc_shift = a->dmc_buf;
    a->dmc_full = false;
    dmc_want(a, n->cycles + 1 + (n->cycles & 1)); /* a refill halts on a put (odd) cycle */
}

/* --- The frame counter ----------------------------------------------------------------------------------------- */

static void frame_counter(nes_t *n) {
    nes_apu_t *a = &n->apu;
    const uint16_t *s = fc_steps[n->run_timing];
    uint32_t t = ++a->fc;
    if (t < n->apu_fc_next && !a->fc_delay) return; /* (most cycles: no step) */
    bool four = !(a->fc_value & 0x80), irq = false;
    if (t == s[FC_Q1] || t == s[FC_Q3]) {
        nes_apu_quarter(n);
    } else if (t == s[FC_H1] || t == s[FC_H2_5]) {
        nes_apu_quarter(n);
        nes_apu_half(n);
    } else if (t == s[FC_IRQ]) {
        irq = four;
    } else if (t == s[FC_H2] && four) {
        nes_apu_quarter(n);
        nes_apu_half(n);
        irq = true;
    } else if (t == s[FC_END4] && four) {
        a->fc = 0;
        irq = true;
    } else if (t == s[FC_END5]) {
        a->fc = 0;
    }
    if (irq && !(a->fc_value & 0x40)) nes_cpu_set_irq(n, NES_IRQ_FRAME, 1);
    if (a->fc_delay && --a->fc_delay == 0) { /* the $4017 write takes effect */
        a->fc = 0;
        if (!four) {
            nes_apu_quarter(n);
            nes_apu_half(n);
        }
    }
    int i = 0;
    while (i < 7 && s[i] <= a->fc) i++;
    n->apu_fc_next = s[i]; /* (the steps are in order; past the last, END5 wraps the count anyway) */
}

/* --- Output ---------------------------------------------------------------------------------------------------- */

float nes_apu_filter(nes_apu_t *a, float x) {
    a->hp90 = a->k90 * (a->hp90 + x - a->hp90_in);
    a->hp90_in = x;
    a->hp440 = a->k440 * (a->hp440 + a->hp90 - a->hp440_in);
    a->hp440_in = a->hp90;
    a->lp += a->k14k * (a->hp440 - a->lp);
    return a->lp;
}

static void put_sample(nes_apu_t *a, int16_t v) {
    if (a->count == NES_AUDIO_FRAMES) { /* nobody is reading: the oldest goes */
        a->read = (a->read + 1) % NES_AUDIO_FRAMES;
        a->count--;
    }
    uint32_t at = (a->read + a->count) % NES_AUDIO_FRAMES;
    a->buf[at * 2] = a->buf[at * 2 + 1] = v;
    a->count++;
}

static void busy_cycle(nes_t *n);
static void sample(nes_apu_t *a, uint32_t hz);
static void quiet_output(nes_t *n, nes_apu_t *a, uint32_t k);

/* Every cycle's output: the filters, the box average, a sample when one is due. */
static inline __attribute__((always_inline)) void output(nes_t *n, nes_apu_t *a) {
    a->box += nes_apu_filter(a, n->apu_mix);
    a->box_n++;
    a->box_acc += NES_AUDIO_RATE;
    uint32_t hz = nes_regions[n->run_timing].cpu_hz;
    if (a->box_acc >= hz) sample(a, hz);
}

/* k cycles of output with the mixer's value fixed: output()'s sums term for term, the filters' state kept in
 * registers between samples (through memory, each cycle waited for its own stores). */
static void quiet_output(nes_t *n, nes_apu_t *a, uint32_t k) {
    const float x = n->apu_mix, k90 = a->k90, k440 = a->k440, k14k = a->k14k;
    const uint32_t hz = nes_regions[n->run_timing].cpu_hz;
    float hp90_in = a->hp90_in, hp90 = a->hp90, hp440_in = a->hp440_in, hp440 = a->hp440, lp = a->lp, box = a->box;
    uint32_t box_n = a->box_n, acc = a->box_acc;
    while (k--) {
        hp90 = k90 * (hp90 + x - hp90_in); /* nes_apu_filter */
        hp90_in = x;
        hp440 = k440 * (hp440 + hp90 - hp440_in);
        hp440_in = hp90;
        lp += k14k * (hp440 - lp);
        box += lp;
        box_n++;
        acc += NES_AUDIO_RATE;
        if (acc >= hz) {
            a->box = box, a->box_n = box_n, a->box_acc = acc;
            sample(a, hz);
            box = a->box, box_n = a->box_n, acc = a->box_acc;
        }
    }
    a->hp90_in = hp90_in, a->hp90 = hp90, a->hp440_in = hp440_in, a->hp440 = hp440, a->lp = lp;
    a->box = box, a->box_n = box_n, a->box_acc = acc;
}

/* (the common case kept small: the rest is out of line, so this one inlines into nes_tick) */
void nes_apu_cycle(nes_t *n) {
    nes_apu_t *a = &n->apu;
    a->half_now = false;
    if (n->apu_quiet) {
        n->apu_quiet--;
        n->apu_lag++;
    } else {
        busy_cycle(n);
    }
    output(n, a);
}

/* A batch holds no cycle the CPU could see (nes_apu_horizon): busy cycles one by one, quiet runs in one loop. */
void nes_apu_run_to(nes_t *n, uint64_t cycle) {
    nes_apu_t *a = &n->apu;
    while (n->apu_at < cycle) {
        if (!n->apu_quiet) {
            n->apu_at++;
            nes_apu_cycle(n);
            continue;
        }
        uint64_t left = cycle - n->apu_at;
        uint32_t k = left < n->apu_quiet ? (uint32_t)left : n->apu_quiet;
        n->apu_at += k;
        a->half_now = false;
        n->apu_quiet -= k;
        n->apu_lag += k;
        quiet_output(n, a, k);
    }
}

/* The first cycle after apu_at in which the CPU could see the sound chip without a register access: a frame
 * counter step (its IRQ), a $4017 write landing, or, while a sample plays, the output unit taking the next byte (the
 * memory reader's DMA request). The channels' timers change nothing the CPU sees. */
uint64_t nes_apu_horizon(const nes_t *n) {
    const nes_apu_t *a = &n->apu;
    if (a->fc_delay || !n->apu_fc_next) return n->apu_at + 1;
    uint64_t h = n->apu_at + (uint16_t)(n->apu_fc_next - (uint16_t)(a->fc + n->apu_lag));
    if (a->dmc_left && !a->dmc_dma) {
        uint16_t timer = (uint16_t)(a->dmc_timer - n->apu_lag);
        uint64_t refill = n->apu_at + timer + 1u + (a->dmc_bits - 1u) * dmc_rates[n->run_timing][a->dmc[0] & 15];
        if (refill < h) h = refill;
    }
    return h;
}

__attribute__((noinline)) static void sample(nes_apu_t *a, uint32_t hz) {
    a->box_acc -= hz;
    float v = a->box / (float)a->box_n * 32767.0f;
    put_sample(a, (int16_t)lrintf(v > 32767 ? 32767 : v < -32768 ? -32768 : v));
    a->box = 0;
    a->box_n = 0;
}

/* A cycle in which something may happen; afterwards, how many cycles nothing will (only the counters count). */
__attribute__((noinline)) static void busy_cycle(nes_t *n) {
    nes_apu_t *a = &n->apu;
    sync(n);
    frame_counter(n);
    /* A halt flag or length written in the cycle before a half-frame clock lands after it, and that clock makes a
     * non-zero counter ignore the new length (blargg's len_halt_timing / len_reload_timing). */
    if (n->apu_dirty) {
        for (int i = 0; i < 4; i++) {
            nes_apu_ch_t *c = &a->ch[i];
            c->halt = c->halt_new;
            if (c->len_new && !(a->half_now && c->len_pre)) c->len = c->len_new;
            c->len_new = 0;
        }
    }
    timers(n, a, n->run_timing);
    dmc_clock(n);
    if (n->apu_dirty) {
        n->apu_mix = nes_apu_mix(n);
        n->apu_dirty = false;
    }
    n->apu_inert = 0;
    if (a->fc_delay) return;
    uint32_t quiet = (uint32_t)(n->apu_fc_next - a->fc - 1u); /* a timer at t runs out in the cycle after t more */
    for (int i = 0; i < 4; i++) {
        const nes_apu_ch_t *c = &a->ch[i];
        /* No output change until something written or a frame counter step (both end the run): left out. */
        if (!c->len || (i < 2 && muted(c, i)) || (i == 2 && !c->lin)) n->apu_inert |= (uint8_t)(1 << i);
        else if (c->timer < quiet) quiet = c->timer;
    }
    n->apu_quiet = a->dmc_timer < quiet ? a->dmc_timer : quiet;
}

/* A save state's sound chip (its bools already checked by state.c): every value that indexes a table, shifts, or
 * counts a loop is in range; the filters hold real numbers within what sound makes; the coefficients are this
 * machine's own (they come from its TV system). */
bool nes_apu_values_ok(const nes_t *n, const nes_apu_t *a) {
    for (int i = 0; i < 4; i++) {
        const nes_apu_ch_t *c = &a->ch[i];
        if (c->duty > 3 || c->step > (i < 2 ? 7 : 31) || c->period > (i == 3 ? 15 : 0x7FF) || c->env_vol > 15 ||
            c->env_decay > 15 || c->env_div > 15) {
            return false;
        }
    }
    const float filters[] = {a->hp90_in, a->hp90, a->hp440_in, a->hp440, a->lp};
    for (size_t i = 0; i < 5; i++)
        if (!(fabsf(filters[i]) <= 16)) return false; /* (not a number fails too) */
    uint32_t hz = nes_regions[n->run_timing].cpu_hz;
    return a->k90 == n->apu.k90 && a->k440 == n->apu.k440 && a->k14k == n->apu.k14k && fabsf(a->box) <= 16 * 64 &&
           a->box_n <= hz / NES_AUDIO_RATE + 1 && a->box_acc < hz && a->dmc_level <= 127 && a->dmc_bits >= 1 &&
           a->dmc_bits <= 8 && a->fc < fc_steps[n->run_timing][FC_END5] && a->fc_delay <= 4 &&
           a->read < NES_AUDIO_FRAMES && a->count <= NES_AUDIO_FRAMES;
}

size_t nes_audio_read(nes_t *n, int16_t *out, size_t max_frames) {
    nes_apu_t *a = &n->apu;
    size_t count = a->count < max_frames ? a->count : max_frames;
    for (size_t i = 0; i < count; i++) {
        uint32_t at = (uint32_t)((a->read + i) % NES_AUDIO_FRAMES);
        out[i * 2] = a->buf[at * 2];
        out[i * 2 + 1] = a->buf[at * 2 + 1];
    }
    a->read = (uint32_t)((a->read + count) % NES_AUDIO_FRAMES);
    a->count -= (uint32_t)count;
    return count;
}

/* --- Registers ------------------------------------------------------------------------------------------------- */

uint8_t nes_apu_read(nes_t *n) {
    sync(n);
    uint8_t v = n->open_bus & 0x20;
    for (int i = 0; i < 4; i++)
        if (n->apu.ch[i].len) v |= (uint8_t)(1 << i);
    if (n->apu.dmc_left) v |= 0x10;
    if (n->cpu.irq & NES_IRQ_FRAME) v |= 0x40;
    if (n->cpu.irq & NES_IRQ_DMC) v |= 0x80;
    nes_cpu_set_irq(n, NES_IRQ_FRAME, 0);
    return v;
}


void nes_apu_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_apu_t *a = &n->apu;
    sync(n);
    n->apu_dirty = true; /* (a length or halt flag written lands in the next cycle) */
    if (addr >= 0x4010 && addr <= 0x4013) {
        a->dmc[addr & 3] = v;
        if (addr == 0x4010 && !(v & 0x80)) nes_cpu_set_irq(n, NES_IRQ_DMC, 0);
        if (addr == 0x4011) a->dmc_level = v & 0x7F;
        return;
    }
    if (addr == 0x4015) {
        for (int i = 0; i < 4; i++) {
            a->ch[i].on = v >> i & 1;
            if (!a->ch[i].on) a->ch[i].len = a->ch[i].len_new = 0;
        }
        nes_cpu_set_irq(n, NES_IRQ_DMC, 0);
        if (!(v & 0x10)) {
            a->dmc_left = 0;
            a->dmc_dma = false;
        } else {
            if (!a->dmc_left) dmc_restart(a);
            dmc_want(a, n->cycles + 3 + ((n->cycles + 3) & 1)); /* a first fetch halts on a get (even) cycle, 3-4 on */
        }
        return;
    }
    if (addr == 0x4017) {
        a->fc_value = v;
        a->fc_delay = n->cycles & 1 ? 3 : 4; /* written on a get (even) cycle it waits one more (cpu_interrupts_v2 4) */
        if (v & 0x40) nes_cpu_set_irq(n, NES_IRQ_FRAME, 0);
        return;
    }
    int ch = addr >> 2 & 3;
    nes_apu_ch_t *c = &a->ch[ch];
    switch (addr & 3) {
    case 0:
        if (ch == 2) {
            c->halt_new = v & 0x80;
            c->lin_load = v & 0x7F;
        } else {
            c->duty = v >> 6;
            c->halt_new = v & 0x20;
            c->env_const = v & 0x10;
            c->env_vol = v & 0x0F;
        }
        break;
    case 1:
        c->sweep = v;
        c->sweep_reload = true;
        break;
    case 2:
        if (ch == 3) {
            c->noise_mode = v & 0x80;
            c->period = v & 0x0F;
        } else {
            c->period = (uint16_t)((c->period & 0x700) | v);
        }
        break;
    default:
        if (ch != 3) c->period = (uint16_t)((c->period & 0xFF) | (v & 7) << 8);
        if (c->on) c->len_new = length_table[v >> 3];
        if (ch == 2) c->lin_reload = true;
        else c->env_start = true;
        if (ch < 2) c->step = 0;
        break;
    }
}
