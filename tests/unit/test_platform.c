/* The Android platform layer's plain-C pieces (platform/android), which also build on the PC. */
#include <pthread.h>
#include <stdlib.h>

#include "fit_rect.h"
#include "frame_pacer.h"
#include "test.h"
#include "triple_buffer.h"
#include "turbo.h"

/* ---- fit_rect ---- */

TEST(fit_rect_exact_3_to_2_fills_the_surface) {
    fit_rect_t r = fit_rect(480, 320, 240, 160);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, 0);
    CHECK_EQ(r.w, 480);
    CHECK_EQ(r.h, 320);
}

TEST(fit_rect_wide_surface_gets_bars_left_and_right) {
    fit_rect_t r = fit_rect(720, 320, 240, 160);
    CHECK_EQ(r.x, 120);
    CHECK_EQ(r.y, 0);
    CHECK_EQ(r.w, 480);
    CHECK_EQ(r.h, 320);
}

TEST(fit_rect_tall_surface_gets_bars_above_and_below) {
    fit_rect_t r = fit_rect(1080, 2424, 240, 160); /* Pixel 9 portrait */
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, 852);
    CHECK_EQ(r.w, 1080);
    CHECK_EQ(r.h, 720);
}

TEST(fit_rect_odd_sizes_round_down_and_centre) {
    fit_rect_t r = fit_rect(301, 200, 240, 160);
    CHECK_EQ(r.w, 300);
    CHECK_EQ(r.h, 200);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, 0);
    r = fit_rect(0, 100, 240, 160);
    CHECK_EQ(r.w, 0);
    CHECK_EQ(r.h, 0);
}

TEST(fit_rect_mode_fit_is_fit_rect) {
    fit_rect_t a = fit_rect(1080, 2424, 240, 160), b = fit_rect_mode(1080, 2424, 240, 160, FIT_ASPECT);
    CHECK_EQ(b.x, a.x);
    CHECK_EQ(b.y, a.y);
    CHECK_EQ(b.w, a.w);
    CHECK_EQ(b.h, a.h);
}

TEST(fit_rect_mode_integer_takes_the_largest_whole_multiple_centred) {
    fit_rect_t r = fit_rect_mode(1080, 720, 240, 160, FIT_INTEGER); /* Pixel 9 upright: 4.5x → 4x */
    CHECK_EQ(r.w, 960);
    CHECK_EQ(r.h, 640);
    CHECK_EQ(r.x, 60);
    CHECK_EQ(r.y, 40);
    r = fit_rect_mode(2424, 1080, 240, 160, FIT_INTEGER); /* sideways: 6x by height */
    CHECK_EQ(r.w, 1440);
    CHECK_EQ(r.h, 960);
    CHECK_EQ(r.x, 492);
    CHECK_EQ(r.y, 60);
    r = fit_rect_mode(480, 320, 240, 160, FIT_INTEGER); /* exactly 2x */
    CHECK_EQ(r.w, 480);
    CHECK_EQ(r.h, 320);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, 0);
}

TEST(fit_rect_mode_integer_smaller_than_1x_falls_back_to_fit) {
    fit_rect_t r = fit_rect_mode(200, 100, 240, 160, FIT_INTEGER);
    fit_rect_t f = fit_rect(200, 100, 240, 160);
    CHECK_EQ(r.w, f.w);
    CHECK_EQ(r.h, f.h);
    CHECK_EQ(r.x, f.x);
    CHECK_EQ(r.y, f.y);
}

/* A Game Boy's picture is 160x144 (10:9). */
TEST(fit_rect_game_boy_frame) {
    fit_rect_t r = fit_rect(1080, 2400, 160, 144); /* upright: full width */
    CHECK_EQ(r.w, 1080);
    CHECK_EQ(r.h, 972);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, (2400 - 972) / 2);
    r = fit_rect(2400, 1080, 160, 144); /* sideways: full height */
    CHECK_EQ(r.h, 1080);
    CHECK_EQ(r.w, 1200);
    CHECK_EQ(r.x, 600);
    r = fit_rect_mode(1080, 2400, 160, 144, FIT_INTEGER); /* 6x by width */
    CHECK_EQ(r.w, 960);
    CHECK_EQ(r.h, 864);
    CHECK_EQ(r.x, 60);
    r = fit_rect_mode(100, 100, 160, 144, FIT_INTEGER); /* not even 1x: the plain fit */
    CHECK_EQ(r.w, 100);
    CHECK_EQ(r.h, 90);
    r = fit_rect(100, 100, 0, 144); /* no frame: nothing */
    CHECK_EQ(r.w, 0);
    picture_look_t last = {0}, gba = {100, 100, 0, 240, 160, false, 0}, gb = {100, 100, 0, 160, 144, false, 0};
    CHECK(picture_needs_draw(&last, gba, false));
    CHECK(!picture_needs_draw(&last, gba, false));
    CHECK(picture_needs_draw(&last, gb, false)); /* another game's shape: draw again */
}

