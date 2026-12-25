#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 16: DSP-1, driven through its ports as a game drives it. Expected values come from the mathematics (each
 * test states its tolerance, spec §5.7: being equal to the chip in every last bit is not claimed). */

#define PI 3.14159265358979323846

static uint32_t dr = 0x308000; /* LoROM up to 1 MiB: DR $30:8000, SR $30:C000 */

static snes_t *dsp1_machine(void) {
    dr = 0x308000;
    return snestu_machine(SNES_MAP_LOROM, 1024, 0x03, 0x00);
}

/* One command: the byte, its input words (low byte first), then its output words. */
static void cmd(snes_t *s, uint8_t op, const int16_t *in, int n_in, int16_t *out, int n_out) {
    snes_debug_write(s, dr, op);
    for (int i = 0; i < n_in; i++) {
        snes_debug_write(s, dr, (uint8_t)in[i]);
        snes_debug_write(s, dr, (uint8_t)((uint16_t)in[i] >> 8));
    }
    for (int i = 0; i < n_out; i++) {
        uint8_t lo = snes_debug_read(s, dr);
        out[i] = (int16_t)(lo | snes_debug_read(s, dr) << 8);
    }
}

/* The chip's sine: Q15 with 1.0 = 32,767, the angle's 65,536 steps a turn. */
static double S(int a) {
    return 32767.0 * sin(2 * PI * (int16_t)a / 65536.0) / 32768.0;
}
static double C(int a) {
    return S(a + 0x4000);
}

static uint32_t rnd_state = 12345;
static int16_t rnd16(void) {
    rnd_state = rnd_state * 1103515245u + 12345u;
    return (int16_t)(rnd_state >> 8);
}

TEST(snes_dsp1_multiply) {
    snes_t *s = dsp1_machine();
    CHECK(s != NULL);
    static const int16_t fixed[][3] = {{0x4000, 0x4000, 0x2000}, {0x7FFF, 0x7FFF, 0x7FFE}, {-0x8000, 0x4000, -0x4000},
                                       {0x1234, 0, 0},           {-1, 1, -1},              {100, -0x8000, -100}};
    for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; i++) {
        int16_t r;
        cmd(s, 0x00, fixed[i], 2, &r, 1);
        CHECK_EQ((uint16_t)r, (uint16_t)fixed[i][2]);
        cmd(s, 0x20, fixed[i], 2, &r, 1);
        CHECK_EQ((uint16_t)r, (uint16_t)(fixed[i][2] + 1));
    }
    for (int i = 0; i < 2000; i++) { /* the product floored to 15 bits (SNESdev wiki, "DSP-1"); exact, tolerance ±1 */
        int16_t in[2] = {rnd16(), rnd16()}, r;
        if (in[0] == -0x8000 && in[1] == -0x8000) continue;
        cmd(s, 0x00, in, 2, &r, 1);
        long want = (long)floor((double)in[0] * in[1] / 32768.0);
        CHECK(labs(r - want) <= 1);
    }
    snes_destroy(s);
}

/* 1 / (c * 2^e) as (oc * 2^oe), both mantissas Q15: oc normalised and right within ±2. */
TEST(snes_dsp1_inverse) {
    snes_t *s = dsp1_machine();
    int16_t r[2];
    cmd(s, 0x10, (const int16_t[]){0, 5}, 2, r, 2); /* division by zero: the largest number */
    CHECK_EQ((uint16_t)r[0], 0x7FFF);
    CHECK_EQ(r[1], 0x2F);
    static const int16_t cases[][2] = {{0x4000, 0}, {-0x4000, 0}, {1, 0},       {-1, 0},     {0x7FFF, 3},
                                       {-0x8000, 0}, {0x6000, -4}, {0x0123, 10}, {-0x5555, 2}, {0x4001, 0}};
    for (int i = 0; i < 400; i++) {
        int16_t in[2];
        if (i < 10) in[0] = cases[i][0], in[1] = cases[i][1];
        else in[0] = rnd16(), in[1] = (int16_t)(rnd16() % 20);
        if (!in[0]) continue;
        cmd(s, 0x10, in, 2, r, 2);
        double x = in[0] / 32768.0 * ldexp(1, in[1]), want = ldexp(1 / x, -r[1]) * 32768;
        CHECK(fabs(r[0] - want) <= 2);
        CHECK(abs(r[0]) >= 0x4000);
    }
    snes_destroy(s);
}

