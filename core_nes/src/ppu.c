/* The picture chip (2C02), dot by dot (NESdev wiki: "PPU registers", "PPU scrolling", "PPU frame timing", "PPU
 * rendering", "PPU memory map", "NMI", "Open bus behavior"). nes_tick runs 3 dots before each CPU cycle's bus
 * access, so a register access sees the chip as it is after the cycle's last dot.
 *
 * Here: the registers, the address space, VBlank and the NMI with the $2002 read races, the odd frame's skipped dot,
 * the scroll counters (t copied into v, coarse X / Y steps) and the background's fetches, shift registers and
 * pixels. Sprites come in Task 6. */
#include <string.h>

#include "nes_internal.h"

enum { CTRL_INC32 = 0x04, CTRL_BG_1000 = 0x10, CTRL_NMI = 0x80 };
enum { MASK_GREY = 0x01, MASK_BG_LEFT = 0x02, MASK_BG = 0x08, MASK_RENDER = 0x18, MASK_EMPHASIS = 0xE0 };
enum { STATUS_VBL = 0x80 };

/* --- The address space ------------------------------------------------------------------------------------------ */

static uint32_t nametable_at(const nes_t *n, uint16_t addr) {
    uint32_t table = addr >> 10 & 3, page;
    switch (n->mirroring) {
    case MIRROR_H: page = table >> 1; break;
    case MIRROR_V: page = table & 1; break;
    case MIRROR_SINGLE0: page = 0; break;
    case MIRROR_SINGLE1: page = 1; break;
    default: page = table; break; /* four-screen: the cartridge's own 2 KiB as tables 2 and 3 */
    }
    return page << 10 | (addr & 0x3FF);
}

static unsigned palette_at(uint16_t addr) {
    unsigned i = addr & 0x1F;
    return (i & 0x13) == 0x10 ? i & 0x0F : i; /* $3F10 / 14 / 18 / 1C are $3F00 / 04 / 08 / 0C */
}

uint8_t nes_ppu_peek(const nes_t *n, uint16_t addr) {
    addr &= 0x3FFF;
    if (addr < 0x2000) return nes_cart_chr_read(n, addr);
    if (addr < 0x3F00) return n->ppu.ciram[nametable_at(n, addr)];
    return n->ppu.palette[palette_at(addr)];
}

static void mem_write(nes_t *n, uint16_t addr, uint8_t v) {
    addr &= 0x3FFF;
    if (addr < 0x2000) nes_cart_chr_write(n, addr, v);
    else if (addr < 0x3F00) n->ppu.ciram[nametable_at(n, addr)] = v;
    else n->ppu.palette[palette_at(addr)] = v & 0x3F;
}

/* --- Scroll counters (v = yyy NN YYYYY XXXXX: fine Y, nametable, coarse Y, coarse X) -------------------------- */

static void step_x(nes_ppu_t *p) {
    if ((p->v & 0x1F) == 31) p->v = (uint16_t)((p->v & ~0x1F) ^ 0x0400);
    else p->v++;
}

static void step_y(nes_ppu_t *p) {
    if ((p->v & 0x7000) != 0x7000) {
        p->v += 0x1000;
        return;
    }
    p->v &= (uint16_t)~0x7000;
    unsigned y = p->v >> 5 & 31;
    if (y == 29) y = 0, p->v ^= 0x0800;
    else if (y == 31) y = 0;
    else y++;
    p->v = (uint16_t)((p->v & ~0x03E0) | y << 5);
}

static bool rendering(const nes_t *n) {
    return n->ppu.mask & MASK_RENDER;
}

/* Rendering on, on a line that fetches: the visible lines and the pre-render line. */
static bool fetching(const nes_t *n) {
    const nes_ppu_t *p = &n->ppu;
    return rendering(n) && (p->line < 240 || p->line == nes_regions[n->run_timing].lines - 1);
}

/* --- Open bus --------------------------------------------------------------------------------------------------- */

static uint8_t latch(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    uint64_t decay = nes_regions[n->run_timing].cpu_hz * 6ull / 10; /* about 600 ms */
    for (int b = 0; b < 8; b++)
        if (n->cycles - p->latch_at[b] >= decay) p->latch &= (uint8_t)~(1 << b);
    return p->latch;
}

/* The bits in `driven` take v's values and are refreshed; the rest is open bus. Returns the value read. */
static uint8_t drive(nes_t *n, uint8_t v, uint8_t driven) {
    nes_ppu_t *p = &n->ppu;
    p->latch = (uint8_t)((latch(n) & ~driven) | (v & driven));
    for (int b = 0; b < 8; b++)
        if (driven >> b & 1) p->latch_at[b] = n->cycles;
    return p->latch;
}