TEST(frame_shape_knows_every_console) {
    int w = 0, h = 0;
    CHECK(frame_shape(240 * 160, &w, &h));
    CHECK_EQ(w, 240);
    CHECK_EQ(h, 160);
    CHECK(frame_shape(160 * 144, &w, &h));
    CHECK_EQ(w, 160);
    CHECK_EQ(h, 144);
    CHECK(frame_shape(256 * 224, &w, &h));
    CHECK_EQ(w, 256);
    CHECK_EQ(h, 224);
    CHECK(frame_shape(256 * 192, &w, &h)); /* Master System, SG-1000 */
    CHECK_EQ(w, 256);
    CHECK_EQ(h, 192);
    CHECK(!frame_shape(256 * 193, &w, &h));
    CHECK(!frame_shape(0, &w, &h));
    CHECK(!frame_shape(1, &w, &h));
    CHECK(!frame_shape(240 * 161, &w, &h));
}

TEST(fit_rect_nes_frame) {
    fit_rect_t r = fit_rect(1080, 2400, 256, 224); /* upright: full width */
    CHECK_EQ(r.w, 1080);
    CHECK_EQ(r.h, 945);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, (2400 - 945) / 2);
    r = fit_rect(2400, 1080, 256, 224); /* sideways: full height, centred */
    CHECK_EQ(r.w, 1234);
    CHECK_EQ(r.h, 1080);
    CHECK_EQ(r.x, (2400 - 1234) / 2);
    r = fit_rect_mode(1080, 2400, 256, 224, FIT_INTEGER); /* 4x by width */
    CHECK_EQ(r.w, 1024);
    CHECK_EQ(r.h, 896);
}

TEST(fit_rect_sms_frame) {
    fit_rect_t r = fit_rect(1080, 2400, 256, 192); /* upright: full width */
    CHECK_EQ(r.w, 1080);
    CHECK_EQ(r.h, 810);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, (2400 - 810) / 2);
    r = fit_rect(2400, 1080, 256, 192); /* sideways: full height, centred */
    CHECK_EQ(r.w, 1440);
    CHECK_EQ(r.h, 1080);
    CHECK_EQ(r.x, 480);
    r = fit_rect_mode(1080, 2400, 256, 192, FIT_INTEGER); /* 4x by width */
    CHECK_EQ(r.w, 1024);
    CHECK_EQ(r.h, 768);
}

TEST(fit_rect_gg_frame) { /* the Game Gear's 160x144 is the Game Boy's shape */
    fit_rect_t r = fit_rect(1080, 2400, 160, 144);
    CHECK_EQ(r.w, 1080);
    CHECK_EQ(r.h, 972);
}

TEST(fit_rect_mode_stretch_fills_the_surface) {
    fit_rect_t r = fit_rect_mode(2424, 1080, 240, 160, FIT_STRETCH);
    CHECK_EQ(r.x, 0);
    CHECK_EQ(r.y, 0);
    CHECK_EQ(r.w, 2424);
    CHECK_EQ(r.h, 1080);
    r = fit_rect_mode(0, 50, 240, 160, FIT_STRETCH);
    CHECK_EQ(r.w, 0);
}

TEST(picture_is_drawn_only_when_something_changed) {
    picture_look_t last = {0};
    picture_look_t now = {2424, 1080, FIT_ASPECT, 240, 160, false, 0xFF000000u};
    CHECK(picture_needs_draw(&last, now, false)); /* never drawn on this surface */
    CHECK(!picture_needs_draw(&last, now, false)); /* paused: nothing new */
    CHECK(picture_needs_draw(&last, now, true));   /* a new frame */
    now.w = 1080, now.h = 2424;
    CHECK(picture_needs_draw(&last, now, false)); /* turned sideways */
    now.mode = FIT_STRETCH;
    CHECK(picture_needs_draw(&last, now, false));
    now.smooth = true;
    CHECK(picture_needs_draw(&last, now, false));
    now.background = 0xFF112233u;
    CHECK(picture_needs_draw(&last, now, false));
    CHECK(!picture_needs_draw(&last, now, false));
}

