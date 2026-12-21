/* The SA-1's registers at $2200-$23FF, from the CPU's side and from the SA-1's (fullsnes, "SNES Cart SA-1 I/O Map",
 * "... Interrupt/Control", "... Timer", "... Memory Control"). Each write register belongs to one side; the other
 * side's write does nothing. The CPU reads only SFR ($2300) and the version; the rest is its open bus.
 *
 * Messages and interrupts: CCNT's low nibble shows in the SA-1's CFR and SCNT's in the CPU's SFR. CCNT bits 4 and 7
 * set the SA-1's NMI and IRQ flags, SCNT bit 7 the CPU's IRQ flag; a flag stays until the other side clears it (CIC,
 * SIC) and reaches the processor only through its enable (CIE, SIE).
 *
 * The timer: a counter of dots (4 master clocks each) from the last write of CTR, on the SA-1's own clock. H/V mode
 * counts 341 dots a line and the TV system's lines; linear mode is one 18-bit count, H its low 9 bits and V its high
 * 9 (the plan's choice: fullsnes does not know its clock). Its IRQ comes when the enabled counters are at HCNT / VCNT
 * (V alone: at the line's first dot), so it is periodic: every line, every frame, or every 512 / 262,144 dots.
 *
 * The maths unit (fullsnes, "SA-1 Arithmetic Maths"): a write of MB's high byte starts the operation MCNT names and
 * the result is in MR at once (decided in the plan: the 5 or 6 cycles it takes are not modelled). Multiply: signed
 * 16 x 16, 32 bits. Divide: a signed dividend by an unsigned divisor, a signed quotient and a remainder that is
 * never negative; by 0 both are 0. Sum: each product added to a signed 40-bit total, OF set once it leaves 40 bits.
 * A write of MCNT with bit 1 set clears the total (and OF: decided here, fullsnes does not know when it clears).
 * Decided here where fullsnes says only "destroyed": MB reads as 0 to the next operation, MA too after a division;
 * the reserved mode 3 adds like mode 2; a product's fifth byte is 0.
 *
 * The bit reader (fullsnes, "SA-1 Variable-Length Bit Processing", which marks it unverified): the write of VDA's
 * last byte puts it at that address's first bit; VDP is the 16 bits from there, the lowest bit of the lowest byte
 * first; it moves on by VBD's length (0 = 16) at each write of VBD in fixed mode, or after each read of VDP's high
 * byte in auto-increment mode. The address is one of the SA-1's own map (the plan's choice; fullsnes guesses a ROM
 * offset); only memory is read there, anything else gives 0. */
#include "snes_internal.h"

#define SA1_VERSION 0x01 /* $230E: fullsnes knows one chip version and not its number; decided here */

static inline void lo(uint16_t *r, uint8_t v) {
    *r = (uint16_t)((*r & 0xFF00) | v);
}

static inline void hi(uint16_t *r, uint8_t v) {
    *r = (uint16_t)((*r & 0x00FF) | v << 8);
}

/* The IRQ line to the CPU: its flags AND its enables; it rose at `now`. */
void snes_sa1_cpu_line(snes_t *s, uint64_t now) {
    snes_sa1_t *c = &s->sa1;
    uint8_t line = c->sfr & c->sie & 0xA0;
    if (line && !c->cpu_line) c->irq_at = now;
    c->cpu_line = line;
}

void snes_sa1_timer_plan(snes_t *s) {
    snes_sa1_t *c = &s->sa1;
    bool linear = c->tmc & 0x80;
    uint32_t hmax = linear ? 512 : 341, vmax = linear ? 512 : s->tv == SNES_PAL ? 312 : 262;
    uint32_t period = c->tmc & 2 ? hmax * vmax : hmax;
    uint32_t first = (c->tmc & 2 ? c->vcnt * hmax : 0) + (c->tmc & 1 ? c->hcnt : 0);
    c->tm_next = UINT64_MAX;
    c->tm_period = period * 4;
    /* Nothing enabled, or a target the counter never reaches. */
    if (!(c->tmc & 3) || ((c->tmc & 1) && c->hcnt >= hmax) || ((c->tmc & 2) && c->vcnt >= vmax)) return;
    uint64_t at = c->tm_base + (uint64_t)first * 4;
    if (at <= c->clock) at += ((c->clock - at) / c->tm_period + 1) * c->tm_period;
    c->tm_next = at;
}

