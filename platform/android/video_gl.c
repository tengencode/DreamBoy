#include "video_gl.h"

#include <android/log.h>

#include "fit_rect.h"
#include "triple_buffer.h"

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "gbaemu", __VA_ARGS__)

/* A quad from gl_VertexID (triangle strip, no vertex buffer); uv (0,0) is the bottom left. */
static const char *VERTEX_SRC =
    "#version 300 es\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    v_uv = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
    "    gl_Position = vec4(v_uv * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

/* Row 0 of the frame at the top; each 5-bit channel c becomes (c << 3) | (c >> 2), or the colour correction's
 * colour. Sharp: the nearest texel. Smooth: the 4 texels around the point mixed by distance (bilinear; an integer
 * texture can't filter itself). Then the filter, from where the point lies in its game pixel's cell.
 * The colour models are ares' (ISC, Copyright (c) 2004-2025 ares team, Near et al): gba/ppu/color.cpp PPU::color
 * and gb/ppu/color.cpp PPU::colorGameBoyColor. */
static const char *FRAGMENT_SRC =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "precision highp usampler2D;\n"
    "uniform usampler2D u_frame;\n"
    "uniform int u_smooth;\n"
    "uniform ivec2 u_size;\n" /* the frame's size: it sits in the texture's top-left corner */
    "uniform int u_colour;\n" /* VIDEO_COLOUR_* */
    "uniform int u_filter;\n" /* VIDEO_FILTER_* */
    "uniform vec2 u_cell;\n"  /* screen pixels per game pixel, across and down */
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "vec3 texel(ivec2 t) {\n"
    "    uint p = texelFetch(u_frame, clamp(t, ivec2(0), u_size - 1), 0).r;\n"
    "    uvec3 c = uvec3(p & 31u, (p >> 5) & 31u, (p >> 10) & 31u);\n"
    "    if (u_colour == 1) {\n" /* GBA: the LCD's gamma 4.0, the channels bleeding into each other, out at 2.2 */
    "        vec3 x = vec3(c) / 31.0;\n"
    "        vec3 l = x * x * x * x;\n"
    "        vec3 m = vec3(dot(l, vec3(240.0, 50.0, 0.0)), dot(l, vec3(10.0, 230.0, 30.0)),\n"
    "                      dot(l, vec3(50.0, 10.0, 220.0))) / 255.0;\n"
    "        return clamp(pow(m, vec3(1.0 / 2.2)) * (59683.0 / 65535.0), 0.0, 1.0);\n"
    "    }\n"
    "    if (u_colour == 2) {\n" /* Game Boy Color: the channels bleeding into each other, no gamma */
    "        vec3 f = vec3(c);\n"
    "        return min(vec3(dot(f, vec3(26.0, 4.0, 2.0)), dot(f, vec3(0.0, 24.0, 8.0)),\n"
    "                        dot(f, vec3(6.0, 4.0, 22.0))), 960.0) / 1023.0;\n"
    "    }\n"
    "    return vec3((c << 3) | (c >> 2)) / 255.0;\n"
    "}\n"
    /* Grid: the cell's first screen row and column x 0.75; scanlines: its lower half x 0.70. Both fade out between 4
     * and 2 screen pixels a game pixel, where they would only make a moire. */
    "vec3 filtered(vec3 c, vec2 s) {\n"
    "    if (u_filter == 0) return c;\n"
    "    float fade = clamp((min(u_cell.x, u_cell.y) - 2.0) / 2.0, 0.0, 1.0);\n"
    "    vec2 at = fract(s) * u_cell;\n"
    "    bool dark = u_filter == 1 ? (at.x < 1.0 || at.y < 1.0) : fract(s.y) >= 0.5;\n"
    "    return dark ? c * mix(1.0, u_filter == 1 ? 0.75 : 0.70, fade) : c;\n"
    "}\n"
    "void main() {\n"
    "    vec2 s = vec2(v_uv.x, 1.0 - v_uv.y) * vec2(u_size);\n"
    "    if (u_smooth == 0) {\n"
    "        o_color = vec4(filtered(texel(ivec2(s)), s), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec2 p = s - 0.5;\n"
    "    ivec2 i = ivec2(floor(p));\n"
    "    vec2 f = p - floor(p);\n"
    "    vec3 top = mix(texel(i), texel(i + ivec2(1, 0)), f.x);\n"
    "    vec3 bottom = mix(texel(i + ivec2(0, 1)), texel(i + ivec2(1, 1)), f.x);\n"
    "    o_color = vec4(filtered(mix(top, bottom, f.y), s), 1.0);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        LOGE("shader: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool video_gl_init(video_gl_t *v) {
    GLuint vs = compile(GL_VERTEX_SHADER, VERTEX_SRC), fs = compile(GL_FRAGMENT_SHADER, FRAGMENT_SRC);
    if (!vs || !fs) return false;
    v->program = glCreateProgram();
    glAttachShader(v->program, vs);
    glAttachShader(v->program, fs);
    glLinkProgram(v->program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(v->program, GL_LINK_STATUS, &ok);
    if (!ok) {
        LOGE("shader program did not link");
        return false;
    }
    glUseProgram(v->program);
    glUniform1i(glGetUniformLocation(v->program, "u_frame"), 0);
    v->smooth_loc = glGetUniformLocation(v->program, "u_smooth");
    v->size_loc = glGetUniformLocation(v->program, "u_size");
    v->colour_loc = glGetUniformLocation(v->program, "u_colour");
    v->filter_loc = glGetUniformLocation(v->program, "u_filter");
    v->cell_loc = glGetUniformLocation(v->program, "u_cell");
    v->frame_w = 240;
    v->frame_h = 160;

    glGenTextures(1, &v->texture);
    glBindTexture(GL_TEXTURE_2D, v->texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R16UI, TB_WIDTH, TB_HEIGHT); /* the biggest frame; smaller ones use its corner */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); /* integer textures need NEAREST */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenVertexArrays(1, &v->vao);
    return glGetError() == GL_NO_ERROR;
}

