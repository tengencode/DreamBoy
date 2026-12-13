/* The picture chip (2C02), dot by dot (NESdev wiki: "PPU registers", "PPU scrolling", "PPU frame timing", "PPU
 * rendering", "PPU memory map", "NMI", "Open bus behavior"). nes_tick runs 3 dots before each CPU cycle's bus
 * access, so a register access sees the chip as it is after the cycle's last dot.
 *
 * Here: the registers, the address space, VBlank and the NMI with the $2002 read races, the odd frame's skipped dot,
 * the scroll counters (t copied into v, coarse X / Y steps) and the background's fetches, shift registers and
 * pixels, and the sprites: secondary OAM, the evaluation with its overflow bug, the fetches, priority and sprite 0
 * hit. */
#include <string.h>

#include "nes_internal.h"

enum { CTRL_INC32 = 0x04, CTRL_SPR_1000 = 0x08, CTRL_BG_1000 = 0x10, CTRL_SPR16 = 0x20, CTRL_NMI = 0x80 };
enum { MASK_GREY = 0x01, MASK_BG_LEFT = 0x02, MASK_SPR_LEFT = 0x04, MASK_BG = 0x08, MASK_SPR = 0x10,
       MASK_RENDER = 0x18, MASK_EMPHASIS = 0xE0 };
enum { STATUS_OVERFLOW = 0x20, STATUS_HIT = 0x40, STATUS_VBL = 0x80 };
enum { SPR_BEHIND = 0x20, SPR_ZERO = 0x40 }; /* spr_line's flags beside the palette index */

/* --- The address space ------------------------------------------------------------------------------------------ */