static void maths_run(snes_sa1_t *c) {
    int32_t a = (int16_t)c->ma;
    if (c->mcnt & 2) {
        int64_t sum = (int64_t)(c->mr << 24) >> 24; /* the 40-bit total, sign-extended */
        sum += (int64_t)a * (int16_t)c->mb;
        if (sum >= (int64_t)1 << 39 || sum < -((int64_t)1 << 39)) c->of = 0x80;
        c->mr = (uint64_t)sum & 0xFFFFFFFFFFull;
    } else if (c->mcnt & 1) {
        int32_t b = c->mb, q = 0, r = 0;
        if (b) {
            q = a / b, r = a % b;
            if (r < 0) r += b, q--;
        }
        c->mr = (uint16_t)q | (uint32_t)(uint16_t)r << 16;
        c->ma = 0;
    } else {
        c->mr = (uint32_t)(a * (int16_t)c->mb);
    }
    c->mb = 0;
}

/* A byte of the SA-1's map for the bit reader and the DMA: memory only, no register is touched. */
uint8_t snes_sa1_peek(const snes_t *s, uint32_t a) {
    const snes_page_t *pg = &s->sa1_cheat_page[(a & 0xFFFFFF) >> 13]; /* (without the cheats' patches) */
    return pg->p ? pg->p[a & pg->mask] : 0;
}

static uint16_t vdp(const snes_t *s) {
    uint32_t a = s->sa1.vpos >> 3;
    uint32_t v = snes_sa1_peek(s, a) | snes_sa1_peek(s, a + 1) << 8 | (uint32_t)snes_sa1_peek(s, a + 2) << 16;
    return (uint16_t)(v >> (s->sa1.vpos & 7));
}

static inline void bits_advance(snes_sa1_t *c) {
    c->vpos = (c->vpos + ((c->vbd - 1u) & 15) + 1) & 0x7FFFFFF;
}

uint8_t snes_sa1_reg_read(snes_t *s, uint16_t off) {
    const snes_sa1_t *c = &s->sa1;
    if (off >= 0x3000) return c->iram[off & 0x7FF];
    if (off == 0x2300) return (uint8_t)((c->scnt & 0x5F) | c->sfr); /* SFR: the message, the vector bits, the flags */
    if (off == 0x230E) return SA1_VERSION;
    return s->mdr;
}

/* CDMA, SDA and DDA are written from both sides (fullsnes); true when off was one of them. */
static bool shared_write(snes_t *s, uint16_t off, uint8_t v, uint64_t now) {
    snes_sa1_t *c = &s->sa1;
    unsigned shift = (off - 0x2232u) % 3 * 8;
    if (off == 0x2231) {
        c->cdma = v;
        if (v & 0x80) c->cc1 = 0; /* type 1 ends */
    } else if (off >= 0x2232 && off <= 0x2234) {
        c->sda = (c->sda & ~(0xFFu << shift)) | (uint32_t)v << shift;
    } else if (off >= 0x2235 && off <= 0x2237) {
        c->dda = (c->dda & ~(0xFFu << shift)) | (uint32_t)v << shift;
        if (off != 0x2235) snes_sa1_dda_written(s, off == 0x2237, now);
    } else {
        return false;
    }
    return true;
}

void snes_sa1_reg_write(snes_t *s, uint16_t off, uint8_t v) {
    snes_sa1_t *c = &s->sa1;
    if (off >= 0x3000) {
        if (c->siwp >> (off >> 8 & 7) & 1) c->iram[off & 0x7FF] = v;
        return;
    }
    if (shared_write(s, off, v, s->clock)) return;
    switch (off) {
    case 0x2200: { /* CCNT: the message, NMI, reset, wait, IRQ */
        uint8_t old = c->ccnt;
        c->ccnt = v;
        c->cfr |= v & 0x90;
        if ((old & 0x20) && !(v & 0x20)) snes_sa1_start(s);
        snes_sa1_irq_update(s);
    } break;
    case 0x2201: /* SIE */
        c->sie = v;
        snes_sa1_cpu_line(s, s->clock);
        break;
    case 0x2202: /* SIC */
        c->sfr &= (uint8_t)~(v & 0xA0);
        snes_sa1_cpu_line(s, s->clock);
        break;
    case 0x2203: lo(&c->crv, v); break;
    case 0x2204: hi(&c->crv, v); break;
    case 0x2205: lo(&c->cnv, v); break;
    case 0x2206: hi(&c->cnv, v); break;
    case 0x2207: lo(&c->civ, v); break;
    case 0x2208: hi(&c->civ, v); break;
    case 0x2220: case 0x2221: case 0x2222: case 0x2223: /* CXB-FXB: both processors' ROM changes at once */
        if (c->mmc[off & 3] == v) break;
        c->mmc[off & 3] = v;
        snes_bus_map(s);
        break;
    case 0x2224: c->bmaps = v; break;
    case 0x2226: c->sbwe = v; break;
    case 0x2228: c->bwpa = v; break;
    case 0x2229: c->siwp = v; break;
    default: break;
    }
}

