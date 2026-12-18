/* The picture chip's registers and memory ports, $2100-$213F. Sources: SNESdev wiki, "PPU registers"; fullsnes,
 * "SNES PPU Video Memory (VRAM)", "SNES PPU Sprites (OBJs)" (OAMADD, OAMDATA), "SNES PPU Color Palette Memory (CGRAM)",
 * "SNES PPU BG Control" (the scroll registers' latches), "SNES PPU Rotation/Scaling" (mode 7's latch, the multiplier),
 * "SNES PPU Timers and Status" ($2137, $213C-$213F). */
#include <string.h>

#include "snes_internal.h"

void snes_ppu_reset(snes_t *s) {
    memset(&s->ppu, 0, sizeof s->ppu); /* VRAM, CGRAM and OAM power on as $00 (Task 1's pattern) */
    s->ppu.inidisp = 0x80;             /* forced blank until the game turns the picture on */
}

/* VMAIN bits 2-3: the address's low 8, 9 or 10 bits rotated left by 3 (for 2, 4 and 8 bpp tiles). */
static uint16_t vram_word(const snes_ppu_t *p) {
    uint16_t a = p->vaddr & 0x7FFF;
    switch (p->vmain >> 2 & 3) {
    case 1: return (uint16_t)((a & 0x7F00) | (a & 0x1F) << 3 | (a >> 5 & 7));
    case 2: return (uint16_t)((a & 0x7E00) | (a & 0x3F) << 3 | (a >> 6 & 7));
    case 3: return (uint16_t)((a & 0x7C00) | (a & 0x7F) << 3 | (a >> 7 & 7));
    default: return a;
    }
}

static void vram_step(snes_ppu_t *p) {
    static const uint8_t steps[4] = {1, 32, 128, 128};
    p->vaddr = (uint16_t)(p->vaddr + steps[p->vmain & 3]);
}

static void vram_prefetch(snes_ppu_t *p) {
    uint16_t w = vram_word(p);
    p->vbuf = (uint16_t)(p->vram[w * 2] | p->vram[w * 2 + 1] << 8);
}

/* OAM bytes 512 and up are the high table, its 32 bytes repeated up to the address's end (1,023). */
static uint8_t *oam_byte(snes_ppu_t *p) {
    return &p->oam[p->oam_addr & 0x200 ? 0x200 | (p->oam_addr & 0x1F) : p->oam_addr];
}

static void mode7_mpy(snes_ppu_t *p) {
    p->mpy = (int16_t)p->m7[0] * (int8_t)(p->m7[1] >> 8);
}

void snes_ppu_write(snes_t *s, uint8_t reg, uint8_t v) {
    snes_ppu_t *p = &s->ppu;
    switch (reg) {
    case 0x00: p->inidisp = v; break;
    case 0x01: p->obsel = v; break;
    case 0x02:
    case 0x03:
        if (reg == 2) p->oam_reload = (uint16_t)((p->oam_reload & 0x200) | v << 1);
        else p->oam_reload = (uint16_t)((p->oam_reload & 0x1FE) | (v & 1) << 9), p->oam_prio = v & 0x80;
        p->oam_addr = p->oam_reload;
        break;
    case 0x04:
        /* The low table takes a word at a time: the even byte waits in the latch. */
        if (p->oam_addr & 0x200) *oam_byte(p) = v;
        else if (!(p->oam_addr & 1)) p->oam_latch = v;
        else p->oam[p->oam_addr - 1] = p->oam_latch, p->oam[p->oam_addr] = v;
        p->oam_addr = (p->oam_addr + 1) & 0x3FF;
        break;
    case 0x05: p->bgmode = v; break;
    case 0x06:
        p->mosaic = v;
        p->mos_start = s->io.v + 1; /* the vertical count starts again on the next line */
        break;
    case 0x07: case 0x08: case 0x09: case 0x0A: p->bgsc[reg - 7] = v; break;
    case 0x0B: case 0x0C: p->bgnba[reg - 0x0B] = v; break;
    case 0x0D: case 0x0F: case 0x11: case 0x13: {
        /* BGnHOFS: (v << 8) | (latch & ~7) | (old >> 8 & 7); $210D is also M7HOFS. */
        uint16_t *h = &p->hofs[(reg - 0x0D) >> 1];
        *h = (uint16_t)(v << 8 | (p->ofs_latch & ~7) | (*h >> 8 & 7));
        p->ofs_latch = v;
        if (reg == 0x0D) p->m7hofs = (uint16_t)(v << 8 | p->m7_latch), p->m7_latch = v;
        break;
    }
    case 0x0E: case 0x10: case 0x12: case 0x14:
        p->vofs[(reg - 0x0E) >> 1] = (uint16_t)(v << 8 | p->ofs_latch);
        p->ofs_latch = v;
        if (reg == 0x0E) p->m7vofs = (uint16_t)(v << 8 | p->m7_latch), p->m7_latch = v;
        break;
    case 0x15: p->vmain = v; break;
    case 0x16: p->vaddr = (uint16_t)((p->vaddr & 0xFF00) | v), vram_prefetch(p); break;
    case 0x17: p->vaddr = (uint16_t)((p->vaddr & 0x00FF) | v << 8), vram_prefetch(p); break;
    case 0x18:
    case 0x19: {
        bool high = reg == 0x19;
        p->vram[vram_word(p) * 2 + high] = v;
        if (high == (bool)(p->vmain & 0x80)) vram_step(p);
        break;
    }
    case 0x1A: p->m7sel = v; break;
    case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20:
        p->m7[reg - 0x1B] = (uint16_t)(v << 8 | p->m7_latch);
        p->m7_latch = v;
        if (reg <= 0x1C) mode7_mpy(p);
        break;
    case 0x21: p->cg_addr = v, p->cg_high = false; break;
    case 0x22:
        if (!p->cg_high) p->cg_latch = v;
        else p->cgram[p->cg_addr * 2] = p->cg_latch, p->cgram[p->cg_addr * 2 + 1] = v & 0x7F, p->cg_addr++;
        p->cg_high = !p->cg_high;
        break;
    case 0x23: p->w12sel = v; break;
    case 0x24: p->w34sel = v; break;
    case 0x25: p->wobjsel = v; break;
    case 0x26: case 0x27: case 0x28: case 0x29: p->wh[reg - 0x26] = v; break;
    case 0x2A: p->wbglog = v; break;
    case 0x2B: p->wobjlog = v; break;
    case 0x2C: p->tm = v; break;
    case 0x2D: p->ts = v; break;
    case 0x2E: p->tmw = v; break;
    case 0x2F: p->tsw = v; break;
    case 0x30: p->cgwsel = v; break;
    case 0x31: p->cgadsub = v; break;
    case 0x32:
        for (int c = 0; c < 3; c++)
            if (v & 0x20 << c) p->coldata[c] = v & 0x1F;
        break;
    case 0x33:
        /* SETINI: bit 0 interlace, 1 OBJ interlace, 2 overscan (239 lines), 3 pseudo hi-res, 6 EXTBG. */
        p->setini = v;
        s->io.interlace = v & 1;
        s->io.overscan = v & 4;
        snes_timing_changed(s);
        break;
    default: break;
    }
}