void video_gl_upload(video_gl_t *v, const uint16_t *pixels, int frame_w, int frame_h) {
    if (frame_w < 1 || frame_w > TB_WIDTH || frame_h < 1 || frame_h > TB_HEIGHT) return;
    v->frame_w = frame_w;
    v->frame_h = frame_h;
    glBindTexture(GL_TEXTURE_2D, v->texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame_w, frame_h, GL_RED_INTEGER, GL_UNSIGNED_SHORT, pixels);
}

void video_gl_draw(video_gl_t *v, int width, int height, int fit_mode, bool smooth, uint32_t background, int colour,
                   int filter) {
    glViewport(0, 0, width, height);
    glClearColor((float)((background >> 16) & 0xFF) / 255.0f, (float)((background >> 8) & 0xFF) / 255.0f,
                 (float)(background & 0xFF) / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    fit_rect_t r = fit_rect_mode(width, height, v->frame_w, v->frame_h, (fit_mode_t)fit_mode);
    if (r.w == 0) return;
    glViewport(r.x, r.y, r.w, r.h);
    glUseProgram(v->program);
    glUniform1i(v->smooth_loc, smooth ? 1 : 0);
    glUniform2i(v->size_loc, v->frame_w, v->frame_h);
    glUniform1i(v->colour_loc, colour);
    glUniform1i(v->filter_loc, filter);
    glUniform2f(v->cell_loc, (float)r.w / (float)v->frame_w, (float)r.h / (float)v->frame_h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, v->texture);
    glBindVertexArray(v->vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void video_gl_destroy(video_gl_t *v) {
    if (v->vao) glDeleteVertexArrays(1, &v->vao);
    if (v->texture) glDeleteTextures(1, &v->texture);
    if (v->program) glDeleteProgram(v->program);
    v->vao = v->texture = v->program = 0;
}