/* Triangle: R sin(A), R cos(A); within ±1 of the floored Q15 product. */
TEST(snes_dsp1_triangle) {
    snes_t *s = dsp1_machine();
    for (int i = 0; i < 1000; i++) {
        static const int16_t angles[] = {0, 0x2000, 0x4000, -0x8000, -0x4000, 0x1000, 0x7FFF};
        int16_t in[2] = {i < 7 ? angles[i] : rnd16(), i < 7 ? 0x7FFF : rnd16()}, r[2];
        cmd(s, 0x04, in, 2, r, 2);
        CHECK(fabs(r[0] - floor(in[1] * S(in[0]))) <= 1);
        CHECK(fabs(r[1] - floor(in[1] * C(in[0]))) <= 1);
    }
    snes_destroy(s);
}

TEST(snes_dsp1_radius_range_distance) {
    snes_t *s = dsp1_machine();
    int16_t r[2];
    cmd(s, 0x08, (const int16_t[]){3, 4, 12}, 3, r, 2); /* 2 (x² + y² + z²), low word first */
    CHECK_EQ((uint16_t)r[0], 338);
    CHECK_EQ(r[1], 0);
    cmd(s, 0x08, (const int16_t[]){30000, -30000, 30000}, 3, r, 2); /* 5.4e9 keeps its low 32 bits */
    uint32_t big = (uint32_t)(2ull * 3 * 900000000ull);
    CHECK_EQ((uint16_t)r[0], (uint16_t)big);
    CHECK_EQ((uint16_t)r[1], (uint16_t)(big >> 16));
    cmd(s, 0x18, (const int16_t[]){3, 4, 12, 13}, 4, r, 1); /* (x² + y² + z² - r²) >> 15 */
    CHECK_EQ(r[0], 0);
    cmd(s, 0x18, (const int16_t[]){20000, 20000, 0, 0}, 4, r, 1);
    CHECK_EQ(r[0], 24414);
    cmd(s, 0x38, (const int16_t[]){20000, 20000, 0, 0}, 4, r, 1);
    CHECK_EQ(r[0], 24415);
    cmd(s, 0x18, (const int16_t[]){0, 0, 0, 1000}, 4, r, 1);
    CHECK_EQ(r[0], -31); /* -1,000,000 / 32,768 floored */
    cmd(s, 0x28, (const int16_t[]){3, 4, 12}, 3, r, 1); /* the length; 28h as fixed in 1B */
    CHECK_EQ(r[0], 13);
    cmd(s, 0x28, (const int16_t[]){-30000, 0, 0}, 3, r, 1);
    CHECK_EQ(r[0], 30000);
    cmd(s, 0x28, (const int16_t[]){20000, 20000, 20000}, 3, r, 1); /* 34,641 does not fit: the largest */
    CHECK_EQ(r[0], 0x7FFF);
    for (int i = 0; i < 500; i++) {
        int16_t in[3] = {(int16_t)(rnd16() / 2), (int16_t)(rnd16() / 2), (int16_t)(rnd16() / 2)};
        cmd(s, 0x28, in, 3, r, 1);
        double want = sqrt((double)in[0] * in[0] + (double)in[1] * in[1] + (double)in[2] * in[2]);
        CHECK(fabs(r[0] - want) <= 1);
    }
    snes_destroy(s);
}

