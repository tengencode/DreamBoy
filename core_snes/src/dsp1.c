/* DSP-1: the commands answered in C (spec §5.7), one behaviour for every revision (1B: 28h as fixed). No firmware.
 *
 * Sources: SNESdev wiki, "DSP-1" (the ports, the data types, the status bit, and the equations of 00h, 10h, 04h, 08h,
 * 18h, 28h, 0Ch and 1Ch); fullsnes, "SNES Cart DSP-n/ST010/ST011" (the command list 00h-2Fh, the board mappings, the
 * status register, 16-bit values low byte first, $80 in the data register after a command, 28h fixed in 1B, the
 * version numbers). The projection (02h, 0Ah, 06h, 0Eh), the attitudes (01h ...) and the 3D angle rotation (14h) are
 * worked out here from the geometry those commands are documented to compute; the Snes9x DSP team's write-up the plan
 * names was out of reach while this was written (Task 16's ruling), so their rounding is ours. Integers only, so
 * every build agrees. Tables: dsp1_tables.c (tools/gen_snes_dsp1_tables.py). Commands complete at once. */
#include <string.h>

#include "snes_internal.h"

enum { IDLE, INPUT, OUTPUT };

/* Input and output words by command (fullsnes' list); in = 0: not a command. 1Fh's 1,024 words are counted apart. */
static const struct {
    uint8_t in, out;
} io[64] = {
    [0x00] = {2, 1}, [0x20] = {2, 1}, [0x10] = {2, 2}, [0x04] = {2, 2}, [0x08] = {3, 2}, [0x18] = {4, 1},
    [0x38] = {4, 1}, [0x28] = {3, 1}, [0x0C] = {3, 2}, [0x1C] = {6, 3}, [0x01] = {4, 0}, [0x11] = {4, 0},
    [0x21] = {4, 0}, [0x0D] = {3, 3}, [0x1D] = {3, 3}, [0x2D] = {3, 3}, [0x03] = {3, 3}, [0x13] = {3, 3},
    [0x23] = {3, 3}, [0x0B] = {3, 1}, [0x1B] = {3, 1}, [0x2B] = {3, 1}, [0x14] = {6, 3}, [0x02] = {7, 4},
    [0x0A] = {1, 4}, [0x06] = {3, 3}, [0x0E] = {2, 2}, [0x0F] = {1, 1}, [0x1F] = {1, 0}, [0x2F] = {1, 1},
};
#define ROM_WORDS 1024 /* 1Fh: the data ROM, answered as zeros (nothing is copied from the chip) */
#define MAX_AZS 0x38E4 /* the zenith angle the view is held at: 80° from straight down (our own limit) */

static int16_t sat(int64_t v) {
    return v > INT16_MAX ? INT16_MAX : v < INT16_MIN ? INT16_MIN : (int16_t)v;
}

static int16_t wrap(int64_t v) {
    return (int16_t)(uint16_t)v;
}

static int64_t clamp30(int64_t v) {
    return v > (1 << 30) ? 1 << 30 : v < -(1 << 30) ? -(1 << 30) : v;
}

/* Sine of a 16-bit angle (65,536 steps a turn), Q15 with 1.0 = 32,767: the quarter table, its symmetry, and a
 * straight line between entries (rounded). */
static int16_t dsin(int a) {
    unsigned u = (uint16_t)a, i = u >> 6 & 255;
    int f = u & 63, lo, hi;
    if (u & 0x4000) lo = snes_dsp1_sine[256 - i], hi = snes_dsp1_sine[255 - i];
    else lo = snes_dsp1_sine[i], hi = snes_dsp1_sine[i + 1];
    int v = lo + (((hi - lo) * f + 32) >> 6);
    return (int16_t)(u & 0x8000 ? -v : v);
}

static int16_t dcos(int a) {
    return dsin(a + 0x4000);
}

/* 10h: 1 / (c * 2^e) as a Q15 mantissa and an exponent. The mantissa is made 0.5 <= |y| < 1, the first guess comes
 * from the table, and two Newton steps x' = 2x - y x² (in Q14) finish it, rounded at each product. */