uint8_t snes_ppu_read(snes_t *s, uint8_t reg) {
    snes_ppu_t *p = &s->ppu;
    uint8_t v;
    switch (reg) {
    case 0x34: case 0x35: case 0x36: return p->mdr1 = (uint8_t)(p->mpy >> (reg - 0x34) * 8);
    case 0x37: /* SLHV: latches the counters when WRIO bit 7 is set; the CPU's open bus */
        if (s->io.wrio & 0x80) snes_latch_counters(s);
        return s->mdr;
    case 0x38:
        v = *oam_byte(p);
        p->oam_addr = (p->oam_addr + 1) & 0x3FF;
        return p->mdr1 = v;
    case 0x39:
    case 0x3A: {
        /* The buffer's byte; the incrementing byte refills the buffer from the address before it steps. */
        bool high = reg == 0x3A;
        v = (uint8_t)(p->vbuf >> high * 8);
        if (high == (bool)(p->vmain & 0x80)) vram_prefetch(p), vram_step(p);
        return p->mdr1 = v;
    }
    case 0x3B:
        v = p->cg_high ? (uint8_t)((p->cgram[p->cg_addr * 2 + 1] & 0x7F) | (p->mdr2 & 0x80)) : p->cgram[p->cg_addr * 2];
        if (p->cg_high) p->cg_addr++;
        p->cg_high = !p->cg_high;
        return p->mdr2 = v;
    case 0x3C:
    case 0x3D: {
        /* OPHCT / OPVCT: the latched counter, low byte then bit 8 (the rest open bus). */
        bool *hi = reg == 0x3C ? &p->hct_high : &p->vct_high;
        uint16_t c = reg == 0x3C ? s->io.lat_h : s->io.lat_v;
        v = *hi ? (uint8_t)((c >> 8 & 1) | (p->mdr2 & 0xFE)) : (uint8_t)c;
        *hi = !*hi;
        return p->mdr2 = v;
    }
    case 0x3E: /* STAT77: time over, range over, PPU1 version 1 */
        return p->mdr1 = (uint8_t)(p->time_over << 7 | p->range_over << 6 | (p->mdr1 & 0x10) | 1);
    case 0x3F: /* STAT78: field, the latch flag, PAL, PPU2 version 3; resets both flip-flops */
        v = (uint8_t)(s->io.field << 7 | s->io.latched << 6 | (p->mdr2 & 0x20) | (s->tv == SNES_PAL) << 4 | 3);
        if (s->io.wrio & 0x80) s->io.latched = false;
        p->hct_high = p->vct_high = false;
        return p->mdr2 = v;
    default:
        return s->mdr; /* the write-only registers: the CPU's open bus (the few that give PPU1's are not modelled) */
    }
}

void snes_ppu_vblank(snes_t *s) {
    if (!(s->ppu.inidisp & 0x80)) s->ppu.oam_addr = s->ppu.oam_reload;
}
