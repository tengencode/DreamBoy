/* Lines, frames and the events inside a line. Sources: SNESdev wiki, "Timing" (1,364 master clocks a line; 1,360 for
 * V = 240 of every other NTSC frame without interlace, 1,368 for V = 311 of every other PAL frame with it; 262 / 312
 * lines, one more every other frame with interlace; the 40-clock refresh pause; VBlank from V = 225, or 240 with
 * overscan); fullsnes, "SNES PPU Interrupts" (the NMI flag, the H / V IRQ, the automatic joypad reading from H = 32.5
 * for 4,224 clocks); anomie's timing notes (dots 323 and 327 last 6 clocks, the other 338 dots 4). The clocks of the
 * refresh (538) and NMI (dot 0.5) come from the plan, to be checked against the test ROMs (Task 8). */
#include "snes_internal.h"

enum { REFRESH_AT = 538, REFRESH_CLOCKS = 40, NMI_AT = 2, JOY_AT = 130, JOY_CLOCKS = 4224 };
/* HDMA (plan 21a Task 9): the set-up at V = 0, clock 24; a visible line's transfers at clock 1,104, in its HBlank. */
enum { HDMA_INIT_AT = 24, HDMA_AT = 1104 };
/* The draw point (plan 21a Task 10): clock 88, dot 22, where the picture's left edge begins (SNESdev wiki, "Timing").
 * A line is drawn from the registers as they stand then: after the previous line's HDMA and HBlank writes. */
enum { DRAW_AT = 88 };

static int vblank_line(const snes_t *s) {
    return s->io.overscan ? 240 : 225;
}

static int lines_in_frame(const snes_t *s) {
    return (s->tv == SNES_PAL ? 312 : 262) + (s->io.interlace && !s->io.field);
}

static uint16_t line_len(const snes_t *s) {
    if (s->tv == SNES_NTSC && s->io.v == 240 && !s->io.interlace && s->io.field) return 1360;
    if (s->tv == SNES_PAL && s->io.v == 311 && s->io.interlace && s->io.field) return 1368;
    return 1364;
}

/* The clock within the line at which dot h begins. */
static int dot_clock(const snes_t *s, int h) {
    if (s->io.line_len == 1360 || h <= 323) return h * 4;
    return h * 4 + (h <= 327 ? 2 : 4);
}

int snes_hdot(const snes_t *s) {
    int off = (int)(s->clock - s->io.line_start);
    if (off >= s->io.line_len) off = s->io.line_len - 1;
    if (s->io.line_len == 1360 || off < 1292) return off / 4;
    if (off < 1298) return 323;
    if (off < 1310) return (off - 2) / 4;
    if (off < 1316) return 327;
    return (off - 4) / 4;
}

/* Where in this line the H / V IRQ fires, or -1: NMITIMEN bits 4-5 = 1 at dot HTIME of every line, 2 at dot 0 of
 * line VTIME, 3 at dot HTIME of line VTIME. */
static int irq_offset(const snes_t *s) {
    int mode = s->io.nmitimen >> 4 & 3;
    if (!mode || ((mode & 2) && s->io.v != s->io.vtime)) return -1;
    int h = mode == 2 ? 0 : s->io.htime;
    if (h > (s->io.line_len == 1368 ? 340 : 339)) return -1;
    return dot_clock(s, h);
}

static void plan(snes_t *s) {
    snes_io_t *io = &s->io;
    int best = io->line_len, at[7] = {REFRESH_AT, -1, -1, irq_offset(s), -1, -1, -1};
    if (io->v >= 1 && io->v < vblank_line(s)) at[6] = DRAW_AT;
    if (io->v == vblank_line(s)) at[1] = NMI_AT, at[2] = JOY_AT;
    if (s->dma.hdmaen) {
        if (io->v == 0) at[4] = HDMA_INIT_AT;
        if (io->v < vblank_line(s)) at[5] = HDMA_AT;
    }
    for (int i = 0; i < 7; i++)
        if (at[i] > io->done && at[i] < best) best = at[i];
    io->next_event = io->line_start + (uint64_t)best;
}

static void new_line(snes_t *s) {
    snes_io_t *io = &s->io;
    snes_apu_run(s); /* the sound processor catches up at each line's end, and the cartridge's chip */
    if (s->coproc) snes_coproc_run(s, s->clock);
    io->line_start += io->line_len;
    if (++io->v >= lines_in_frame(s)) {
        /* No VBlank line this frame (overscan switched on before line 225, off again after it): the frame ends here. */
        if (io->vblank_frame != io->frames) io->frame_ready = true;
        io->v = 0;
        io->field = !io->field;
        io->frames++;
        io->rdnmi = false; /* the NMI flag drops at VBlank's end */
    }
    io->line_len = line_len(s);
    io->done = -1;
    if (io->v == vblank_line(s)) {
        io->frame_ready = true;
        io->vblank_frame = io->frames;
        snes_ppu_vblank(s);
    }
}

static void auto_joypad(snes_t *s) {
    snes_io_t *io = &s->io;
    io->joy[0] = s->pad; /* port 2: a pad with nothing pressed */
    io->joy[1] = io->joy[2] = io->joy[3] = 0;
    io->shift[0] = io->shift[1] = 0xFFFF; /* both shifted out */
    io->joy_until = io->next_event + JOY_CLOCKS;
}

void snes_sync(snes_t *s) {
    snes_io_t *io = &s->io;
    while (s->clock >= io->next_event) {
        int x = (int)(io->next_event - io->line_start);
        if (x >= io->line_len) {
            new_line(s);
        } else {
            if (x == REFRESH_AT) s->clock += REFRESH_CLOCKS; /* the CPU waits; an instruction across it is longer */
            if (io->v == vblank_line(s) && x == NMI_AT) {
                io->rdnmi = true;
                if (io->nmitimen & 0x80) io->nmi_pending = true, io->nmi_at = io->next_event;
            }
            if (io->v == vblank_line(s) && x == JOY_AT && (io->nmitimen & 1)) auto_joypad(s);
            if (x == irq_offset(s) && !io->timeup) io->timeup = true, io->irq_at = io->next_event;
            if (x == DRAW_AT && io->v >= 1 && io->v < vblank_line(s)) snes_ppu_draw_line(s, io->v);
            if (s->dma.hdmaen && x == HDMA_INIT_AT && io->v == 0) snes_hdma_init(s);
            if (s->dma.hdmaen && x == HDMA_AT && io->v < vblank_line(s)) snes_hdma_line(s);
            io->done = (int16_t)x;
        }
        plan(s);
    }
}

void snes_timing_changed(snes_t *s) {
    int now = (int)(s->clock - s->io.line_start); /* the events up to now have run: a dot already passed waits */
    if (now > s->io.done) s->io.done = (int16_t)now;
    plan(s);
}

void snes_timing_reset(snes_t *s) {
    s->io.line_start = 0;
    s->io.v = 0;
    s->io.line_len = line_len(s);
    s->io.done = -1;
    plan(s);
}

void snes_latch_counters(snes_t *s) {
    s->io.lat_h = (uint16_t)snes_hdot(s);
    s->io.lat_v = s->io.v;
    s->io.latched = true;
}

/* HVBJOY: bit 7 VBlank, bit 6 HBlank (dots 274 to 0, anomie's notes), bit 0 the automatic reading. */
uint8_t snes_hvbjoy(snes_t *s) {
    int h = snes_hdot(s);
    return (uint8_t)((s->io.v >= vblank_line(s)) << 7 | (h >= 274 || h < 1) << 6 | (s->clock < s->io.joy_until));
}