TEST(picture_is_drawn_again_when_colour_or_filter_changes) { /* a paused game shows a new setting at once */
    picture_look_t last = {0};
    picture_look_t now = {2424, 1080, FIT_ASPECT, 240, 160, false, 0xFF000000u, 0, 0};
    CHECK(picture_needs_draw(&last, now, false));
    CHECK(!picture_needs_draw(&last, now, false));
    now.colour = 1; /* VIDEO_COLOUR_GBA */
    CHECK(picture_needs_draw(&last, now, false));
    CHECK(!picture_needs_draw(&last, now, false));
    now.filter = 2; /* VIDEO_FILTER_SCANLINES */
    CHECK(picture_needs_draw(&last, now, false));
    CHECK(!picture_needs_draw(&last, now, false));
}

/* ---- frame pacer ---- */

#define GBA_FPS (16777216.0 / 280896.0)
#define GBA_PERIOD_NS 16742706

TEST(pacer_first_frame_is_due_one_period_after_now) {
    frame_pacer_t p;
    pacer_init(&p, GBA_FPS);
    CHECK_EQ(pacer_next(&p, 1000), 1000 + GBA_PERIOD_NS);
}

TEST(pacer_keeps_exact_time_over_600_frames) {
    frame_pacer_t p;
    pacer_init(&p, GBA_FPS);
    int64_t start = 5000, deadline = pacer_next(&p, start);
    for (int i = 1; i < 600; i++) deadline = pacer_next(&p, deadline + 100); /* woke a little late each time */
    /* 600 x 16,742,706.2988 ns = 10,045,623,779.3 ns */
    CHECK_EQ(deadline - start, 10045623779LL);
}

TEST(pacer_restarts_instead_of_catching_up) {
    frame_pacer_t p;
    pacer_init(&p, GBA_FPS);
    int64_t d = pacer_next(&p, 0);
    int64_t late = d + 4LL * GBA_PERIOD_NS; /* more than 3 frames behind */
    CHECK_EQ(pacer_next(&p, late), late + GBA_PERIOD_NS);
    int64_t d2 = pacer_next(&p, late + GBA_PERIOD_NS + 10); /* back on time: normal step */
    CHECK_EQ(d2, late + 2LL * GBA_PERIOD_NS);
}

TEST(pacer_reset_starts_again_from_now) {
    frame_pacer_t p;
    pacer_init(&p, GBA_FPS);
    pacer_next(&p, 0);
    pacer_reset(&p);
    CHECK_EQ(pacer_next(&p, 7), 7 + GBA_PERIOD_NS);
}

TEST(pacer_gba_rate_is_unchanged) { /* the constants before 19b: 16742706 ns + 5013504 / 2^24 ns */
    frame_pacer_t p;
    pacer_init(&p, GBA_FPS);
    CHECK_EQ(p.period_ns, 16742706);
    CHECK_EQ(p.frac_step, 5013504u);
    int64_t next = 0;
    uint32_t frac = 0;
    bool same = true;
    for (int i = 0; i < 1000; i++) { /* the old rule, step by step */
        int64_t d = pacer_next(&p, i == 0 ? 0 : next);
        next += 16742706;
        frac += 5013504u;
        if (frac >= (1u << 24)) {
            frac -= 1u << 24;
            next += 1;
        }
        same &= d == next;
    }
    CHECK(same);
}

static int64_t pacer_after(double fps, int frames) {
    frame_pacer_t p;
    pacer_init(&p, fps);
    int64_t d = pacer_next(&p, 0);
    for (int i = 1; i < frames; i++) d = pacer_next(&p, d);
    return d;
}

TEST(pacer_nes_rates) {
    frame_pacer_t p;
    pacer_init(&p, 1789773.0 / 29780.5); /* NTSC */
    CHECK_EQ(p.period_ns, 16639260);
    CHECK_EQ(p.frac_step, 16048364u);
    pacer_init(&p, 1662607.0 / 33247.5); /* PAL */
    CHECK_EQ(p.period_ns, 19997209);
    CHECK_EQ(p.frac_step, 3391928u);
    double ntsc = 600 * 1e9 / (1789773.0 / 29780.5), pal = 600 * 1e9 / (1662607.0 / 33247.5);
    CHECK(llabs(pacer_after(1789773.0 / 29780.5, 600) - (int64_t)ntsc) <= 1);
    CHECK(llabs(pacer_after(1662607.0 / 33247.5, 600) - (int64_t)pal) <= 1);
}