/* Rotate 0Ch: (x, y) times [cos -sin; sin cos] (SNESdev wiki), ±1. Polar 1Ch: about Z by its first angle, then Y,
 * then X, each the same pattern on the pairs (x, y), (z, x), (y, z); ±2. */
TEST(snes_dsp1_rotate_polar) {
    snes_t *s = dsp1_machine();
    int16_t r[3];
    cmd(s, 0x0C, (const int16_t[]){0x4000, 1000, 0}, 3, r, 2);
    CHECK(abs(r[0]) <= 1 && abs(r[1] + 1000) <= 1);
    for (int i = 0; i < 300; i++) {
        int16_t in[3] = {rnd16(), (int16_t)(rnd16() / 2), (int16_t)(rnd16() / 2)};
        cmd(s, 0x0C, in, 3, r, 2);
        CHECK(fabs(r[0] - (in[1] * C(in[0]) + in[2] * S(in[0]))) <= 1.5);
        CHECK(fabs(r[1] - (in[2] * C(in[0]) - in[1] * S(in[0]))) <= 1.5);
    }
    for (int i = 0; i < 300; i++) {
        int16_t in[6] = {rnd16(), rnd16(), rnd16(), (int16_t)(rnd16() / 4), (int16_t)(rnd16() / 4), (int16_t)(rnd16() / 4)};
        cmd(s, 0x1C, in, 6, r, 3);
        double x = in[3], y = in[4], z = in[5], t;
        t = x * C(in[0]) + y * S(in[0]), y = y * C(in[0]) - x * S(in[0]), x = t;
        t = z * C(in[1]) + x * S(in[1]), x = x * C(in[1]) - z * S(in[1]), z = t;
        t = y * C(in[2]) + z * S(in[2]), z = z * C(in[2]) - y * S(in[2]), y = t;
        CHECK(fabs(r[0] - x) <= 2 && fabs(r[1] - y) <= 2 && fabs(r[2] - z) <= 2);
    }
    snes_destroy(s);
}

/* The attitude matrix (M / 2) Rx(ax) Ry(ay) Rz(az): global -> object is the matrix times the vector, object ->
 * global its transpose, the inner product its first row. */
static void attitude(int16_t m, int16_t az, int16_t ay, int16_t ax, double out[9]) {
    double cz = C(az), sz = S(az), cy = C(ay), sy = S(ay), cx = C(ax), sx = S(ax), k = (m >> 1) / 32768.0;
    double r[9] = {cz * cy,           -sz * cy,          sy,      sz * cx + cz * sx * sy, cz * cx - sz * sx * sy,
                   -sx * cy,          sz * sx - cz * cx * sy, cz * sx + sz * cx * sy, cx * cy};
    for (int i = 0; i < 9; i++) out[i] = r[i] * k;
}

