#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Task 14: the conversion from the S-DSP's 32,000 Hz to 32,768 Hz. */

TEST(snes_resample_ratio) {
    /* 60 frames: 32,768 / the frame rate x 60 stereo frames, within 2. */
    for (int tv = 0; tv < 2; tv++) {
        size_t size;
        uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
        snes_t *s = snes_create();
        snes_set_tv(s, tv ? SNES_PAL : SNES_NTSC);
        CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
        free(rom);
        int16_t buf[4096 * 2];
        snes_run_frame(s);
        while (snes_audio_read(s, buf, 4096)) {}
        size_t n = 0;
        for (int f = 0; f < 60; f++) {
            snes_run_frame(s);
            n += snes_audio_read(s, buf, 4096);
        }
        double want = 32768.0 / snes_fps(s) * 60;
        if (fabs((double)n - want) > 2) fprintf(stderr, "  tv %d: %zu frames, want %.1f\n", tv, n, want);
        CHECK(fabs((double)n - want) <= 2);
        snes_destroy(s);
    }
}

/* Converts `n` samples of a sine at f Hz (32,000 a second, amplitude a) and keeps output 1,000 to 1,000 + 4,095. */
static void tone(double f, double a, int16_t *out) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    int16_t buf[64 * 2];
    int got = 0;
    for (int i = 0; got < 1000 + 4096; i++) {
        int16_t v = (int16_t)lround(a * sin(2 * M_PI * f * i / 32000.0));
        snes_resample_push(s, v, v);
        size_t k = snes_audio_read(s, buf, 64);
        for (size_t j = 0; j < k; j++, got++)
            if (got >= 1000 && got < 1000 + 4096) out[got - 1000] = buf[j * 2];
    }
    snes_destroy(s);
}

/* Hann-windowed DFT magnitudes of 4,096 samples (bins 0-2,047). */
static void spectrum(const int16_t *x, double *mag) {
    static double c[4096], sn[4096], w[4096];
    for (int i = 0; i < 4096; i++) c[i] = cos(2 * M_PI * i / 4096), sn[i] = sin(2 * M_PI * i / 4096),
                                     w[i] = x[i] * (0.5 - 0.5 * cos(2 * M_PI * i / 4096));
    for (int k = 0; k < 2048; k++) {
        double re = 0, im = 0;
        for (int i = 0, j = 0; i < 4096; i++, j = (j + k) & 4095) re += w[i] * c[j], im -= w[i] * sn[j];
        mag[k] = sqrt(re * re + im * im);
    }
}

TEST(snes_resample_tone) {
    static int16_t y[4096];
    static double mag[2048];
    /* 1 kHz: the frequency by zero crossings within 0.5 Hz, the amplitude within 0.2 dB, nothing else above -50 dB. */
    tone(1000, 20000, y);
    int first = -1, last = -1, count = 0;
    double peak = 0;
    for (int i = 1; i < 4096; i++) {
        if (y[i - 1] < 0 && y[i] >= 0) {
            if (first < 0) first = i;
            last = i, count++;
        }
        if (abs(y[i]) > peak) peak = abs(y[i]);
    }
    double hz = (count - 1) / ((last - first) / 32768.0);
    CHECK(fabs(hz - 1000) <= 0.5);
    CHECK(fabs(20 * log10(peak / 20000)) <= 0.2);
    spectrum(y, mag);
    int k0 = (int)lround(1000 * 4096 / 32768.0);
    double top = 0, other = 0;
    for (int k = 0; k < 2048; k++) {
        if (abs(k - k0) <= 6) top = mag[k] > top ? mag[k] : top;
        else other = mag[k] > other ? mag[k] : other;
    }
    CHECK(20 * log10(other / top) < -50);
    /* 10 kHz: the amplitude within 1.5 dB. */
    tone(10000, 20000, y);
    peak = 0;
    for (int i = 0; i < 4096; i++) peak = abs(y[i]) > peak ? abs(y[i]) : peak;
    CHECK(fabs(20 * log10(peak / 20000)) <= 1.5);
}