TEST(pacer_sms_rates) {
    double ntsc_fps = 3579545.0 / (228.0 * 262.0), pal_fps = 3546893.0 / (228.0 * 313.0);
    frame_pacer_t p;
    pacer_init(&p, ntsc_fps);
    CHECK_EQ(p.period_ns, 16688154);
    CHECK_EQ(p.frac_step, 8390002u);
    pacer_init(&p, pal_fps);
    CHECK_EQ(p.period_ns, 20120144);
    CHECK_EQ(p.frac_step, 9873682u);
    CHECK(llabs(pacer_after(ntsc_fps, 600) - (int64_t)(600 * 1e9 / ntsc_fps)) <= 1);
    CHECK(llabs(pacer_after(pal_fps, 600) - (int64_t)(600 * 1e9 / pal_fps)) <= 1);
}

TEST(pacer_snes_rates) {
    double ntsc_fps = 21477272.0 / 357366.0, pal_fps = 21281370.0 / 425568.0;
    CHECK(llabs(pacer_after(ntsc_fps, 600) - (int64_t)(600 * 1e9 / ntsc_fps)) <= 1);
    CHECK(llabs(pacer_after(pal_fps, 600) - (int64_t)(600 * 1e9 / pal_fps)) <= 1);
}

/* ---- triple buffer ---- */

static triple_buffer_t *tb_new(void) {
    triple_buffer_t *tb = malloc(sizeof *tb);
    tb_init(tb, 240, 160);
    return tb;
}

TEST(triple_buffer_holds_an_nes_frame) {
    triple_buffer_t *tb = malloc(sizeof *tb);
    tb_init(tb, 256, 224);
    tb_back(tb)[256 * 224 - 1] = 0x7C1F;
    tb_publish(tb);
    bool fresh = false;
    const uint16_t *f = tb_take(tb, &fresh);
    CHECK(fresh);
    CHECK_EQ(f[256 * 224 - 1], 0x7C1F);
    CHECK_EQ(tb->width * tb->height, 256 * 224);
    free(tb);
}

TEST(tb_nothing_published_is_not_fresh) {
    triple_buffer_t *tb = tb_new();
    bool fresh = true;
    tb_take(tb, &fresh);
    CHECK(!fresh);
    free(tb);
}

TEST(tb_consumer_gets_the_published_frame_once) {
    triple_buffer_t *tb = tb_new();
    tb_back(tb)[0] = 0x1234;
    tb_publish(tb);
    bool fresh = false;
    const uint16_t *f = tb_take(tb, &fresh);
    CHECK(fresh);
    CHECK_EQ(f[0], 0x1234);
    f = tb_take(tb, &fresh);
    CHECK(!fresh);
    CHECK_EQ(f[0], 0x1234); /* the same frame again */
    free(tb);
}

TEST(tb_newest_frame_wins) {
    triple_buffer_t *tb = tb_new();
    tb_back(tb)[0] = 1;
    tb_publish(tb);
    tb_back(tb)[0] = 2;
    tb_publish(tb);
    bool fresh;
    CHECK_EQ(tb_take(tb, &fresh)[0], 2);
    CHECK(fresh);
    free(tb);
}

TEST(tb_producer_never_writes_the_consumers_frame) {
    triple_buffer_t *tb = tb_new();
    bool fresh;
    for (int i = 0; i < 20; i++) {
        tb_publish(tb);
        if (i % 3 == 0) tb_take(tb, &fresh);
        CHECK(tb_back(tb) != tb->slot[tb->front]);
    }
    free(tb);
}

/* Two real threads: every frame the consumer sees is whole (all pixels equal) and never older. */
static void *tb_producer(void *arg) {
    triple_buffer_t *tb = arg;
    for (uint16_t n = 1; n <= 20000; n++) {
        uint16_t *px = tb_back(tb);
        for (int i = 0; i < TB_PIXELS; i++) px[i] = n;
        tb_publish(tb);
    }
    return NULL;
}