static uint32_t nametable_at(const nes_t *n, uint16_t addr) {
    /* by mirror_t: H, V, one screen low / high, four-screen (the cartridge's own 2 KiB as tables 2 and 3) */
    static const uint8_t pages[5][4] = {{0, 0, 1, 1}, {0, 1, 0, 1}, {0, 0, 0, 0}, {1, 1, 1, 1}, {0, 1, 2, 3}};
    return (uint32_t)pages[n->mirroring][addr >> 10 & 3] << 10 | (addr & 0x3FF);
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

/* The chip's address bus shows v while it is not fetching (the cartridge sees it: $2006 / $2007 can clock MMC3). */
static void bus_v(nes_t *n) {
    n->ppu.bus = n->ppu.v & 0x3FFF;
    nes_mapper_ppu_addr(n, n->ppu.bus, n->cycles);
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
        bus_v(n);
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
        /* While the chip renders, reads see its OAM bus: $FF while it clears secondary OAM (dots 1-64 of a visible
         * line), then what the evaluation (65-256) and the sprite fetches (257-320) read. */
        if (fetching(n) && p->dot >= 1 && p->dot <= 320 && (p->line < 240 || p->dot >= 257))
            v = p->dot <= 64 ? 0xFF : p->oam_bus;
        else
            v = p->oam[p->oam_addr];
        return drive(n, v, 0xFF);
    case 7: {
        uint8_t old = p->buffer;
        if ((p->v & 0x3FFF) >= 0x3F00) {
            v = drive(n, nes_ppu_peek(n, p->v), 0x3F); /* the palette at once, 6 bits */
            p->buffer = nes_ppu_peek(n, (uint16_t)(p->v - 0x1000)); /* the nametable byte under it */
        } else {
            v = drive(n, n->cycles == p->read_at + 1 ? p->buffer_old : p->buffer, 0xFF); /* double_2007_read */
            p->buffer = nes_ppu_peek(n, p->v);
        }
        p->buffer_old = old;
        p->read_at = n->cycles;
        data_step(n);
        return v;
    }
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
            if (!fetching(n)) bus_v(n);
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

/* The rendering's reads take two dots: the address goes out on the chip's bus on the first (the cartridge sees it
 * there: MMC3 counts A12 rises), the byte comes on the second. */
static void addr_out(nes_t *n, uint16_t addr) {
    n->ppu.bus = addr;
    if (n->info.mapper == 4) nes_mapper_ppu_addr(n, addr, nes_cycle_of_dot(n, n->ppu_clock));
}

static uint8_t fetch(const nes_t *n) {
    return nes_ppu_peek(n, n->ppu.bus);
}

/* One dot of the 8-dot fetch pipeline (dots 1-256, and the next line's first two tiles at 321-336): the name, the
 * attribute, the low and the high pattern byte, two dots each. The shift registers move one bit a dot and take the
 * fetched tile into their low byte at dots 9, 17 ... 257, 329 and 337. */
static inline __attribute__((always_inline)) void bg_fetch(nes_t *n, unsigned d) { /* d: 1-257 or 321-337 */
    nes_ppu_t *p = &n->ppu;
    if (d != 1 && d != 321) {
        p->bg_lo <<= 1, p->bg_hi <<= 1, p->at_lo <<= 1, p->at_hi <<= 1;
        if ((d & 7) == 1) {
            p->bg_lo |= p->pt_lo, p->bg_hi |= p->pt_hi;
            p->at_lo |= p->at & 1 ? 0xFF : 0, p->at_hi |= p->at & 2 ? 0xFF : 0;
        }
        if (d == 257 || d == 337) return;
    }
    uint16_t v = p->v;
    switch (d & 7) {
    case 1: addr_out(n, (uint16_t)(0x2000 | (v & 0x0FFF))); break;
    case 2: p->nt = fetch(n); break;
    case 3: addr_out(n, (uint16_t)(0x23C0 | (v & 0x0C00) | (v >> 4 & 0x38) | (v >> 2 & 0x07))); break;
    case 4: p->at = fetch(n) >> ((v >> 4 & 4) | (v & 2)) & 3; break; /* one byte per 4x4 tiles: the quadrant's bits */
    case 5: addr_out(n, (uint16_t)((p->ctrl & CTRL_BG_1000) << 8 | p->nt << 4 | v >> 12)); break;
    case 6: p->pt_lo = fetch(n); break;
    case 7: addr_out(n, (uint16_t)(p->bus + 8)); break;
    case 0: p->pt_hi = fetch(n); break;
    }
}

/* --- Sprites (NESdev wiki: "PPU sprite evaluation", "PPU OAM", "PPU sprite priority") ---------------------------- */

static bool in_range(const nes_ppu_t *p, uint8_t y) {
    return (unsigned)(p->line - y) < (p->ctrl & CTRL_SPR16 ? 16u : 8u);
}

/* OAMADDR is the evaluation's counter (sprite n in bits 2-7, byte m in bits 0-1). True when it ran past OAM's end. */
static bool oam_step(nes_ppu_t *p, unsigned by) {
    unsigned a = p->oam_addr + by;
    p->oam_addr = (uint8_t)a;
    return a > 0xFF;
}

/* Dots 1-256 of a visible line: secondary OAM cleared to $FF (1-64), then the next line's first 8 sprites in OAM
 * order copied into it (65-256: OAM read on odd dots, acted on at even ones). After 8 are found, the Y checks walk
 * n and m together - the hardware's bug: the overflow flag misses some 9th sprites and comes from other bytes. */
static void sprite_eval(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    unsigned d = p->dot;
    if (d <= 64) {
        if (!(d & 1)) p->oam2[(d >> 1) - 1] = 0xFF;
        if (d == 64) p->oam2_i = 0, p->eval = EVAL_Y;
        return;
    }
    if (d & 1) {
        p->oam_bus = p->oam[p->oam_addr];
        return;
    }
    uint8_t b = p->oam_bus;
    switch (p->eval) {
    case EVAL_Y: /* the Y byte is copied either way; only a sprite on the line keeps its place */
        p->oam2[p->oam2_i] = b;
        if (d == 66) p->spr0_next = in_range(p, b);
        if (in_range(p, b)) {
            p->oam2_i++, p->copy = 3, p->eval = EVAL_COPY;
            oam_step(p, 1);
        } else if (oam_step(p, 4)) {
            p->eval = EVAL_DONE;
        }
        break;
    case EVAL_COPY: {
        p->oam2[p->oam2_i++] = b;
        bool end = oam_step(p, 1);
        if (!--p->copy) p->eval = end ? EVAL_DONE : p->oam2_i == 32 ? EVAL_FULL : EVAL_Y;
        break;
    }
    case EVAL_FULL:
        if (in_range(p, b)) {
            p->status |= STATUS_OVERFLOW;
            p->copy = 3, p->eval = EVAL_FULL_COPY;
            oam_step(p, 1);
        } else { /* n and m both step, m without a carry into n */
            bool end = (p->oam_addr & 0xFC) == 0xFC;
            p->oam_addr = (uint8_t)(((p->oam_addr + 4) & 0xFC) | ((p->oam_addr + 1) & 3));
            if (end) p->eval = EVAL_DONE;
        }
        break;
    case EVAL_FULL_COPY: /* the overflowing sprite's other 3 bytes are read; then the evaluation is over */
        oam_step(p, 1);
        if (!--p->copy) p->eval = EVAL_DONE;
        break;
    default: /* reads OAM[n][0] and fails to copy it, to the line's dot 256 */
        oam_step(p, 4);
        break;
    }
}

/* Dots 257-320: one 8-dot slot per sprite of the next line: two nametable reads nobody uses (A12 low: MMC3 sees it),
 * then its two pattern bytes, each address out on the pair's first dot and read on its second.
 * Empty slots fetch tile $FF (the cartridge sees those addresses too). Each sprite's opaque pixels go into spr_line
 * where no earlier slot has one: an earlier sprite wins the pixel even when it is behind the background, which then
 * hides the later one too (the priority quirk). */
static void sprite_fetch(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    unsigned d = p->dot, slot = (d - 257) >> 3, k = (d - 257) & 7;
    const uint8_t *s = &p->oam2[slot * 4];
    p->oam_addr = 0;
    if (d == 257) p->spr_count = p->line < 240 ? p->oam2_i >> 2 : 0; /* the pre-render line: none for line 0 */
    p->oam_bus = s[k < 3 ? k : 3];
    if (k < 4) {
        if (!(k & 1)) addr_out(n, (uint16_t)(0x2000 | (p->v & 0x0FFF))); /* the unused nametable reads */
        return;
    }
    if (k == 5) {
        p->spr_pt = fetch(n);
        return;
    }
    if (k == 6) {
        addr_out(n, (uint16_t)(p->bus + 8));
        return;
    }
    bool real = slot < p->spr_count;
    if (k == 4) {
        unsigned h = p->ctrl & CTRL_SPR16 ? 16 : 8, tile = real ? s[1] : 0xFF;
        unsigned row = real ? (unsigned)(p->line - s[0]) & (h - 1) : 0;
        if (real && (s[2] & 0x80)) row ^= h - 1; /* Y flip; 8x16 swaps the halves too */
        addr_out(n, (uint16_t)(h == 16 ? (tile & 1) << 12 | (tile & 0xFE) << 4 | (row & 8) << 1 | (row & 7)
                                       : (p->ctrl & CTRL_SPR_1000) << 9 | tile << 4 | row));
        return;
    }
    uint8_t lo = p->spr_pt, hi = fetch(n), attr = s[2];
    if (!real) return;
    uint8_t flags = (uint8_t)(0x10 | (attr & 3) << 2 | (attr & 0x20 ? SPR_BEHIND : 0) |
                              (slot == 0 && p->spr0_next ? SPR_ZERO : 0));
    for (unsigned c = 0, x = s[3]; c < 8 && x < 256; c++, x++) {
        unsigned bit = attr & 0x40 ? c : 7 - c, px = (lo >> bit & 1) | (hi >> bit & 1) << 1;
        if (px && !p->spr_line[x]) p->spr_line[x] = (uint8_t)(flags | px);
    }
}

/* The pixel of dot x + 1 on a visible line. Rendering off: the backdrop, or the palette entry v points at. */
static inline __attribute__((always_inline)) void draw(nes_t *n, unsigned x) {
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
        unsigned sp = (p->mask & MASK_SPR) && (x >= 8 || (p->mask & MASK_SPR_LEFT)) ? p->spr_line[x] : 0;
        if ((sp & SPR_ZERO) && px && x != 255) p->status |= STATUS_HIT;
        colour = p->palette[sp && (!px || !(sp & SPR_BEHIND)) ? sp & 0x1F : px]; /* 0: the backdrop */
    }
    if (p->mask & MASK_GREY) colour &= 0x30;
    if (p->line >= 8 && p->line < 8 + NES_HEIGHT) /* the shown picture cuts 8 lines at the top and the bottom */
        n->frame[(p->line - 8) * NES_WIDTH + x] = nes_palette[(p->mask & MASK_EMPHASIS) << 1 | colour];
}

/* --- Dots ------------------------------------------------------------------------------------------------------- */

/* Dot d of a line that fetches (a visible one, or the pre-render line) with rendering on. */
static void fetch_dot(nes_t *n, unsigned d, bool visible) {
    nes_ppu_t *p = &n->ppu;
    if (d == 0 || d >= 338) return;
    if (d <= 256) {
        bg_fetch(n, d);
        if (visible) {
            draw(n, d - 1u);
            sprite_eval(n);
        }
        if (!(d & 7)) step_x(p);
        if (d == 256) step_y(p);
    } else if (d <= 320) {
        if (d == 257) {
            bg_fetch(n, d);
            memset(p->spr_line, 0, sizeof p->spr_line);
        }
        sprite_fetch(n);
        if (d == 257) p->v = (uint16_t)((p->v & ~0x041F) | (p->t & 0x041F));
        if (!visible && d >= 280 && d <= 304) p->v = (uint16_t)((p->v & ~0x7BE0) | (p->t & 0x7BE0));
    } else {
        bg_fetch(n, d);
        if (d == 328 || d == 336) step_x(p);
    }
}

void nes_ppu_dot(nes_t *n) {
    nes_ppu_t *p = &n->ppu;
    n->ppu_clock++;
    unsigned d = p->dot, line = p->line, pre = nes_regions[n->run_timing].lines - 1u;
    if (line < 240 || line == pre) {
        if (rendering(n)) {
            fetch_dot(n, d, line < 240);
        } else {
            if (line < 240 && d >= 1 && d <= 256) draw(n, d - 1u);
            if (d == 257) memset(p->spr_line, 0, sizeof p->spr_line);
        }
    }
    if (d == 1) {
        if (line == 241) {
            if (!p->no_vbl) p->status |= STATUS_VBL;
            p->no_vbl = false;
            update_nmi(n);
        } else if (line == pre) {
            p->status = 0; /* VBlank, sprite 0 hit, overflow */
            update_nmi(n);
        }
    }
    if (++p->dot <= 338) return;
    /* The odd frame's pre-render line ends one dot early with rendering on (NTSC only), as it was while dot 338
     * ran: a $2001 write after that is too late (ppu_vbl_nmi's 10-even_odd_timing). */
    if (d == 338 && line == pre) p->skip = p->odd && rendering(n) && n->run_timing == NES_NTSC;
    bool skip = line == pre && d == 339 && p->skip;
    if (p->dot <= 340 && !skip) return;
    p->dot = 0;
    if (++p->line == 240) {
        p->frames++;
        p->frame_ready = true;
    } else if (p->line > pre) {
        p->line = 0;
        p->odd = !p->odd;
    }
}

/* A batch never holds an event dot (nes.c's horizon), so nothing in it reaches the CPU. */
void nes_ppu_run_to(nes_t *n, uint64_t cycle) {
    if (cycle <= n->ppu_at) return;
    uint64_t dots = nes_dots_through(n, cycle) - nes_dots_through(n, n->ppu_at);
    n->ppu_at = cycle;
    while (dots--) nes_ppu_dot(n);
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
