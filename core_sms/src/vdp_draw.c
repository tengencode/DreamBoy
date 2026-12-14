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

void sms_vdp_draw_line(sms_t *s, int line) {
    sms_vdp_t *v = &s->vdp;
    int h = sms_vdp_height(s);
    /* the picture the app gets: 192 lines (a taller picture's middle ones); the Game Gear's 160 x 144 window */
    int top = h == 192 ? 0 : h == 224 ? 16 : 24, x0 = 0, width = 256;
    if (s->console == SMS_CONSOLE_GG) top = 24, x0 = 48, width = 160;
    int y = line - top;
    if (y < 0 || y >= sms_height(s)) return;
    uint8_t idx[256];
    uint8_t backdrop = (uint8_t)(16 | (v->reg[7] & 15));
    if (s->console != SMS_CONSOLE_SG && (v->reg[0] & 0x04) && (v->reg[1] & 0x40)) {
        mode4_line(s, line, idx);
        if (v->reg[0] & 0x20)
            for (int x = 0; x < 8; x++) idx[x] = backdrop, v->prio[x] = 0; /* the left column blank */
    } else {
        for (int x = 0; x < 256; x++) idx[x] = backdrop, v->prio[x] = 0; /* shortcut: the legacy modes come in Task 9 */
    }
    uint16_t *out = &s->frame[y * width];
    for (int x = 0; x < width; x++) out[x] = colour(s, idx[x0 + x]);
}