TEST(snes_dsp1_attitude_and_transforms) {
    snes_t *s = dsp1_machine();
    static const uint8_t set[3] = {0x01, 0x11, 0x21}, obj[3] = {0x0D, 0x1D, 0x2D}, glob[3] = {0x03, 0x13, 0x23},
                         dot[3] = {0x0B, 0x1B, 0x2B};
    for (int round = 0; round < 40; round++) {
        int16_t att[3][4];
        double m[3][9];
        for (int k = 0; k < 3; k++) { /* three different attitudes, each kept apart */
            att[k][0] = (int16_t)(0x4000 + (rnd16() & 0x3FFF)), att[k][1] = rnd16(), att[k][2] = rnd16(), att[k][3] = rnd16();
            cmd(s, set[k], att[k], 4, NULL, 0);
            attitude(att[k][0], att[k][1], att[k][2], att[k][3], m[k]);
        }
        for (int k = 0; k < 3; k++) {
            int16_t v[3] = {(int16_t)(rnd16() / 4), (int16_t)(rnd16() / 4), (int16_t)(rnd16() / 4)}, o[3], g[3], d;
            cmd(s, obj[k], v, 3, o, 3);
            for (int r = 0; r < 3; r++)
                CHECK(fabs(o[r] - (m[k][r * 3] * v[0] + m[k][r * 3 + 1] * v[1] + m[k][r * 3 + 2] * v[2])) <= 2);
            cmd(s, dot[k], v, 3, &d, 1);
            CHECK(fabs(d - (m[k][0] * v[0] + m[k][1] * v[1] + m[k][2] * v[2])) <= 2);
            cmd(s, glob[k], o, 3, g, 3); /* back to global: the input times (M / 2)² (rotations cancel), ±2 */
            double k2 = (att[k][0] >> 1) / 32768.0;
            for (int r = 0; r < 3; r++) CHECK(fabs(g[r] - v[r] * k2 * k2) <= 2);
        }
    }
    /* 3D angle rotation 14h: (Az, Ax, Ay) turned by body rates (U, F, L) with object -> global Rz Rx Ry:
     * Az += (U cos Ay - F sin Ay) / cos Ax, Ax += U sin Ay + F cos Ay, Ay += L - (that first sum) tan Ax; ±2. */
    for (int i = 0; i < 300; i++) {
        int16_t in[6] = {rnd16(), (int16_t)(rnd16() / 3), rnd16(), (int16_t)(rnd16() / 64), (int16_t)(rnd16() / 64),
                         (int16_t)(rnd16() / 64)}, r[3];
        cmd(s, 0x14, in, 6, r, 3);
        double num = in[3] * C(in[2]) - in[4] * S(in[2]);
        double az = in[0] + num / C(in[1]), ax = in[1] + in[3] * S(in[2]) + in[4] * C(in[2]);
        double ay = in[2] + in[5] - num * S(in[1]) / C(in[1]);
        CHECK(abs((int16_t)(r[0] - (int16_t)lround(az))) <= 2);
        CHECK(abs((int16_t)(r[1] - (int16_t)lround(ax))) <= 2);
        CHECK(abs((int16_t)(r[2] - (int16_t)lround(ay))) <= 2);
    }
    snes_destroy(s);
}

/* The projection, raster, object projection and screen point, against the perspective worked out here in doubles. */
typedef struct {
    double ex, ey, ez, gx, gy, gz, nx, ny, nz, les, sa, ca, sz, cz;
} view_t;

static view_t view_of(const int16_t p[7]) {
    view_t v;
    v.sa = S(p[5]), v.ca = C(p[5]), v.sz = S(p[6]), v.cz = C(p[6]), v.les = p[4];
    /* The chip keeps N in Q15 and the eye and the screen's centre in whole units, each product floored. */
    v.nx = floor(-v.sz * v.sa * 32768) / 32768, v.ny = floor(v.sz * v.ca * 32768) / 32768, v.nz = v.cz;
    v.ex = p[0] + floor(p[3] * v.nx), v.ey = p[1] + floor(p[3] * v.ny), v.ez = p[2] + floor(p[3] * v.nz);
    v.gx = v.ex - floor(v.les * v.nx), v.gy = v.ey - floor(v.les * v.ny), v.gz = v.ez - floor(v.les * v.nz);
    return v;
}