uint8_t snes_sa1_io_read(snes_t *s, uint16_t off) {
    snes_sa1_t *c = &s->sa1;
    switch (off) {
    case 0x2301: return (uint8_t)((c->ccnt & 0x0F) | c->cfr); /* CFR */
    case 0x2302: { /* HCR: reading its low byte latches both counters */
        uint64_t dots = (c->clock - c->tm_base) / 4;
        bool linear = c->tmc & 0x80;
        c->lat_h = (uint16_t)(linear ? dots & 0x1FF : dots % 341);
        c->lat_v = (uint16_t)(linear ? dots >> 9 & 0x1FF : dots / 341 % (s->tv == SNES_PAL ? 312u : 262u));
        return (uint8_t)c->lat_h;
    }
    case 0x2303: return c->lat_h >> 8;
    case 0x2304: return (uint8_t)c->lat_v;
    case 0x2305: return c->lat_v >> 8;
    case 0x2306: case 0x2307: case 0x2308: case 0x2309: case 0x230A: return (uint8_t)(c->mr >> (off - 0x2306) * 8);
    case 0x230B: return c->of;
    case 0x230C: return (uint8_t)vdp(s);
    case 0x230D: {
        uint8_t v = vdp(s) >> 8;
        if (c->vbd & 0x80) bits_advance(c);
        return v;
    }
    case 0x230E: return SA1_VERSION;
    default: return c->mdr;
    }
}

void snes_sa1_io_write(snes_t *s, uint16_t off, uint8_t v) {
    snes_sa1_t *c = &s->sa1;
    if (shared_write(s, off, v, c->clock)) return;
    if (off >= 0x2240 && off < 0x2250) {
        snes_sa1_brf_write(s, off & 15, v);
        return;
    }
    switch (off) {
    case 0x2209: /* SCNT: the message, the CPU's vector choice (cpu.c), its IRQ */
        c->scnt = v;
        c->sfr |= v & 0x80;
        snes_sa1_cpu_line(s, c->clock);
        break;
    case 0x220A: /* CIE */
        c->cie = v;
        snes_sa1_irq_update(s);
        break;
    case 0x220B: /* CIC */
        c->cfr &= (uint8_t)~(v & 0xF0);
        snes_sa1_irq_update(s);
        break;
    case 0x220C: lo(&c->snv, v); break;
    case 0x220D: hi(&c->snv, v); break;
    case 0x220E: lo(&c->siv, v); break;
    case 0x220F: hi(&c->siv, v); break;
    case 0x2210: c->tmc = v, snes_sa1_timer_plan(s); break;
    case 0x2211: c->tm_base = c->clock, snes_sa1_timer_plan(s); break; /* CTR: the count starts again */
    case 0x2212: lo(&c->hcnt, v), snes_sa1_timer_plan(s); break;
    case 0x2213: hi(&c->hcnt, v & 1), snes_sa1_timer_plan(s); break;
    case 0x2214: lo(&c->vcnt, v), snes_sa1_timer_plan(s); break;
    case 0x2215: hi(&c->vcnt, v & 1), snes_sa1_timer_plan(s); break;
    case 0x2225: /* BMAP: the SA-1's block at $6000 */
        /* Only its 128 window pages change. None carries a cheat's mark (the SA-1's table is marked by ROM bytes),
         * so both of its tables take the new page. */
        if (c->bmap == v) break;
        c->bmap = v;
        for (unsigned b = 0; b < 0xC0; b += b == 0x3F ? 0x41 : 1)
            s->sa1_page[b << 3 | 3] = s->sa1_cheat_page[b << 3 | 3] = snes_sa1_page(s, b, 0x6000, true);
        break;
    case 0x2227: c->cbwe = v; break;
    case 0x222A: c->ciwp = v; break;
    case 0x2230: /* DCNT: a new set-up; only type 1 stays on through it */
        c->dcnt = v;
        if ((v & 0x30) != 0x30) c->cc1 = 0;
        c->cc2_row = 0;
        break;
    case 0x2238: lo(&c->dtc, v); break;
    case 0x2239: hi(&c->dtc, v); break;
    case 0x223F: c->bbf = v; break;
    case 0x2250: /* MCNT */
        c->mcnt = v & 3;
        if (v & 2) c->mr = 0, c->of = 0;
        break;
    case 0x2251: lo(&c->ma, v); break;
    case 0x2252: hi(&c->ma, v); break;
    case 0x2253: lo(&c->mb, v); break;
    case 0x2254: hi(&c->mb, v), maths_run(c); break;
    case 0x2258: /* VBD */
        c->vbd = v;
        if (!(v & 0x80)) bits_advance(c);
        break;
    case 0x2259: c->vda = (c->vda & 0xFFFF00) | v; break;
    case 0x225A: c->vda = (c->vda & 0xFF00FF) | (uint32_t)v << 8; break;
    case 0x225B:
        c->vda = (c->vda & 0x00FFFF) | (uint32_t)v << 16;
        c->vpos = c->vda << 3;
        break;
    default: break;
    }
}
