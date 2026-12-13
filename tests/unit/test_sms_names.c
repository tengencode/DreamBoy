#include <math.h>

#include "smstestutil.h"
#include "test.h"

/* Review Focus 5: only a bracketed tag counts; PAL needs a European tag and no group naming the US, Japan or the
 * World. Brazil's own consoles are 60 Hz, so Brazil alone decides nothing. */
TEST(sms_tv_from_name) {
    static const char *const pal[] = {
        "Game (Europe).sms", "Game (E).sms", "Game (PAL).sms", "Game (Australia).sms", "Game (A).sms",
        "Game (Germany).sms", "Game (G).sms", "Game (France).sms", "Game (F).sms", "Game (Spain).sms",
        "Game (S).sms", "Game (Italy).sms", "Game (I).sms", "Game (Sweden).sms", "Game (Sw).sms",
        "Game (Netherlands).sms", "Game (Scandinavia).sms", "Game (UK).sms", "Game (Europe, Brazil).sms",
        "Game (Europe, Australia).sms", "game (europe).sms", "Game [Europe].sms", "Game (Europe) (En,Fr).sms",
    };
    static const char *const ntsc[] = {
        "Game (USA).sms", "Game (Japan).sms", "Game (World).sms", "Game (U).sms", "Game (J).sms",
        "Game (UE).sms", "Game (USA, Europe).sms", "Game (Brazil).sms", "Game (B).sms", "Game (Korea).sms",
        "Europe Quest (USA).sms", "Game [!].sms", "Game.sms", "Game (e).sms", "Game (Japan, Europe).sms",
    };
    for (size_t i = 0; i < sizeof pal / sizeof pal[0]; i++) {
        if (sms_tv_auto(pal[i]) != SMS_PAL) fprintf(stderr, "  not PAL: %s\n", pal[i]);
        CHECK_EQ(sms_tv_auto(pal[i]), SMS_PAL);
    }
    for (size_t i = 0; i < sizeof ntsc / sizeof ntsc[0]; i++) {
        if (sms_tv_auto(ntsc[i]) != SMS_NTSC) fprintf(stderr, "  not NTSC: %s\n", ntsc[i]);
        CHECK_EQ(sms_tv_auto(ntsc[i]), SMS_NTSC);
    }
    CHECK_EQ(sms_tv_auto(NULL), SMS_NTSC);
}

/* Japan needs a group naming only Japan; a group naming any other region is an overseas release. */
TEST(sms_region_from_name) {
    static const char *const japan[] = {"Game (Japan).sms", "Game (J).gg", "Game [J].sms", "Game (Jp).sg",
                                        "game (japan).sms", "Game (Japan) (En).sms"};
    static const char *const overseas[] = {"Game (USA).sms", "Game (Europe).sms", "Game (World).gg",
                                           "Game (Japan, USA).sms", "Game (Japan, Europe).sms",
                                           "Game (Japan, Korea).sms", "Game (Korea).sms", "Japan Story.gg",
                                           "Game.sms", "Game (Japan) (Brazil).sms"};
    for (size_t i = 0; i < sizeof japan / sizeof japan[0]; i++) {
        if (sms_region_auto(japan[i]) != SMS_REGION_JAPAN) fprintf(stderr, "  not Japan: %s\n", japan[i]);
        CHECK_EQ(sms_region_auto(japan[i]), SMS_REGION_JAPAN);
    }
    for (size_t i = 0; i < sizeof overseas / sizeof overseas[0]; i++) {
        if (sms_region_auto(overseas[i]) != SMS_REGION_OVERSEAS) fprintf(stderr, "  not overseas: %s\n", overseas[i]);
        CHECK_EQ(sms_region_auto(overseas[i]), SMS_REGION_OVERSEAS);
    }
    CHECK_EQ(sms_region_auto(NULL), SMS_REGION_OVERSEAS);
}

TEST(sms_fps_values) {
    sms_t *s = sms_create(SMS_CONSOLE_SMS);
    CHECK_EQ(sms_tv(s), SMS_NTSC);
    CHECK_EQ(sms_region(s), SMS_REGION_OVERSEAS);
    CHECK(fabs(sms_fps(s) - 3579545.0 / 59736.0) < 0.0001);
    CHECK(fabs(sms_fps(s) - 59.9227) < 0.0001);
    sms_set_tv(s, SMS_PAL);
    CHECK_EQ(sms_tv(s), SMS_PAL);
    CHECK(fabs(sms_fps(s) - 3546893.0 / 71364.0) < 0.0001);
    CHECK(fabs(sms_fps(s) - 49.7015) < 0.0001);
    sms_set_region(s, SMS_REGION_JAPAN);
    CHECK_EQ(sms_region(s), SMS_REGION_JAPAN);
    sms_destroy(s);
    for (int c = SMS_CONSOLE_GG; c <= SMS_CONSOLE_SG; c++) {
        s = sms_create((sms_console_t)c);
        sms_set_tv(s, SMS_PAL);
        CHECK_EQ(sms_tv(s), SMS_NTSC);
        CHECK(fabs(sms_fps(s) - 59.9227) < 0.0001);
        sms_destroy(s);
    }
}