static void inverse(int16_t c, int16_t e, int16_t *oc, int16_t *oe) {
    if (!c) { /* division by zero: the largest number (fullsnes' $7FFF, $002F) */
        *oc = 0x7FFF, *oe = 0x2F;
        return;
    }
    int32_t m = c < 0 ? -c : c, ex = e, i;
    while (m < 0x4000) m <<= 1, ex--;
    if (m == 0x8000) m = 0x4000, ex++;
    if (m == 0x4000) { /* 1 / 0.5 = 2: one, an exponent up (exactly -1.0 when negative) */
        i = c < 0 ? 0x8000 : 0x7FFF;
    } else {
        i = snes_dsp1_recip[(m - 0x4000) >> 7];
        for (int k = 0; k < 2; k++) i = 2 * i - ((((m * i + 0x4000) >> 15) * i + 0x2000) >> 14);
        if (i > 0x7FFF) i = 0x7FFF;
    }
    *oc = (int16_t)(c < 0 ? -i : i);
    *oe = wrap(1 - (int64_t)ex);
}

static uint32_t isqrt(uint64_t n) {
    uint64_t r = 0, bit = 1ull << 32;
    while (bit > n) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (n >= r + bit) n -= r + bit, r = (r >> 1) + bit;
        else r >>= 1;
    }
    return (uint32_t)r;
}

/* The pair (a, b) turned: a cos + b sin, b cos - a sin (the SNESdev wiki's 0Ch matrix); Q15 in and out, so 1Ch's
 * three turns round once. */
static void turn(int64_t *a, int64_t *b, int angle) {
    int64_t c = dcos(angle), s = dsin(angle), na = (*a * c + *b * s) >> 15;
    *b = (*b * c - *a * s) >> 15;
    *a = na;
}

/* 01h / 11h / 21h: the attitude (M / 2) Rx(ax) Ry(ay) Rz(az), rows forward, left, up; each entry rounded. */
static void attitude(int16_t *mat, int16_t m, int az, int ay, int ax) {
    int64_t cz = dcos(az), sz = dsin(az), cy = dcos(ay), sy = dsin(ay), cx = dcos(ax), sx = dsin(ax);
    int64_t r[9] = {cz * cy,
                    -sz * cy,
                    sy * 32768,
                    sz * cx + ((cz * sx * sy) >> 15),
                    cz * cx - ((sz * sx * sy) >> 15),
                    -sx * cy,
                    sz * sx - ((cz * cx * sy) >> 15),
                    cz * sx + ((sz * cx * sy) >> 15),
                    cx * cy}; /* Q30 */
    for (int i = 0; i < 9; i++) mat[i] = sat(((int64_t)(m >> 1) * r[i] + (1 << 29)) >> 30);
}

/* 02h: the view. F is the point looked at, the eye Lfe from it along N (azimuth Aas, zenith Azs from straight down),
 * the screen Les in front of the eye; the floor is z = 0. Outputs: Vof (how far the picture moves when Azs was past
 * the limit), Vva (the horizon's line, from the screen's centre), and Cx, Cy (where the centre's ray meets the
 * floor). */
static void parameter(snes_dsp1_t *d, const int16_t *in, int16_t *out) {
    int16_t les = in[4], aas = in[5], azs = in[6];
    d->sa = dsin(aas), d->ca = dcos(aas), d->sz = dsin(azs), d->cz = dcos(azs), d->les = les;
    d->n[0] = sat(-(int32_t)d->sz * d->sa >> 15), d->n[1] = sat((int32_t)d->sz * d->ca >> 15), d->n[2] = d->cz;
    for (int k = 0; k < 3; k++) {
        d->e[k] = wrap(in[k] + ((int32_t)in[3] * d->n[k] >> 15));
        d->g[k] = wrap(d->e[k] - ((int32_t)les * d->n[k] >> 15));
    }
    int azc = azs > MAX_AZS ? MAX_AZS : azs < -MAX_AZS ? -MAX_AZS : azs;
    int64_t szc = dsin(azc), czc = dcos(azc), vof = 0;
    d->szc = (int16_t)szc, d->czc = (int16_t)czc;
    if (azc != azs) { /* held at the limit: the picture moves by Les tan(over), the cosine grows by 1 / cos(over) */
        int over = azs - azc;
        over = over > 0x3000 ? 0x3000 : over < -0x3000 ? -0x3000 : over;
        vof = (int64_t)les * dsin(over) / dcos(over);
        d->czc = sat(czc * 32767 / dcos(over));
    }
    int64_t t = (int64_t)d->e[2] * szc / czc; /* the eye's height times tan(zenith) */
    out[0] = sat(vof);
    out[1] = szc ? sat(-(int64_t)les * d->czc / szc) : INT16_MIN;
    out[2] = wrap(d->e[0] + ((t * d->sa) >> 15));
    out[3] = wrap(d->e[1] - ((t * d->ca) >> 15));
}

/* 0Ah: mode 7's A, B, C, D (8.8) for screen line Vs below the centre: the floor's step per pixel along the line is
 * 256 Ez / (Vs sin + Les cos), turned by the azimuth; down the screen it is that over cos (the floor tilts away). */