/* --- Registers -------------------------------------------------------------------------------------------------- */

static void update_nmi(nes_t *n) {
    nes_cpu_set_nmi(n, (n->ppu.status & STATUS_VBL) && (n->ppu.ctrl & CTRL_NMI));
}

/* A $2007 access moves v: by 1 or 32, or, while the chip is fetching, by its own coarse X and Y steps. */
static void data_step(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    if (fetching(n)) {
        step_x(p);
        step_y(p);
    } else {
        p->v = (uint16_t)((p->v + (p->ctrl & CTRL_INC32 ? 32 : 1)) & 0x7FFF);
    }
}

uint8_t nes_ppu_read(nes_t *n, uint16_t addr) {
    nes_ppu_t *p = &n->ppu;
    uint8_t v;
    switch (addr & 7) {
    case 2:
        v = drive(n, p->status, 0xE0);
        /* The race (NESdev wiki, "NMI"): one dot before the flag's dot it reads clear and the flag never comes this
         * frame. On the dot or one after it reads set and clears it before the CPU looked at the NMI line. */
        if (p->line == 241 && p->dot == 1) p->no_vbl = true;
        p->status &= (uint8_t)~STATUS_VBL;
        p->w = false;
        update_nmi(n);
        return v;
    case 4:
        /* While the chip clears its secondary OAM (dots 1-64 of a line it fetches), reads see $FF. */
        v = fetching(n) && p->line != nes_regions[n->run_timing].lines - 1 && p->dot >= 1 && p->dot <= 64
                ? 0xFF
                : p->oam[p->oam_addr];
        return drive(n, v, 0xFF);
    case 7:
        if ((p->v & 0x3FFF) >= 0x3F00) {
            v = drive(n, nes_ppu_peek(n, p->v), 0x3F); /* the palette at once, 6 bits */
            p->buffer = nes_ppu_peek(n, (uint16_t)(p->v - 0x1000)); /* the nametable byte under it */
        } else {
            v = drive(n, p->buffer, 0xFF);
            p->buffer = nes_ppu_peek(n, p->v);
        }
        data_step(n);
        return v;
    default:
        return latch(n); /* write-only */
    }
}

void nes_ppu_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_ppu_t *p = &n->ppu;
    drive(n, v, 0xFF);
    switch (addr & 7) {
    case 0:
        p->ctrl = v;
        p->t = (uint16_t)((p->t & ~0x0C00) | (v & 3) << 10);
        update_nmi(n);
        break;
    case 1: p->mask = v; break;
    case 3: p->oam_addr = v; break;
    case 4:
        if (fetching(n)) { /* the write is lost; OAMADDR's sprite number moves on */
            p->oam_addr += 4;
            break;
        }
        if ((p->oam_addr & 3) == 2) v &= 0xE3; /* a sprite's byte 2 has no bits 2-4 */
        p->oam[p->oam_addr++] = v;
        break;
    case 5:
        if (!p->w) {
            p->t = (uint16_t)((p->t & ~0x001F) | v >> 3);
            p->x = v & 7;
        } else {
            p->t = (uint16_t)((p->t & ~0x73E0) | (v & 7) << 12 | (v >> 3) << 5);
        }
        p->w = !p->w;
        break;
    case 6:
        if (!p->w) {
            p->t = (uint16_t)((p->t & 0x00FF) | (v & 0x3F) << 8);
        } else {
            p->t = (uint16_t)((p->t & 0x7F00) | v);
            p->v = p->t;
        }
        p->w = !p->w;
        break;
    case 7:
        mem_write(n, p->v, v);
        data_step(n);
        break;
    }
}

/* --- The background (NESdev wiki: "PPU rendering") -------------------------------------------------------------- */

/* One dot of the 8-dot fetch pipeline (dots 1-256, and the next line's first two tiles at 321-336): the name, the
 * attribute, the low and the high pattern byte, two dots each. The shift registers move one bit a dot and take the
 * fetched tile into their low byte at dots 9, 17 ... 257, 329 and 337. */
