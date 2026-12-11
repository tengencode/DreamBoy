/* Our own NES palette (core_nes/src/palette.c, written by tools/gen_nes_palette.py from the NTSC signal): the fixed
 * points and the hues the NESdev wiki's "PPU palettes" page shows. BGR555: red in bits 0-4, green 5-9, blue 10-14. */
#include "nestestutil.h"
#include "test.h"

static int r5(uint16_t c) {
    return c & 31;
}
static int g5(uint16_t c) {
    return c >> 5 & 31;
}
static int b5(uint16_t c) {
    return c >> 10 & 31;
}

static int near(int a, int b) {
    return a - b <= 1 && b - a <= 1;
}

TEST(nes_palette_fixed_points) {
    /* Blacks: $0F / $1D (the black level), $1E / $3F (columns E and F), $0D (below black, clipped). */
    static const int blacks[] = {0x0F, 0x1D, 0x1E, 0x3F, 0x0D};
    for (size_t i = 0; i < sizeof blacks / sizeof blacks[0]; i++) {
        uint16_t c = nes_palette[blacks[i]];
        CHECK(r5(c) <= 1 && g5(c) <= 1 && b5(c) <= 1);
    }
    /* $2D: the darkest grey, between black and $00. */
    uint16_t dark = nes_palette[0x2D], grey = nes_palette[0x00];
    CHECK(r5(dark) == g5(dark) && g5(dark) == b5(dark));
    CHECK(r5(dark) > 1 && r5(dark) < r5(grey));
    /* $20 and $30: white. */
    CHECK(near(r5(nes_palette[0x20]), 31) && near(g5(nes_palette[0x20]), 31) && near(b5(nes_palette[0x20]), 31));
    CHECK_EQ(nes_palette[0x30], nes_palette[0x20]);
    /* Hues: $16 red, $12 blue, $1A green. */
    uint16_t red = nes_palette[0x16], blue = nes_palette[0x12], green = nes_palette[0x1A];
    CHECK(r5(red) > g5(red) && r5(red) > b5(red));
    CHECK(b5(blue) > r5(blue));
    CHECK(g5(green) > r5(green) && g5(green) > b5(green));
    /* Emphasis bit 7 (blue) on white: red and green drop, blue does not. */
    uint16_t tinted = nes_palette[0x100 | 0x30];
    CHECK(r5(tinted) < r5(nes_palette[0x30]) && g5(tinted) < g5(nes_palette[0x30]));
    CHECK(b5(tinted) >= b5(nes_palette[0x30]) - 1);
    /* Columns E and F stay black under every emphasis. */
    for (int e = 0; e < 8; e++) CHECK_EQ(nes_palette[e << 6 | 0x0F], nes_palette[0x0F]);
    for (int i = 0; i < 512; i++) CHECK(nes_palette[i] <= 0x7FFF);
}