TEST(snes_dsp1_projection_raster) {
    snes_t *s = dsp1_machine();
    static const int16_t params[][7] = {
        {0, 0, 0, 1000, 256, 0, 0x3000},        /* the floor ahead, 67.5° from straight down */
        {500, -300, 0, 800, 200, 0x1000, 0x2800}, /* turned 22.5° */
        {-2000, 1500, 40, 1200, 300, -0x5000, 0x1800},
    };
    for (size_t k = 0; k < sizeof params / sizeof params[0]; k++) {
        const int16_t *p = params[k];
        view_t v = view_of(p);
        int16_t r[4];
        cmd(s, 0x02, p, 7, r, 4); /* Vof, Vva, Cx, Cy */
        double t = v.ez * v.sz / v.cz;
        CHECK_EQ(r[0], 0); /* no clipping at these angles */
        CHECK(fabs(r[1] - (-v.les * v.cz / v.sz)) <= 2);
        CHECK(fabs(r[2] - (v.ex + t * v.sa)) <= 2);
        CHECK(fabs(r[3] - (v.ey - t * v.ca)) <= 2);
        /* Raster: for screen line Vs below the centre, the ground's pixel step 256 Ez / (Vs sin + Les cos) (8.8)
         * along the screen's x, and that over cos along its y. Three lines, then the continuation. */
        static const int16_t lines[3] = {-40, 0, 60};
        for (int i = 0; i < 3; i++) {
            cmd(s, 0x0A, &lines[i], 1, r, 4);
            double lam = 256 * v.ez / (lines[i] * v.sz + v.les * v.cz), lam2 = lam / v.cz;
            double want[4] = {lam * v.ca, -lam2 * v.sa, lam * v.sa, lam2 * v.ca};
            for (int j = 0; j < 4; j++) CHECK(fabs(r[j] - want[j]) <= 2 + fabs(want[j]) / 1000);
            int16_t next[4], again[4], vs1 = (int16_t)(lines[i] + 1);
            for (int j = 0; j < 4; j++) {
                uint8_t lo = snes_debug_read(s, dr);
                next[j] = (int16_t)(lo | snes_debug_read(s, dr) << 8);
            }
            cmd(s, 0x0A, &vs1, 1, again, 4);
            CHECK(memcmp(next, again, sizeof next) == 0);
        }
        /* Object projection 06h of ground points, then the screen point 0Eh back to the ground. */
        for (int i = 0; i < 20; i++) {
            int16_t pt[3] = {(int16_t)(rnd16() % 400), (int16_t)(rnd16() % 400), 0}, hvm[3], xy[2];
            int16_t c2[4];
            cmd(s, 0x02, p, 7, c2, 4);
            pt[0] = (int16_t)(pt[0] + c2[2]), pt[1] = (int16_t)(pt[1] + c2[3]);
            cmd(s, 0x06, pt, 3, hvm, 3);
            double px = pt[0] - v.gx, py = pt[1] - v.gy, pz = pt[2] - v.gz;
            double depth = v.les - (px * v.nx + py * v.ny + pz * v.nz), k2 = v.les / depth;
            double h = (px * v.ca + py * v.sa) * k2;
            double vv = (px * -v.cz * v.sa + py * v.cz * v.ca + pz * -v.sz) * k2;
            CHECK(fabs(hvm[0] - h) <= 2);
            CHECK(fabs(hvm[1] - vv) <= 2);
            CHECK(fabs(hvm[2] - 256 * k2) <= 2);
            cmd(s, 0x0E, hvm, 2, xy, 2);
            double sx = v.gx + hvm[0] * v.ca + hvm[1] * -v.cz * v.sa, sy = v.gy + hvm[0] * v.sa + hvm[1] * v.cz * v.ca;
            double sz = v.gz + hvm[1] * -v.sz, tt = v.ez / (v.ez - sz);
            CHECK(fabs(xy[0] - (v.ex + (sx - v.ex) * tt)) <= 2);
            CHECK(fabs(xy[1] - (v.ey + (sy - v.ey) * tt)) <= 2);
        }
    }
    /* Past the limit (about 80° from straight down): the view is held at the limit and Vof says how far the
     * picture moves; still a picture (no zero divisions), the horizon above the centre. */
    int16_t r[4];
    cmd(s, 0x02, (const int16_t[]){0, 0, 0, 1000, 256, 0, 0x3F00}, 7, r, 4);
    CHECK(r[0] > 0);
    CHECK(r[1] < 0);
    snes_destroy(s);
}