TEST(tb_threads_never_see_a_torn_or_older_frame) {
    triple_buffer_t *tb = tb_new();
    pthread_t t;
    pthread_create(&t, NULL, tb_producer, tb);
    uint16_t last = 0;
    bool torn = false, older = false;
    while (last < 20000) {
        bool fresh;
        const uint16_t *f = tb_take(tb, &fresh);
        if (!fresh) continue;
        for (int i = 1; i < TB_PIXELS; i++) torn |= f[i] != f[0];
        older |= f[0] < last;
        last = f[0];
    }
    pthread_join(t, NULL);
    CHECK(!torn);
    CHECK(!older);
    free(tb);
}

/* ---- turbo: Turbo A / B / X / Y (app-only bits 12, 13, 16, 17) become presses, whole game frames on and off ---- */

#define TA 0x001u /* GBA_KEY_A */
#define TB 0x002u /* GBA_KEY_B */

TEST(turbo_pattern_for_each_speed) {
    for (int frames = 1; frames <= 3; frames++) {
        turbo_t t;
        turbo_init(&t, frames);
        for (int i = 0; i < 12; i++) {
            unsigned want = (i / frames) % 2 == 0 ? TA : 0; /* 1: 1,0,1,0…  2: 1,1,0,0…  3: 1,1,1,0,0,0… */
            CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), want);
        }
    }
}

TEST(turbo_bad_speed_is_two_frames) {
    turbo_t t;
    turbo_init(&t, 9);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), TA);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), TA);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), 0);
}

TEST(turbo_with_plain_a_held_keeps_a) {
    turbo_t t;
    turbo_init(&t, 1);
    for (int i = 0; i < 6; i++) CHECK_EQ(turbo_apply(&t, TURBO_A_BIT | TA), TA);
}

TEST(turbo_restarts_with_each_press) {
    turbo_t t;
    turbo_init(&t, 2);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), TA);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), TA);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), 0);
    CHECK_EQ(turbo_apply(&t, 0), 0); /* released for one frame */
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT), TA); /* pressed again: on at once */
}

TEST(turbo_b_and_both) {
    turbo_t t;
    turbo_init(&t, 1);
    CHECK_EQ(turbo_apply(&t, TURBO_B_BIT), TB);
    CHECK_EQ(turbo_apply(&t, TURBO_B_BIT), 0);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT | TURBO_B_BIT), TA | TB); /* one shared counter */
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT | TURBO_B_BIT), 0);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT | TURBO_B_BIT), TA | TB);
    CHECK_EQ(turbo_apply(&t, TURBO_A_BIT | TURBO_B_BIT | TB), TB); /* an off frame: plain B stays */
}

TEST(turbo_x_and_y_reach_only_their_buttons) {
    turbo_t t;
    turbo_init(&t, 2);
    for (int i = 0; i < 8; i++) CHECK_EQ(turbo_apply(&t, TURBO_X_BIT), i % 4 < 2 ? 1u << 14 : 0);
    turbo_init(&t, 2);
    for (int i = 0; i < 8; i++) CHECK_EQ(turbo_apply(&t, TURBO_Y_BIT), i % 4 < 2 ? 1u << 15 : 0);
    turbo_init(&t, 2);
    for (int i = 0; i < 8; i++) /* one shared counter */
        CHECK_EQ(turbo_apply(&t, TURBO_A_BIT | TURBO_B_BIT | TURBO_X_BIT | TURBO_Y_BIT), i % 4 < 2 ? 0xC003u : 0);
}

TEST(turbo_keeps_plain_x_and_y) {
    turbo_t t;
    turbo_init(&t, 2);
    CHECK_EQ(turbo_apply(&t, 0xC000u), 0xC000u);
}

TEST(turbo_bits_never_reach_the_game) {
    const unsigned turbos = TURBO_A_BIT | TURBO_B_BIT | TURBO_X_BIT | TURBO_Y_BIT;
    turbo_t t;
    turbo_init(&t, 2);
    CHECK_EQ(turbo_apply(&t, 0x3FFFFu & ~turbos), 0xC3FFu); /* bits 10–11 (fast, rewind) too */
    for (int i = 0; i < 4; i++) CHECK_EQ(turbo_apply(&t, 0x3FFFFu), 0xC3FFu);
    CHECK_EQ(turbo_apply(&t, 0), 0);
    CHECK_EQ(turbo_apply(&t, turbos | 0x0C00u), 0xC003u);
}
