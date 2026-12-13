#include <math.h>
#include <stdlib.h>

#include "nestestutil.h"
#include "test.h"

TEST(nes_timing_nes2) {
    size_t len;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &len);
    rom[7] |= 0x08; /* NES 2.0: byte 12's low two bits are the timing */
    rom[12] = 0;
    CHECK_EQ(nes_timing_auto(rom, len, "Game (Europe).nes"), NES_NTSC); /* the header wins over the name */
    rom[12] = 1;
    CHECK_EQ(nes_timing_auto(rom, len, "Game (USA).nes"), NES_PAL);
    CHECK_EQ(nes_timing_auto(rom, len, NULL), NES_PAL);
    rom[12] = 2; /* multi-region */
    CHECK_EQ(nes_timing_auto(rom, len, "Game (Europe).nes"), NES_NTSC);
    rom[12] = 3; /* Dendy */
    CHECK_EQ(nes_timing_auto(rom, len, "Game (Europe).nes"), NES_NTSC);
    rom[12] = 0xFD; /* only the low two bits count */
    CHECK_EQ(nes_timing_auto(rom, len, NULL), NES_PAL);
    /* An iNES header: byte 12 means nothing, the name decides. */
    rom[7] &= (uint8_t)~0x0C;
    rom[12] = 1;
    CHECK_EQ(nes_timing_auto(rom, len, "Game.nes"), NES_NTSC);
    CHECK_EQ(nes_timing_auto(rom, len, "Game (E).nes"), NES_PAL);
    CHECK_EQ(nes_timing_auto(rom, 4, "Game (E).nes"), NES_PAL); /* a short file: the name still counts */
    CHECK_EQ(nes_timing_auto(NULL, 0, NULL), NES_NTSC);
    free(rom);
}

TEST(nes_timing_from_name) {
    static const char *const pal[] = {
        "Game (Europe).nes", "Game (E).nes", "Game (PAL).nes", "Game (Australia).nes", "Game (A).nes",
        "Game (Germany).nes", "Game (G).nes", "Game (France).nes", "Game (F).nes", "Game (Spain).nes",
        "Game (S).nes", "Game (Italy).nes", "Game (I).nes", "Game (Sweden).nes", "Game (Sw).nes",
        "Game (Netherlands).nes", "Game (Scandinavia).nes", "Game (UK).nes", "Game (Europe, Australia).nes",
        "Game (europe).nes", "Game [E].nes", "Game (Europe) (Fr, De).nes", "Game (Europe) [!].nes",
        "Game ( Europe ).nes", "Game (Denmark).nes", "Game (Finland).nes", "Game (Norway).nes",
        "Game (Portugal).nes", "Game (Greece).nes", "Game (Austria).nes", "Game (Switzerland).nes",
        "GAME (E) [B1].NES",
    };
    static const char *const ntsc[] = {
        "Game (USA).nes", "Game (Japan).nes", "Game (World).nes", "Game (U).nes", "Game (J).nes",
        "Game (JU).nes", "Game (UE).nes", "Game (USA, Europe).nes", "Game (Europe, USA).nes",
        "Europe Quest (USA).nes", "Europe Quest.nes", "Game [!].nes", "Game.nes", "Game (Fr, De).nes",
        "", "Game (Europe", "Game (Japan, Europe).nes", "Game (Europe) (USA).nes", "Game (Eur).nes",
        "Game (E-Rev).nes", "Game (Brazil).nes", "Game (Korea).nes", "Game (Canada).nes",
        "Demo (PD) [a].nes", "Game (Unl) [f].nes", "Game [s].nes", "Game (PD) [g].nes", /* dump flags, not countries */
    };
    for (size_t i = 0; i < sizeof pal / sizeof pal[0]; i++) {
        if (nes_timing_auto(NULL, 0, pal[i]) != NES_PAL) fprintf(stderr, "  not PAL: %s\n", pal[i]);
        CHECK_EQ(nes_timing_auto(NULL, 0, pal[i]), NES_PAL);
    }
    for (size_t i = 0; i < sizeof ntsc / sizeof ntsc[0]; i++) {
        if (nes_timing_auto(NULL, 0, ntsc[i]) != NES_NTSC) fprintf(stderr, "  not NTSC: %s\n", ntsc[i]);
        CHECK_EQ(nes_timing_auto(NULL, 0, ntsc[i]), NES_NTSC);
    }
    CHECK_EQ(nes_timing_auto(NULL, 0, NULL), NES_NTSC);
}

TEST(nes_fps_values) {
    nes_t *n = nes_create();
    CHECK_EQ(nes_timing(n), NES_NTSC);
    CHECK(fabs(nes_fps(n) - 1789773.0 / 29780.5) < 0.0001);
    CHECK(fabs(nes_fps(n) - 60.0988) < 0.0001);
    nes_set_timing(n, NES_PAL);
    CHECK_EQ(nes_timing(n), NES_PAL);
    CHECK(fabs(nes_fps(n) - 1662607.0 / 33247.5) < 0.0001);
    CHECK(fabs(nes_fps(n) - 50.0070) < 0.0001);
    /* Kept across a load. */
    size_t len;
    uint8_t *rom = nestu_rom(16, 8, 0, 0, &len);
    CHECK_EQ(nes_load_rom(n, rom, len), NES_OK);
    CHECK_EQ(nes_timing(n), NES_PAL);
    nes_set_timing(n, NES_NTSC);
    CHECK_EQ(nes_timing(n), NES_NTSC);
    nes_set_timing(n, (nes_timing_t)7); /* not a timing: NTSC */
    CHECK_EQ(nes_timing(n), NES_NTSC);
    free(rom);
    nes_destroy(n);
}