TEST(snes_dsp1_handshake) {
    snes_t *s = dsp1_machine();
    CHECK_EQ(snes_debug_read(s, 0x30C000) & 0x80, 0x80); /* RQM: waiting for a command */
    CHECK_EQ(snes_debug_read(s, dr), 0x80);
    int16_t r;
    cmd(s, 0x2F, (const int16_t[]){0}, 1, &r, 1); /* the version: 1B */
    CHECK_EQ(r, 0x0101);
    CHECK_EQ(snes_debug_read(s, dr), 0x80); /* after the last output */
    CHECK_EQ(snes_debug_read(s, 0x30C000) & 0x80, 0x80);
    cmd(s, 0x0F, (const int16_t[]){0}, 1, &r, 1); /* the memory test passes */
    CHECK_EQ(r, 0);
    /* An unknown command is ignored; the next command works. */
    snes_debug_write(s, dr, 0x40);
    CHECK_EQ(snes_debug_read(s, dr), 0x80);
    cmd(s, 0x00, (const int16_t[]){0x4000, 0x4000}, 2, &r, 1);
    CHECK_EQ(r, 0x2000);
    /* A command written while another's outputs are unread starts the new one. */
    snes_debug_write(s, dr, 0x00);
    snes_debug_write(s, dr, 0x00), snes_debug_write(s, dr, 0x40), snes_debug_write(s, dr, 0x00), snes_debug_write(s, dr, 0x40);
    cmd(s, 0x00, (const int16_t[]){0x2000, 0x4000}, 2, &r, 1);
    CHECK_EQ(r, 0x1000);
    /* The data ROM transfer: 1,024 words of zeros, then $80. */
    snes_debug_write(s, dr, 0x1F), snes_debug_write(s, dr, 0), snes_debug_write(s, dr, 0);
    int nonzero = 0;
    for (int i = 0; i < 2048; i++) nonzero += snes_debug_read(s, dr) != 0;
    CHECK_EQ(nonzero, 0);
    CHECK_EQ(snes_debug_read(s, dr), 0x80);
    /* An attitude takes four words and answers nothing: the next read is $80. */
    cmd(s, 0x01, (const int16_t[]){0x7FFF, 0, 0, 0}, 4, NULL, 0);
    CHECK_EQ(snes_debug_read(s, dr), 0x80);
    snes_destroy(s);
}

/* The version command through one address; a check that something else answers there. */
static int16_t version_at(snes_t *s, uint32_t at) {
    snes_debug_write(s, at, 0x2F), snes_debug_write(s, at, 0), snes_debug_write(s, at, 0);
    uint8_t lo = snes_debug_read(s, at);
    return (int16_t)(lo | snes_debug_read(s, at) << 8);
}