static void raster(snes_dsp1_t *d, int16_t *out) {
    int64_t den = (int64_t)d->raster_vs * d->szc + (int64_t)d->les * d->czc, num = (int64_t)d->e[2] * (1 << 23);
    int64_t lam = clamp30(den ? num / den : num >= 0 ? (1 << 30) : -(1 << 30));
    int64_t lam2 = clamp30(d->czc ? lam * 32768 / d->czc : lam);
    out[0] = sat((lam * d->ca) >> 15);
    out[1] = sat((-lam2 * d->sa) >> 15);
    out[2] = sat((lam * d->sa) >> 15);
    out[3] = sat((lam2 * d->ca) >> 15);
}

/* 06h: a point's place on the screen (H right, V down, from the centre) and its scale M (8.8, 1.0 at the screen's
 * distance), seen from 02h's eye. */
static void project(const snes_dsp1_t *d, const int16_t *in, int16_t *out) {
    int64_t px = in[0] - d->g[0], py = in[1] - d->g[1], pz = in[2] - d->g[2];
    int64_t depth = (int64_t)d->les * 32768 - (px * d->n[0] + py * d->n[1] + pz * d->n[2]); /* Q15 */
    if (!depth) depth = 1;
    int64_t ph = px * d->ca + py * d->sa;                                                        /* Q15 */
    int64_t pv = (-px * d->sa + py * d->ca) * d->cz - pz * d->sz * 32768;                       /* Q30 */
    out[0] = sat(ph * d->les / depth);
    out[1] = sat(pv / depth * d->les >> 15);
    out[2] = sat((int64_t)d->les * (1 << 23) / depth);
}

/* 0Eh: the floor point (z = 0) seen at screen point (H, V). */
static void target(const snes_dsp1_t *d, const int16_t *in, int16_t *out) {
    int64_t h = in[0], v = in[1];
    int64_t dx = (int64_t)(d->g[0] - d->e[0]) * 32768 + h * d->ca - ((v * d->cz * d->sa) >> 15); /* Q15, from the eye */
    int64_t dy = (int64_t)(d->g[1] - d->e[1]) * 32768 + h * d->sa + ((v * d->cz * d->ca) >> 15);
    int64_t dz = (int64_t)(d->g[2] - d->e[2]) * 32768 - v * d->sz;
    if (!dz) dz = -1;
    out[0] = sat(d->e[0] + dx * d->e[2] / -dz);
    out[1] = sat(d->e[1] + dy * d->e[2] / -dz);
}

/* 14h: angles (Az, Ax, Ay) turned by the rates (U, F, L) about the object's own axes, object -> global being
 * Rz Rx Ry: Az += (U cos Ay - F sin Ay) / cos Ax, Ax += U sin Ay + F cos Ay, Ay += L - (that first sum) tan Ax. */
static void gyrate(const int16_t *in, int16_t *out) {
    int64_t cx = dcos(in[1]), sx = dsin(in[1]), cy = dcos(in[2]), sy = dsin(in[2]);
    int64_t num = in[3] * cy - in[4] * sy; /* Q15 */
    int64_t daz = cx ? num / cx : num >= 0 ? INT16_MAX : INT16_MIN;
    int64_t tan = cx ? num * sx / (cx * 32768) : 0;
    out[0] = wrap(in[0] + sat(daz));
    out[1] = wrap(in[1] + ((in[3] * sy + in[4] * cy) >> 15));
    out[2] = wrap(in[2] + in[5] - sat(tan));
}

