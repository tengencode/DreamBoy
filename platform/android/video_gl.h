#ifndef GBAEMU_VIDEO_GL_H
#define GBAEMU_VIDEO_GL_H

#include <GLES3/gl3.h>
#include <stdbool.h>
#include <stdint.h>

/* Colour correction: a model of each console's own screen (ares'; milestone 18). Grey Game Boy games: none. */
#define VIDEO_COLOUR_NONE 0
#define VIDEO_COLOUR_GBA 1
#define VIDEO_COLOUR_GBC 2
/* Screen filters, drawn inside each game pixel's cell of screen pixels. */
#define VIDEO_FILTER_NONE 0
#define VIDEO_FILTER_GRID 1      /* the first row and column of each cell darker: the LCD's grid */
#define VIDEO_FILTER_SCANLINES 2 /* the lower half of each cell darker: a TV's lines */

/* Draws BGR555 frames (up to 240x160) with OpenGL ES 3.0: one integer texture, one quad, a shader that
 * unpacks the 15-bit colour (sharp: the nearest texel; smooth: the 4 nearest mixed). Every call needs the
 * same current GLES 3 context. */
typedef struct {
    GLuint program, texture, vao;
    GLint smooth_loc, size_loc, colour_loc, filter_loc, cell_loc;
    int frame_w, frame_h; /* of the frame last uploaded */
} video_gl_t;

bool video_gl_init(video_gl_t *v);                          /* false if the shader will not build */
void video_gl_upload(video_gl_t *v, const uint16_t *pixels, int frame_w, int frame_h); /* a new frame */
/* The surface in background (0xAARRGGBB, the skin's body colour; black before 8b) + the frame, placed by
 * fit_rect_mode(fit_mode: fit_mode_t), sharp or smooth, its colours corrected (colour: VIDEO_COLOUR_*), then the
 * filter (VIDEO_FILTER_*). With both 0 the picture is exactly as before milestone 18. */
void video_gl_draw(video_gl_t *v, int width, int height, int fit_mode, bool smooth, uint32_t background, int colour,
                   int filter);
void video_gl_destroy(video_gl_t *v);

#endif
