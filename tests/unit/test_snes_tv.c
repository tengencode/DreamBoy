#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Review Focus 5: a name and a header that disagree about the TV system. */
TEST(snes_tv_auto_rules) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    uint8_t *country = rom + 0x7FD9;
    CHECK(snes_header_valid(rom, size));
    *country = 0x02;
    CHECK_EQ(snes_tv_auto(rom, size, "Game (USA)"), SNES_PAL);
    CHECK_EQ(snes_tv_auto(rom, size, NULL), SNES_PAL);
    *country = 0x01;
    CHECK_EQ(snes_tv_auto(rom, size, "Game (Europe)"), SNES_NTSC);
    static const struct {
        uint8_t country;
        snes_tv_t tv;
    } countries[] = {{0x00, SNES_NTSC}, {0x0C, SNES_PAL}, {0x0D, SNES_NTSC}, {0x10, SNES_NTSC}, {0x11, SNES_PAL},
                     {0xFF, SNES_NTSC}};
    for (size_t i = 0; i < sizeof countries / sizeof countries[0]; i++) {
        *country = countries[i].country;
        CHECK_EQ(snes_tv_auto(rom, size, "Game"), countries[i].tv);
    }
    /* A copier header in front changes nothing. */
    *country = 0x02;
    uint8_t *file = calloc(1, size + 512);
    memcpy(file + 512, rom, size);
    CHECK(snes_header_valid(file, size + 512));
    CHECK_EQ(snes_tv_auto(file, size + 512, "Game (USA)"), SNES_PAL);
    free(file);
    /* A map byte that does not fit its place makes the header invalid: the name decides. */
    rom[0x7FD5] = 0x21;
    CHECK(!snes_header_valid(rom, size));
    CHECK_EQ(snes_tv_auto(rom, size, "Game (USA)"), SNES_NTSC);
    rom[0x7FD5] = 0x20;
    /* A broken checksum pair likewise. */
    memset(rom + 0x7FDC, 0, 4);
    CHECK(!snes_header_valid(rom, size));
    static const struct {
        const char *name;
        snes_tv_t tv;
    } names[] = {{"Game (Europe)", SNES_PAL},       {"Europe Quest (USA)", SNES_NTSC}, {"Game", SNES_NTSC},
                 {NULL, SNES_NTSC},                 {"Game (USA, Europe)", SNES_NTSC}, {"Game (E) [a]", SNES_PAL},
                 {"Game (Fr,De)", SNES_NTSC},       {"Game (Germany) [!]", SNES_PAL},  {"Game [f]", SNES_NTSC}};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        CHECK_EQ(snes_tv_auto(rom, size, names[i].name), names[i].tv);
    CHECK_EQ(snes_tv_auto(NULL, 0, "Game (Europe)"), SNES_PAL);
    CHECK_EQ(snes_tv_auto(NULL, 0, NULL), SNES_NTSC);
    CHECK(!snes_header_valid(NULL, 0));
    CHECK(!snes_header_valid(rom, 100));
    free(rom);
}

static bool near(double a, double b) {
    return a - b < 1e-6 && b - a < 1e-6;
}

TEST(snes_fps_values) {
    snes_t *s = snes_create();
    CHECK_EQ(snes_tv(s), SNES_NTSC);
    CHECK(near(snes_fps(s), 21477272.0 / 357366));
    snes_set_tv(s, SNES_PAL);
    CHECK_EQ(snes_tv(s), SNES_PAL);
    CHECK(near(snes_fps(s), 21281370.0 / 425568));
    snes_set_tv(s, (snes_tv_t)7);
    CHECK_EQ(snes_tv(s), SNES_NTSC);
    snes_destroy(s);
}

TEST(snes_title_trimmed) {
    snes_t *s = snes_create();
    CHECK(!strcmp(snes_title(s), ""));
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    memcpy(rom + 0x7FC0, "MADE UP GAME         ", 21);
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK(!strcmp(snes_title(s), "MADE UP GAME"));
    memcpy(rom + 0x7FC0, "ABCDEFGHIJKLMNOPQRSTU", 21);
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK(!strcmp(snes_title(s), "ABCDEFGHIJKLMNOPQRSTU"));
    free(rom);
    snes_destroy(s);
}
