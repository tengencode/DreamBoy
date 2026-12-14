/* The line renderer: mode 4 backgrounds, the colours, the Game Gear's window. Charles MacDonald, "Sega Master System
 * VDP documentation" (the name table, the patterns, the scroll registers and their locks, the left column, CRAM);
 * the Game Gear's 12-bit colours from SMS Power!'s Game Gear notes. A line is drawn at its first cycle from the
 * registers and memory as they stand then. */
#include "sms_internal.h"

/* BGR555 from a Master System colour (--BBGGRR: 2 bits a channel, 0 / 10 / 21 / 31). */
static uint16_t sms_bgr(uint8_t c) {
    static const uint8_t level[4] = {0, 10, 21, 31};
    return (uint16_t)(level[c >> 4 & 3] << 10 | level[c >> 2 & 3] << 5 | level[c & 3]);
}

/* BGR555 from a Game Gear colour (----BBBB GGGGRRRR: 4 bits a channel, x * 31 / 15 rounded). */
static uint16_t gg_bgr(const uint8_t *cram, int i) {
    unsigned lo = cram[i * 2], hi = cram[i * 2 + 1];
    unsigned r = lo & 15, g = lo >> 4, b = hi & 15;
    return (uint16_t)((b * 31 + 7) / 15 << 10 | (g * 31 + 7) / 15 << 5 | (r * 31 + 7) / 15);
}

static uint16_t colour(const sms_t *s, int i) {
    return s->console == SMS_CONSOLE_GG ? gg_bgr(s->vdp.cram, i) : sms_bgr(s->vdp.cram[i]);
}

/* One line of the mode 4 background into idx[] (CRAM indices 0-31); prio[] marks the priority tiles' pixels that
 * are not colour 0 (sprites go behind them, Task 8). */
static void mode4_line(sms_t *s, int line, uint8_t idx[256]) {
    sms_vdp_t *v = &s->vdp;
    const uint8_t *r = v->reg;
    int h = sms_vdp_height(s);
    /* the name table: 32 x 28 at register 2 bits 1-3; the taller modes 32 x 32 at bits 2-3 | $0700 */
    unsigned names = h == 192 ? (r[2] & 0x0E) << 10 : ((r[2] & 0x0C) << 10) | 0x0700;
    unsigned rows = h == 192 ? 224 : 256;
    int hscroll = (r[0] & 0x40) && line < 16 ? 0 : r[8]; /* the top two rows keep still sideways */
    for (int x = 0; x < 256; x++) {
        int vscroll = (r[0] & 0x80) && x >= 192 ? 0 : r[9]; /* the right eight columns keep still up and down */
        unsigned bx = (unsigned)(x - hscroll) & 0xFF, by = (unsigned)(line + vscroll) % rows;
        unsigned at = names + (by >> 3) * 64 + (bx >> 3) * 2;
        unsigned entry = v->vram[at & 0x3FFF] | v->vram[(at + 1) & 0x3FFF] << 8;
        unsigned row = (entry & 0x400) ? 7 - (by & 7) : by & 7;
        unsigned col = (entry & 0x200) ? 7 - (bx & 7) : bx & 7;
        const uint8_t *p = &v->vram[((entry & 0x1FF) * 32 + row * 4) & 0x3FFF];
        unsigned bit = 7 - col;
        unsigned c = (p[0] >> bit & 1) | (p[1] >> bit & 1) << 1 | (p[2] >> bit & 1) << 2 | (p[3] >> bit & 1) << 3;
        idx[x] = (uint8_t)(c | ((entry & 0x800) ? 16 : 0));
        v->prio[x] = (entry & 0x1000) && c;
    }
}

/* The line's mode 4 sprites over idx[]: the attribute table at register 5 (Y at +n, X and the pattern at +$80 + 2n),
 * Y = $D0 ends the list in the 192-line mode; a sprite starts on the line after its Y; the first eight of a line are
 * drawn and a ninth sets the overflow flag; two opaque sprite pixels meeting set the collision flag; the lower
 * number in front; behind a priority tile's pixel that is not colour 0. Register 6 bit 2 picks patterns 256-511,
 * register 1 bit 1 8 x 16 (the pattern's bit 0 ignored), bit 0 doubles every sprite (the 315-5246), register 0
 * bit 3 moves them 8 pixels left. */
static void mode4_sprites(sms_t *s, int line, uint8_t idx[256]) {
    sms_vdp_t *v = &s->vdp;
    const uint8_t *r = v->reg;
    unsigned sat = (r[5] & 0x7E) << 7;
    int zoom = r[1] & 1, tall = r[1] & 2, size = (tall ? 16 : 8) << zoom;
    bool end_marker = sms_vdp_height(s) == 192;
    uint8_t drawn[256] = {0};
    int count = 0;
    for (int n = 0; n < 64; n++) {
        unsigned y = v->vram[sat + n];
        if (end_marker && y == 0xD0) break;
        unsigned row = (unsigned)(line - (int)y - 1) & 0xFF;
        if (row >= (unsigned)size) continue;
        if (++count > 8) {
            v->status |= 0x40;
            break;
        }
        int x = v->vram[sat + 0x80 + n * 2] - ((r[0] & 8) ? 8 : 0);
        unsigned pattern = v->vram[sat + 0x81 + n * 2] | ((r[6] & 4) ? 0x100 : 0);
        if (tall) pattern &= ~1u;
        row >>= zoom;
        const uint8_t *p = &v->vram[(pattern * 32 + row * 4) & 0x3FFF]; /* a 8 x 16 sprite's second row of 8 follows */
        for (int i = 0; i < 8 << zoom; i++) {
            int px = x + i;
            if (px < 0 || px > 255) continue;
            unsigned bit = 7 - (i >> zoom);
            unsigned c = (p[0] >> bit & 1) | (p[1] >> bit & 1) << 1 | (p[2] >> bit & 1) << 2 | (p[3] >> bit & 1) << 3;
            if (!c) continue;
            if (drawn[px]) {
                v->status |= 0x20;
                continue;
            }
            drawn[px] = 1;
            if (!v->prio[px]) idx[px] = (uint8_t)(16 | c);
        }
    }
}

void sms_vdp_draw_line(sms_t *s, int line) {
    sms_vdp_t *v = &s->vdp;
    int h = sms_vdp_height(s);
    /* the picture the app gets: 192 lines (a taller picture's middle ones); the Game Gear's 160 x 144 window */
    int top = h == 192 ? 0 : h == 224 ? 16 : 24, x0 = 0, width = 256;
    if (s->console == SMS_CONSOLE_GG) top = 24, x0 = 48, width = 160;
    int y = line - top;
    uint8_t idx[256];
    uint8_t backdrop = (uint8_t)(16 | (v->reg[7] & 15));
    if (s->console != SMS_CONSOLE_SG && (v->reg[0] & 0x04) && (v->reg[1] & 0x40)) {
        mode4_line(s, line, idx); /* every line of the picture, shown or not: the sprite flags come from all */
        mode4_sprites(s, line, idx);
        if (v->reg[0] & 0x20)
            for (int x = 0; x < 8; x++) idx[x] = backdrop, v->prio[x] = 0; /* the left column blank */
    } else {
        for (int x = 0; x < 256; x++) idx[x] = backdrop, v->prio[x] = 0; /* shortcut: the legacy modes come in Task 9 */
    }
    if (y < 0 || y >= sms_height(s)) return;
    uint16_t *out = &s->frame[y * width];
    for (int x = 0; x < width; x++) out[x] = colour(s, idx[x0 + x]);
}
