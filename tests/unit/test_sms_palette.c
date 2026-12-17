/* The legacy modes' colours (core_sms/src/palette.c, written by tools/gen_sms_palette.py): the TMS9918's from TI's
 * data manual, the Master System's from Charles MacDonald's VDP notes. */
#include <stdlib.h>

#include "smstestutil.h"
#include "test.h"

extern const uint16_t sms_tms_palette[16];
extern const uint16_t sms_legacy_palette[16];

static int r5(uint16_t c) { return c & 31; }
static int g5(uint16_t c) { return c >> 5 & 31; }
static int b5(uint16_t c) { return c >> 10 & 31; }

TEST(sms_palette_fixed_points) {
    const uint16_t *p = sms_tms_palette;
    CHECK_EQ(p[0], 0x0000);
    CHECK_EQ(p[1], 0x0000);
    CHECK(r5(p[15]) >= 30 && g5(p[15]) >= 30 && b5(p[15]) >= 30); /* white within a step */
    CHECK(g5(p[2]) > r5(p[2]) && g5(p[2]) > b5(p[2]));             /* medium green */
    CHECK(b5(p[4]) > r5(p[4]) && b5(p[4]) > g5(p[4]));             /* dark blue */
    CHECK(r5(p[6]) > g5(p[6]) && r5(p[6]) > b5(p[6]));             /* dark red */
    CHECK(abs(r5(p[14]) - g5(p[14])) <= 1 && abs(g5(p[14]) - b5(p[14])) <= 1); /* grey */
    for (int i = 0; i < 16; i++) CHECK(p[i] <= 0x7FFF);
    /* every Master System legacy colour is one of the 64 mode 4 colours (2 bits a channel: 0, 10, 21, 31) */
    static const int level[4] = {0, 10, 21, 31};
    for (int i = 0; i < 16; i++) {
        bool found = false;
        for (int c = 0; c < 64; c++)
            found |= sms_legacy_palette[i] == (level[c >> 4] << 10 | level[c >> 2 & 3] << 5 | level[c & 3]);
        CHECK(found);
    }
}