TEST(snes_dsp1_ports_by_board) {
    static const struct {
        snes_map_t map;
        size_t kib;
        uint8_t chip, ram;
        uint32_t yes[4], sr[2], no[3];
    } boards[] = {
        {SNES_MAP_LOROM, 1024, 0x03, 0, {0x308000, 0x3FBFFF, 0xB08000, 0xBF9000}, {0x30C000, 0xBFFFFF},
         {0x208000, 0x608000, 0x2F8000}},
        {SNES_MAP_LOROM, 1024, 0x05, 3, {0x208000, 0x3FBFFF, 0xA08000, 0xAFA000}, {0x20C000, 0xBFFFFF},
         {0x608000, 0x1F8000, 0x400000}},
        {SNES_MAP_LOROM, 2048, 0x05, 3, {0x600000, 0x6F3FFF, 0xE00000, 0xEF2000}, {0x604000, 0xEF7FFF},
         {0x308000, 0x700000, 0x5F0000}},
        {SNES_MAP_HIROM, 1024, 0x05, 1, {0x006000, 0x1F6FFF, 0x806000, 0x9F6800}, {0x007000, 0x9F7FFF},
         {0x206000, 0x400000, 0x308000}},
    };
    for (size_t b = 0; b < sizeof boards / sizeof boards[0]; b++) {
        snes_t *s = snestu_machine(boards[b].map, boards[b].kib, boards[b].chip, boards[b].ram);
        CHECK(s != NULL);
        if (!s) continue;
        for (int i = 0; i < 4; i++) CHECK_EQ(version_at(s, boards[b].yes[i]), 0x0101);
        for (int i = 0; i < 2; i++) CHECK_EQ(snes_debug_read(s, boards[b].sr[i]) & 0x80, 0x80);
        for (int i = 0; i < 3; i++) { /* ROM, RAM or nothing there: reads what a plain cartridge would */
            uint32_t at = boards[b].no[i];
            CHECK_EQ(snes_debug_read(s, at), snes_debug_peek(s, at));
            snes_debug_write(s, at, 0x2F);
            CHECK_EQ(snes_debug_read(s, boards[b].yes[0]), 0x80); /* the chip saw nothing */
        }
        snes_destroy(s);
    }
    /* A plain cartridge has nothing at those places. */
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 1024, 0x00, 0);
    snes_debug_write(s, 0x308000, 0x2F);
    CHECK_EQ(snes_debug_read(s, 0x308000), snes_debug_peek(s, 0x308000));
    snes_destroy(s);
}

static int has_tag(const uint8_t *p, size_t n, const char *tag) {
    for (size_t i = 0; i + 4 <= n; i++)
        if (!memcmp(p + i, tag, 4)) return 1;
    return 0;
}

TEST(snes_dsp1_state) {
    snes_t *a = dsp1_machine(), *b = dsp1_machine();
    cmd(a, 0x02, (const int16_t[]){0, 0, 0, 1000, 256, 0x0800, 0x3000}, 7, (int16_t[4]){0}, 4);
    cmd(a, 0x01, (const int16_t[]){0x7FFF, 0x1000, 0x2000, 0x3000}, 4, NULL, 0);
    snes_debug_write(a, dr, 0x0A), snes_debug_write(a, dr, 0xF0), snes_debug_write(a, dr, 0xFF); /* Vs = -16 */
    for (int i = 0; i < 13; i++) snes_debug_read(a, dr); /* in the middle of the second line's third word */
    size_t n = snes_state_size(a);
    uint8_t *st = malloc(n);
    CHECK_EQ(snes_state_save(a, st, n), n);
    CHECK(has_tag(st, n, "DSP1"));
    CHECK_EQ(snes_state_load(b, st, n), SNES_OK);
    for (int i = 0; i < 64; i++) CHECK_EQ(snes_debug_read(b, dr), snes_debug_read(a, dr));
    int16_t ra[3], rb[3];
    cmd(a, 0x0D, (const int16_t[]){100, 200, 300}, 3, ra, 3);
    cmd(b, 0x0D, (const int16_t[]){100, 200, 300}, 3, rb, 3);
    CHECK(memcmp(ra, rb, sizeof ra) == 0);
    /* A command state no chip can be in is refused. */
    uint8_t *bad = malloc(n);
    memcpy(bad, st, n);
    size_t at = 0;
    for (size_t i = 0; i + 4 <= n; i++)
        if (!memcmp(bad + i, "DSP1", 4)) at = i + 12;
    memset(bad + at, 0xFF, 8); /* the command, its phase and its counters at their largest */
    CHECK_EQ(snes_state_load(b, bad, n), SNES_ERR_STATE);
    free(bad);
    free(st);
    /* A plain cartridge's state has no DSP1 chunk. */
    snes_t *p = snestu_machine(SNES_MAP_LOROM, 1024, 0x00, 0);
    n = snes_state_size(p);
    st = malloc(n);
    snes_state_save(p, st, n);
    CHECK(!has_tag(st, n, "DSP1"));
    free(st);
    snes_destroy(p);
    snes_destroy(a);
    snes_destroy(b);
}