static void bg_fetch(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    unsigned d = p->dot;
    if ((d >= 2 && d <= 257) || (d >= 322 && d <= 337)) {
        p->bg_lo <<= 1, p->bg_hi <<= 1, p->at_lo <<= 1, p->at_hi <<= 1;
        if ((d & 7) == 1) {
            p->bg_lo |= p->pt_lo, p->bg_hi |= p->pt_hi;
            p->at_lo |= p->at & 1 ? 0xFF : 0, p->at_hi |= p->at & 2 ? 0xFF : 0;
        }
    }
    if (!((d >= 1 && d <= 256) || (d >= 321 && d <= 336))) return;
    uint16_t v = p->v, pattern = (uint16_t)((p->ctrl & CTRL_BG_1000) << 8 | p->nt << 4 | v >> 12);
    switch (d & 7) {
    case 2: p->nt = nes_ppu_peek(n, (uint16_t)(0x2000 | (v & 0x0FFF))); break;
    case 4: /* one byte per 4x4 tiles; the tile's quadrant picks its 2 bits */
        p->at = nes_ppu_peek(n, (uint16_t)(0x23C0 | (v & 0x0C00) | (v >> 4 & 0x38) | (v >> 2 & 0x07))) >>
                    ((v >> 4 & 4) | (v & 2)) & 3;
        break;
    case 6: p->pt_lo = nes_ppu_peek(n, pattern); break;
    case 0: p->pt_hi = nes_ppu_peek(n, (uint16_t)(pattern + 8)); break;
    }
}

/* The pixel of dot x + 1 on a visible line. Rendering off: the backdrop, or the palette entry v points at. */
static void draw(nes_t *n, unsigned x) {
    nes_ppu_t *p = &n->ppu;
    unsigned colour;
    if (!rendering(n)) {
        colour = p->palette[(p->v & 0x3F00) == 0x3F00 ? palette_at(p->v) : 0];
    } else {
        unsigned px = 0, bit = 15u - p->x;
        if ((p->mask & MASK_BG) && (x >= 8 || (p->mask & MASK_BG_LEFT))) {
            px = (p->bg_lo >> bit & 1) | (p->bg_hi >> bit & 1) << 1;
            if (px) px |= ((p->at_lo >> bit & 1) | (p->at_hi >> bit & 1) << 1) << 2;
        }
        colour = p->palette[px]; /* 0: the backdrop */
    }
    if (p->mask & MASK_GREY) colour &= 0x30;
    if (p->line >= 8 && p->line < 8 + NES_HEIGHT) /* the shown picture cuts 8 lines at the top and the bottom */
        n->frame[(p->line - 8) * NES_WIDTH + x] = nes_palette[(p->mask & MASK_EMPHASIS) << 1 | colour];
}

/* --- Dots ------------------------------------------------------------------------------------------------------- */

void nes_ppu_dot(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    uint16_t pre = (uint16_t)(nes_regions[n->run_timing].lines - 1);
    if (fetching(n)) bg_fetch(n);
    if (p->line < 240 && p->dot >= 1 && p->dot <= 256) draw(n, p->dot - 1u);
    if (fetching(n)) {
        unsigned d = p->dot;
        if (((d >= 1 && d <= 256) || (d >= 321 && d <= 336)) && !(d & 7)) step_x(p);
        if (d == 256) step_y(p);
        if (d == 257) p->v = (uint16_t)((p->v & ~0x041F) | (p->t & 0x041F));
        if (p->line == pre && d >= 280 && d <= 304) p->v = (uint16_t)((p->v & ~0x7BE0) | (p->t & 0x7BE0));
    }
    if (p->dot == 1) {
        if (p->line == 241) {
            if (!p->no_vbl) p->status |= STATUS_VBL;
            p->no_vbl = false;
            update_nmi(n);
        } else if (p->line == pre) {
            p->status = 0; /* VBlank, sprite 0 hit, overflow */
            update_nmi(n);
        }
    }
    /* The odd frame's pre-render line ends one dot early with rendering on (NTSC only), as it was while dot 338
     * ran: a $2001 write after that is too late (ppu_vbl_nmi's 10-even_odd_timing). */
    if (p->line == pre && p->dot == 338) p->skip = p->odd && rendering(n) && n->run_timing == NES_NTSC;
    bool skip = p->line == pre && p->dot == 339 && p->skip;
    if (++p->dot <= 340 && !skip) return;
    p->dot = 0;
    if (++p->line == 240) {
        p->frames++;
        p->frame_ready = true;
    } else if (p->line > pre) {
        p->line = 0;
        p->odd = !p->odd;
    }
}

void nes_ppu_reset(nes_t *n, bool power) {
    nes_ppu_t *p = &n->ppu;
    if (power) {
        memset(p, 0, sizeof *p);
        return;
    }
    /* The reset button (NESdev wiki, "PPU power up state"): VBlank, OAM, the palette and the position stay. */
    p->ctrl = p->mask = 0;
    p->w = false;
    p->t = 0;
    p->x = 0;
    p->buffer = 0;
    p->odd = false;
    update_nmi(n);
}