TEST(snes_resample_integer_only) {
    /* The 128 phases' weights, worked out once from the Catmull-Rom polynomials in exact integers: the same on every
     * machine. */
    static const int want[128][4] = {
    {0, 16384, 0, 0},
    {-63, 16381, 66, 0},
    {-124, 16374, 136, -2},
    {-183, 16361, 210, -4},
    {-240, 16345, 287, -8},
    {-295, 16322, 369, -12},
    {-349, 16297, 453, -17},
    {-400, 16265, 542, -23},
    {-450, 16230, 634, -30},
    {-498, 16191, 729, -38},
    {-544, 16146, 828, -46},
    {-588, 16097, 930, -55},
    {-631, 16044, 1036, -65},
    {-672, 15988, 1144, -76},
    {-711, 15926, 1256, -87},
    {-748, 15861, 1370, -99},
    {-784, 15792, 1488, -112},
    {-818, 15719, 1608, -125},
    {-851, 15642, 1732, -139},
    {-882, 15562, 1858, -154},
    {-911, 15478, 1986, -169},
    {-939, 15390, 2117, -184},
    {-966, 15299, 2251, -200},
    {-991, 15205, 2387, -217},
    {-1014, 15106, 2526, -234},
    {-1036, 15004, 2667, -251},
    {-1057, 14900, 2810, -269},
    {-1076, 14793, 2955, -288},
    {-1094, 14681, 3103, -306},
    {-1110, 14567, 3252, -325},
    {-1125, 14450, 3404, -345},
    {-1139, 14330, 3557, -364},
    {-1152, 14208, 3712, -384},
    {-1163, 14082, 3869, -404},
    {-1174, 13955, 4027, -424},
    {-1182, 13823, 4188, -445},
    {-1190, 13691, 4349, -466},
    {-1197, 13556, 4512, -487},
    {-1202, 13417, 4677, -508},
    {-1207, 13277, 4843, -529},
    {-1210, 13134, 5010, -550},
    {-1212, 12989, 5178, -571},
    {-1213, 12842, 5348, -593},
    {-1214, 12694, 5518, -614},
    {-1213, 12542, 5690, -635},
    {-1211, 12390, 5862, -657},
    {-1208, 12235, 6035, -678},
    {-1205, 12079, 6209, -699},
    {-1200, 11920, 6384, -720},
    {-1195, 11761, 6559, -741},
    {-1188, 11599, 6735, -762},
    {-1181, 11436, 6911, -782},
    {-1173, 11272, 7088, -803},
    {-1165, 11107, 7265, -823},
    {-1155, 10939, 7443, -843},
    {-1145, 10772, 7620, -863},
    {-1134, 10602, 7798, -882},
    {-1122, 10431, 7976, -901},
    {-1110, 10260, 8154, -920},
    {-1097, 10088, 8331, -938},
    {-1084, 9915, 8509, -956},
    {-1070, 9742, 8686, -974},
    {-1055, 9567, 8863, -991},
    {-1040, 9392, 9040, -1008},
    {-1024, 9216, 9216, -1024},
    {-1008, 9040, 9392, -1040},
    {-991, 8863, 9567, -1055},
    {-974, 8687, 9741, -1070},
    {-956, 8509, 9915, -1084},
    {-938, 8331, 10088, -1097},
    {-920, 8154, 10260, -1110},
    {-901, 7975, 10432, -1122},
    {-882, 7798, 10602, -1134},
    {-863, 7621, 10771, -1145},
    {-843, 7443, 10939, -1155},
    {-823, 7266, 11106, -1165},
    {-803, 7088, 11272, -1173},
    {-782, 6911, 11436, -1181},
    {-762, 6735, 11599, -1188},
    {-741, 6560, 11760, -1195},
    {-720, 6384, 11920, -1200},
    {-699, 6210, 12078, -1205},
    {-678, 6035, 12235, -1208},
    {-657, 5863, 12389, -1211},
    {-635, 5690, 12542, -1213},
    {-614, 5519, 12693, -1214},
    {-593, 5348, 12842, -1213},
    {-571, 5178, 12989, -1212},
    {-550, 5010, 13134, -1210},
    {-529, 4843, 13277, -1207},
    {-508, 4677, 13417, -1202},
    {-487, 4513, 13555, -1197},
    {-466, 4349, 13691, -1190},
    {-445, 4187, 13824, -1182},
    {-424, 4027, 13955, -1174},
    {-404, 3868, 14083, -1163},
    {-384, 3712, 14208, -1152},
    {-364, 3556, 14331, -1139},
    {-345, 3404, 14450, -1125},
    {-325, 3252, 14567, -1110},
    {-306, 3103, 14681, -1094},
    {-288, 2956, 14792, -1076},
    {-269, 2810, 14900, -1057},
    {-251, 2666, 15005, -1036},
    {-234, 2526, 15106, -1014},
    {-217, 2388, 15204, -991},
    {-200, 2251, 15299, -966},
    {-184, 2117, 15390, -939},
    {-169, 1986, 15478, -911},
    {-154, 1858, 15562, -882},
    {-139, 1732, 15642, -851},
    {-125, 1608, 15719, -818},
    {-112, 1488, 15792, -784},
    {-99, 1370, 15861, -748},
    {-87, 1256, 15926, -711},
    {-76, 1145, 15987, -672},
    {-65, 1036, 16044, -631},
    {-55, 930, 16097, -588},
    {-46, 828, 16146, -544},
    {-38, 730, 16190, -498},
    {-30, 634, 16230, -450},
    {-23, 541, 16266, -400},
    {-17, 453, 16297, -349},
    {-12, 368, 16323, -295},
    {-8, 287, 16345, -240},
    {-4, 209, 16362, -183},
    {-2, 136, 16374, -124},
    {0, 65, 16382, -63},
    };
    for (unsigned p = 0; p < 128; p++) {
        int w[4];
        snes_resample_weights(p, w);
        for (int k = 0; k < 4; k++) CHECK_EQ(w[k], want[p][k]);
        CHECK_EQ(w[0] + w[1] + w[2] + w[3], 16384);
    }
}

TEST(snes_audio_silence_zero) {
    /* Power on: no program has played anything, so every sample is exactly 0, and they keep coming. */
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    int16_t buf[4096 * 2];
    size_t total = 0;
    for (int f = 0; f < 10; f++) {
        snes_run_frame(s);
        size_t n = snes_audio_read(s, buf, 4096);
        total += n;
        for (size_t i = 0; i < n * 2; i++) CHECK_EQ(buf[i], 0);
    }
    CHECK(total > 5000);
    snes_destroy(s);
}
