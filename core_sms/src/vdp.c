/* The picture chip's ports, registers, counters and interrupts. Charles MacDonald, "Sega Master System VDP
 * documentation" (SMS Power!), the 315-5246 (Master System II); the Game Gear's colour latch; the TMS9918 rules for the
 * SG-1000. A line is 228 CPU cycles; everything a line brings (its V counter value, the line counter, the frame flag)
 * happens at its first cycle - our call: the notes give no position within a line. */
#include <string.h>

#include "sms_internal.h"

/* The picture's height: 224 or 240 lines in mode 4 with M2 and M1 / M3 (240 on PAL only), else 192. */
int sms_vdp_height(const sms_t *s) {
    const uint8_t *r = s->vdp.reg;
    if (s->console == SMS_CONSOLE_SG || (r[0] & 0x06) != 0x06) return 192;
    if (r[1] & 0x10) return 224;
    return (r[1] & 0x08) && s->run_tv == SMS_PAL ? 240 : 192;
}

/* The V counter ($7E): the line, until the jump to a value that counts on to $FF on the frame's last line. */
static uint8_t vcounter(const sms_t *s) {
    int h = sms_vdp_height(s), jump, to;
    if (s->run_tv == SMS_PAL) jump = h == 240 ? 267 : h == 224 ? 259 : 243, to = h == 240 ? 0xD2 : h == 224 ? 0xCA : 0xBA;
    else jump = h == 224 ? 235 : 219, to = h == 224 ? 0xE5 : 0xD5;
    int line = s->vdp.line;
    return (uint8_t)(line < jump ? line : to + line - jump);
}

/* The H counter at a cycle of the line: a line is 684 master clocks (3 a CPU cycle), the counter the master clock / 4,
 * shown as $00-$93 then $E9-$FF. A line's first cycle is master clock 638, H counter $F4: FluBBa's VDP test readme
 * ("VCount change at ... HCount 0xF4") and its table of H counter values, which fixes the phase. */
static uint8_t hcounter(uint64_t cycle) {
    unsigned m = (638 + (unsigned)cycle * 3) % 684;
    return (uint8_t)(m < 592 ? m / 4 : 0xE9 + (m - 592) / 4);
}

static void update_irq(sms_t *s) {
    const sms_vdp_t *v = &s->vdp;
    sms_z80_irq(s, ((v->status & 0x80) && (v->reg[1] & 0x20)) || (v->line_pending && (v->reg[0] & 0x10)));
}

void sms_vdp_reset(sms_t *s) {
    memset(&s->vdp, 0, sizeof s->vdp); /* SMS Power!'s BIOS pages list no register values: all 0 */
}

void sms_vdp_line_end(sms_t *s) {
    sms_vdp_t *v = &s->vdp;
    int h = sms_vdp_height(s);
    v->line = (uint16_t)((v->line + 1) % sms_timings[s->run_tv].lines);
    if (v->line == 0) v->vscroll = v->reg[9]; /* MacDonald: register 9 cannot change during the active display */
    if (v->line < h) sms_vdp_draw_line(s, v->line); /* at its start: a change during a line shows from the next */
    if (s->console != SMS_CONSOLE_SG) { /* the line counter: down on lines 0 to h, reloaded on the rest */
        if (v->line > h) v->counter = v->reg[10];
        else if (v->counter-- == 0) v->counter = v->reg[10], v->line_pending = true;
    }
    if (v->line == h + 1) v->status |= 0x80;
    /* the frame is done after the last line the app shows (a taller picture shows its middle 192 lines) */
    if (v->line == (h == 192 ? 192 : h == 224 ? 208 : 216)) v->frame_ready = true, v->frames++;
    update_irq(s);
}

void sms_sync(sms_t *s) {
    while (s->cycles - s->vdp.line_start >= 228) {
        s->vdp.line_start += 228;
        sms_vdp_line_end(s);
    }
    sms_psg_run(s);
}

uint8_t sms_vdp_in(sms_t *s, uint8_t port) {
    sms_vdp_t *v = &s->vdp;
    sms_sync(s);
    switch (port & 0xC1) {
    case 0x40: return vcounter(s);
    case 0x41: return v->hcount;
    case 0x80: {
        uint8_t r = v->buffer;
        v->latch = false;
        v->buffer = v->vram[v->addr];
        v->addr = (v->addr + 1) & 0x3FFF;
        return r;
    }
    default: {
        uint8_t r = v->status;
        v->latch = false;
        v->status &= 0x1F; /* the flags go; the TMS9918's fifth-sprite number stays */
        v->line_pending = false;
        update_irq(s);
        return r;
    }
    }
}

void sms_vdp_out(sms_t *s, uint8_t port, uint8_t b) {
    sms_vdp_t *v = &s->vdp;
    sms_sync(s);
    if (!(port & 1)) { /* data: VRAM, or CRAM by the code; the byte also goes into the read buffer */
        v->latch = false;
        if (v->code == 3 && s->console == SMS_CONSOLE_GG) { /* 12-bit colours: an even address keeps the byte */
            if (v->addr & 1) v->cram[v->addr & 0x3E] = v->cram_latch, v->cram[v->addr & 0x3F] = b & 0x0F;
            else v->cram_latch = b;
        } else if (v->code == 3 && s->console == SMS_CONSOLE_SMS) {
            v->cram[v->addr & 0x1F] = b & 0x3F;
        } else {
            v->vram[v->addr] = b;
        }
        v->buffer = b;
        v->addr = (v->addr + 1) & 0x3FFF;
        return;
    }
    if (!v->latch) { /* the first byte: the address's low byte, at once */
        v->latch = true;
        v->addr = (uint16_t)((v->addr & 0x3F00) | b);
        return;
    }
    v->latch = false;
    v->addr = (uint16_t)((b & 0x3F) << 8 | (v->addr & 0xFF));
    v->code = b >> 6;
    if (v->code == 0) {
        v->buffer = v->vram[v->addr];
        v->addr = (v->addr + 1) & 0x3FFF;
    } else if (v->code == 2) {
        int r = s->console == SMS_CONSOLE_SG ? b & 0x07 : b & 0x0F; /* the TMS9918's register number has 3 bits */
        if (r > 10) return;
        v->reg[r] = (uint8_t)v->addr;
        update_irq(s);
    }
}

void sms_vdp_latch_h(sms_t *s) {
    sms_sync(s);
    s->vdp.hcount = hcounter(s->cycles - s->vdp.line_start);
}