/* The command with all its inputs in: work out its outputs. */
static void run(snes_dsp1_t *d) {
    int16_t in[7] = {0}, out[4] = {0};
    for (int i = 0; i < io[d->cmd].in; i++) in[i] = (int16_t)(d->in[2 * i] | d->in[2 * i + 1] << 8);
    int64_t x = in[0], y = in[1], z = in[2];
    int16_t *mat = d->mat[(d->cmd >> 4) % 3]; /* A, B, C by the high nibble */
    switch (d->cmd) {
    case 0x00: out[0] = sat(x * y >> 15); break;
    case 0x20: out[0] = sat((x * y >> 15) + 1); break;
    case 0x10: inverse(in[0], in[1], &out[0], &out[1]); break;
    case 0x04: out[0] = sat(y * dsin(in[0]) >> 15), out[1] = sat(y * dcos(in[0]) >> 15); break;
    case 0x08: {
        uint32_t r = (uint32_t)(2 * (uint64_t)(x * x + y * y + z * z)); /* the low 32 bits */
        out[0] = wrap(r), out[1] = wrap(r >> 16);
        break;
    }
    case 0x18: case 0x38: out[0] = wrap(((x * x + y * y + z * z - (int64_t)in[3] * in[3]) >> 15) + (d->cmd == 0x38)); break;
    case 0x28: out[0] = sat(isqrt((uint64_t)(x * x + y * y + z * z))); break;
    case 0x0C: case 0x1C: {
        int64_t v[3] = {in[3] * 32768, in[4] * 32768, in[5] * 32768};
        if (d->cmd == 0x0C) v[0] = y * 32768, v[1] = z * 32768;
        turn(&v[0], &v[1], in[0]);
        if (d->cmd == 0x1C) turn(&v[2], &v[0], in[1]), turn(&v[1], &v[2], in[2]);
        for (int i = 0; i < 3; i++) out[i] = sat(v[i] >> 15);
        break;
    }
    case 0x01: case 0x11: case 0x21: attitude(mat, in[0], in[1], in[2], in[3]); break;
    case 0x0D: case 0x1D: case 0x2D: case 0x0B: case 0x1B: case 0x2B:
        for (int r = 0; r < 3; r++) out[r] = sat((x * mat[r * 3] + y * mat[r * 3 + 1] + z * mat[r * 3 + 2]) >> 15);
        break;
    case 0x03: case 0x13: case 0x23:
        for (int c = 0; c < 3; c++) out[c] = sat((x * mat[c] + y * mat[3 + c] + z * mat[6 + c]) >> 15);
        break;
    case 0x14: gyrate(in, out); break;
    case 0x02: parameter(d, in, out); break;
    case 0x0A: d->raster_vs = in[0], raster(d, out); break;
    case 0x06: project(d, in, out); break;
    case 0x0E: target(d, in, out); break;
    case 0x0F: out[0] = 0; break;       /* the memory test passes */
    case 0x2F: out[0] = 0x0101; break;  /* 1B */
    }
    for (int i = 0; i < 4; i++) d->out[2 * i] = (uint8_t)out[i], d->out[2 * i + 1] = (uint8_t)((uint16_t)out[i] >> 8);
    d->out_pos = 0;
    d->out_len = d->cmd == 0x1F ? 2 * ROM_WORDS : 2 * io[d->cmd].out;
    d->phase = d->out_len ? OUTPUT : IDLE;
}

/* The status register sits where address bit 14 is set (LoROM boards), bit 12 on HiROM boards. */
static bool status(const snes_t *s, uint32_t a) {
    return a & (s->cart.map == SNES_MAP_HIROM ? 0x1000 : 0x4000);
}

uint8_t snes_dsp1_read(snes_t *s, uint32_t a) {
    snes_dsp1_t *d = &s->dsp1;
    if (status(s, a) || d->phase != OUTPUT) return 0x80; /* RQM always: the chip has answered or waits for a byte */
    uint8_t v = d->cmd == 0x1F ? 0 : d->out[d->out_pos];
    if (++d->out_pos == d->out_len) {
        if (d->cmd == 0x0A) { /* the raster goes on to the next line until a byte is written */
            int16_t out[4];
            d->raster_vs = wrap(d->raster_vs + 1);
            raster(d, out);
            for (int i = 0; i < 4; i++) d->out[2 * i] = (uint8_t)out[i], d->out[2 * i + 1] = (uint8_t)((uint16_t)out[i] >> 8);
            d->out_pos = 0;
        } else {
            d->phase = IDLE;
        }
    }
    return v;
}

void snes_dsp1_write(snes_t *s, uint32_t a, uint8_t v) {
    snes_dsp1_t *d = &s->dsp1;
    if (status(s, a)) return; /* read-only */
    if (d->phase == INPUT) {
        d->in[d->in_n++] = v;
        if (d->in_n == 2 * io[d->cmd].in) run(d);
        return;
    }
    /* A command byte, also while outputs are unread (the new command wins); one not in the list is ignored. */
    d->phase = IDLE;
    if (v >= 64 || !io[v].in) return;
    d->cmd = v, d->in_n = 0, d->phase = INPUT;
}

bool snes_dsp1_state_ok(const uint8_t *chunk) {
    snes_dsp1_t d;
    memcpy(&d, chunk, sizeof d);
    if (d.phase == IDLE) return true;
    if (d.phase > OUTPUT || d.cmd >= 64 || !io[d.cmd].in) return false;
    if (d.phase == INPUT) return d.in_n < 2 * io[d.cmd].in;
    return d.out_len == (d.cmd == 0x1F ? 2 * ROM_WORDS : 2 * io[d.cmd].out) && d.out_pos < d.out_len;
}
