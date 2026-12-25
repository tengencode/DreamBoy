#ifndef GBAEMU_FIT_RECT_H
#define GBAEMU_FIT_RECT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int x, y, w, h;
} fit_rect_t;

/* The largest rectangle of the frame's shape (frame_w : frame_h — 3:2 for a Game Boy Advance, 10:9 for a Game
 * Boy or a Game Gear, 4:3 for a Master System) inside a width x height surface, centred, in whole pixels (x and y are
 * the offsets of the free space on each side; all zero for an empty surface). */
fit_rect_t fit_rect(int width, int height, int frame_w, int frame_h);

/* A frame's width and height from its pixel count: 240x160 (GBA), 160x144 (Game Boy, Game Gear), 256x224 (NES, SNES) or
 * 256x192 (Master System, SG-1000); false for any other count. */
bool frame_shape(int pixels, int *w, int *h);

/* How the picture fills the surface (Settings → Picture → Size). */
typedef enum {
    FIT_ASPECT = 0,  /* fit_rect: the largest rectangle of the frame's shape */
    FIT_INTEGER = 1, /* the largest whole multiple of the frame that fits, centred (FIT_ASPECT if not even 1x fits) */
    FIT_STRETCH = 2, /* the whole surface */
} fit_mode_t;

fit_rect_t fit_rect_mode(int width, int height, int frame_w, int frame_h, fit_mode_t mode);

/* What the drawn picture depends on besides the frame: the surface size and the picture settings. */
typedef struct {
    int w, h, mode;
    int frame_w, frame_h;
    bool smooth;
    uint32_t background;
    int colour, filter; /* VIDEO_COLOUR_*, VIDEO_FILTER_* */
} picture_look_t;

/* Whether the picture must be drawn again: a fresh frame, or a look different from *last (then kept in *last).
 * A zeroed *last means not drawn yet. */
bool picture_needs_draw(picture_look_t *last, picture_look_t now, bool fresh);

#endif
