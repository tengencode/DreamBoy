/* The SA-1: a second 65816 (the template's second instance) on its own view of the cartridge, caught up to the CPU's
 * clock like the Super FX. Sources: fullsnes, "SNES Cart SA-1" (memory map, the Super MMC bank registers, interrupt
 * and control); VitorVilela7's SNES SA-1 doc (bus widths and base speeds) and SNES Speed Test README (the speeds
 * measured by where each processor runs).
 *
 * The cartridge by side (fullsnes): banks $00-$3F / $80-$BF hold the registers at $2200-$23FF, I-RAM at $3000-$37FF,
 * one 8 KiB block of BW-RAM at $6000-$7FFF (BMAPS for the CPU, BMAP for the SA-1) and the ROM at $8000-$FFFF in four
 * 1 MiB areas ($00-$1F CXB, $20-$3F DXB, $80-$9F EXB, $A0-$BF FXB); banks $C0-$FF the same four blocks whole;
 * $40-$4F BW-RAM, mirrored by its size. The SA-1 also has I-RAM at $0000-$07FF and the bitmap view of BW-RAM in
 * $60-$6F (the 21b plan's choice of banks), and no WRAM.
 *
 * Write protection (fullsnes, "SA-1 Memory Control"): a BW-RAM write needs its side's enable (SBWE / CBWE bit 7)
 * unless it lies past the protected area, the first 256 << BWPA bytes (decided in the plan: the area counts for both
 * sides); an I-RAM write needs its side's bit for that 256-byte block (SIWP / CIWP). A refused write changes nothing.
 *
 * The bitmap view (fullsnes): each address of $60-$6F is one pixel of BW-RAM, 4 or 2 bits by BBF, the first pixel in
 * a byte's low bits; a read gives the pixel (the high bits 0, decided here: fullsnes does not know), a write changes
 * only its bits. BMAP bit 7 puts 8 KiB of that view at the SA-1's $6000.
 *
 * The waiting model (the 21b plan, from the Speed Test's table): an SA-1 cycle inside the chip or in I-RAM is 2
 * master clocks, a ROM byte 2, a BW-RAM byte 4; while the CPU is on the same memory a ROM byte is 4, a BW-RAM byte 8
 * and an I-RAM byte 6. The CPU is "on" the memory its program counter is in, or its running DMA's A-bus address,
 * looked at once per catch-up. */
#include <string.h>

#include "snes_internal.h"

static inline bool is_iram(unsigned off) {
    return off < 0x800 || (off >= 0x3000 && off < 0x3800);
}

static snes_page_t mem(uint8_t kind, uint8_t *base, uint32_t lin, uint32_t mask) {
    uint32_t m = mask < 0x1FFF ? mask : 0x1FFF; /* RAM smaller than a page repeats inside it */
    return (snes_page_t){base + (lin & mask & ~m), (uint16_t)m, kind};
}

/* One cartridge page (bank b, offset off) as the CPU sees it, or as the SA-1 does (own). The CPU's BW-RAM pages
 * have no pointer: every access goes through snes_sa1_cpu_read / write. On the SA-1's side SNES_PG_SA1 is the bitmap
 * view and SNES_PG_IO the two low pages, served by the address (I-RAM, the registers). */
snes_page_t snes_sa1_page(snes_t *s, unsigned b, unsigned off, bool own) {
    const snes_sa1_t *c = &s->sa1;
    const snes_page_t open = {NULL, 0, SNES_PG_OPEN}, chip = {NULL, 0, SNES_PG_SA1}, io = {NULL, 0, SNES_PG_IO};
    if (!(b & 0x40)) {
        if (off >= 0x8000) {
            /* Bit 7 clear keeps the LoROM area on its own block: 0, 1 in $00-$3F, 2, 3 in $80-$BF (fullsnes). */
            unsigned area = (b >> 5 & 1) | (b >> 7) << 1;
            unsigned block = c->mmc[area] & 0x80 ? c->mmc[area] & 7u : area;
            return mem(SNES_PG_ROM, s->rom, block << 20 | (b & 0x1Fu) << 15 | (off & 0x7FFF), s->rom_mask);
        }
        if (off < 0x6000) return own && off < 0x4000 ? io : open;
        if (!s->sram) return open;
        if (!own || (c->bmap & 0x80)) return chip;
        return mem(SNES_PG_SRAM, s->sram, (c->bmap & 0x7Fu) << 13, s->sram_mask);
    }
    if (b >= 0xC0) return mem(SNES_PG_ROM, s->rom, (c->mmc[b >> 4 & 3] & 7u) << 20 | (b & 0xFu) << 16 | off, s->rom_mask);
    if (!s->sram) return open;
    if (b >= 0x40 && b < 0x50) return own ? mem(SNES_PG_SRAM, s->sram, (b & 0xFu) << 16 | off, s->sram_mask) : chip;
    return own && b >= 0x60 && b < 0x70 ? chip : open;
}

void snes_sa1_map(snes_t *s) {
    for (unsigned b = 0; b < 0x100; b++)
        for (unsigned off = 0; off < 0x10000; off += 0x2000) s->sa1_page[b << 3 | off >> 13] = snes_sa1_page(s, b, off, true);
}

/* BW-RAM writes: the offset from its start (before its size folds it) against the protected area. */
static inline bool bw_writable(const snes_t *s, uint32_t lin, uint8_t enable) {
    return (enable & 0x80) || (lin & 0x3FFFF) >= 256u << (s->sa1.bwpa & 0x0F);
}

/* The SA-1's address in banks $40-$6F, or in its $6000 window, as a BW-RAM offset or a pixel number. */
static inline uint32_t own_lin(const snes_t *s, uint32_t a) {
    return a & 0x400000 ? a & 0xFFFFF : (s->sa1.bmap & 0x7Fu) << 13 | (a & 0x1FFF);
}

/* A pixel of the bitmap view: its byte in BW-RAM, its shift and mask. */
static inline uint32_t pixel(const snes_t *s, uint32_t n, unsigned *shift, unsigned *mask) {
    bool two = s->sa1.bbf & 0x80;
    *shift = two ? (n & 3) * 2 : (n & 1) * 4;
    *mask = two ? 3 : 15;
    return n >> (two ? 2 : 1);
}

uint8_t snes_sa1_bus_read(snes_t *s, uint32_t a) {
    snes_sa1_t *c = &s->sa1;
    const snes_page_t *pg = &s->sa1_page[a >> 13];
    unsigned off = a & 0xFFFF, shift, mask;
    if (pg->p) return c->mdr = pg->p[a & pg->mask];
    if (pg->kind == SNES_PG_CHEAT) { /* a page with a cheat's read patch: always memory underneath */
        const uint8_t *at = s->sa1_cheat_page[a >> 13].p + (a & s->sa1_cheat_page[a >> 13].mask);
        return c->mdr = snes_cheat_patch(s, at, a, *at);
    }
    if (pg->kind == SNES_PG_IO) {
        if (is_iram(off)) return c->mdr = c->iram[off & 0x7FF];
        if (off >= 0x2200 && off < 0x2400) return c->mdr = snes_sa1_io_read(s, (uint16_t)off);
    } else if (pg->kind == SNES_PG_SA1) {
        uint32_t byte = pixel(s, own_lin(s, a), &shift, &mask);
        return c->mdr = s->sram[byte & s->sram_mask] >> shift & mask;
    }
    return c->mdr;
}

void snes_sa1_bus_write(snes_t *s, uint32_t a, uint8_t v) {
    snes_sa1_t *c = &s->sa1;
    const snes_page_t *pg = &s->sa1_page[a >> 13];
    unsigned off = a & 0xFFFF, shift, mask;
    c->mdr = v;
    if (pg->kind == SNES_PG_CHEAT) pg = &s->sa1_cheat_page[a >> 13]; /* writes reach the memory underneath */
    if (pg->kind == SNES_PG_SRAM) {
        if (!bw_writable(s, own_lin(s, a), c->cbwe)) return;
        pg->p[a & pg->mask] = v;
        s->save_dirty = true;
    } else if (pg->kind == SNES_PG_SA1) {
        uint32_t byte = pixel(s, own_lin(s, a), &shift, &mask);
        if (!bw_writable(s, byte, c->cbwe)) return;
        uint8_t *p = &s->sram[byte & s->sram_mask];
        *p = (uint8_t)((*p & ~(mask << shift)) | (v & mask) << shift);
        s->save_dirty = true;
    } else if (pg->kind == SNES_PG_IO) {
        if (is_iram(off)) {
            if (c->ciwp >> (off >> 8 & 7) & 1) c->iram[off & 0x7FF] = v;
        } else if (off >= 0x2200 && off < 0x2400) {
            snes_sa1_io_write(s, (uint16_t)off, v);
        }
    }
}

/* One access of the SA-1's processor: its time first, by what the address is. */
static inline void access_time(snes_t *s, uint32_t a) {
    const snes_page_t *pg = &s->sa1_page[a >> 13];
    if (pg->kind == SNES_PG_CHEAT) pg = &s->sa1_cheat_page[a >> 13];
    s->sa1.clock += pg->kind != SNES_PG_IO || is_iram(a & 0xFFFF) ? s->sa1_cost[pg->kind] : 2;
}

static inline uint8_t cpu_rd(snes_t *s, uint32_t a) {
    access_time(s, a);
    return snes_sa1_bus_read(s, a);
}

static inline void cpu_wr(snes_t *s, uint32_t a, uint8_t v) {
    access_time(s, a);
    snes_sa1_bus_write(s, a, v);
}

/* The lines as the registers have them now. */
static inline void poll(snes_t *s) {
    s->sa1.cpu.irq_line = (s->sa1.cfr & s->sa1.cie & 0xE0) != 0;
}

/* fullsnes: CRV, CNV and CIV always replace the ROM's reset, NMI and IRQ vectors on the SA-1's side. */
static inline uint16_t vec(const snes_t *s, uint16_t vector, uint16_t read) {
    (void)read;
    return vector == 0xFFFC ? s->sa1.crv : (vector | 0x10) == 0xFFFA ? s->sa1.cnv : s->sa1.civ;
}

#define W65_FN(name) sa1_##name
#define W65_CTX snes_t
#define W65_REGS(c) ((c)->sa1.cpu)
#define W65_READ(c, addr) cpu_rd((c), (addr))
#define W65_WRITE(c, addr, v) cpu_wr((c), (addr), (v))
#define W65_IDLE(c) ((c)->sa1.clock += 2)
#define W65_POLL(c) poll(c)
#define W65_VEC(c, vector, value) vec((c), (vector), (value))
#include "w65816.h"
#undef W65_FN
#undef W65_CTX
#undef W65_REGS
#undef W65_READ
#undef W65_WRITE
#undef W65_IDLE
#undef W65_POLL

/* The access times for this catch-up, by the memory the CPU is on. */
static void look(snes_t *s) {
    uint8_t *cost = s->sa1_cost;
    memset(cost, 2, sizeof s->sa1_cost);
    cost[SNES_PG_SRAM] = cost[SNES_PG_SA1] = 4; /* BW-RAM, plain and through the bitmap view */
    uint32_t a;
    if (s->dma.active) {
        const snes_dma_ch_t *ch = &s->dma.ch[__builtin_ctz(s->dma.active)];
        a = (uint32_t)ch->a1b << 16 | ch->a1t;
    } else if (s->cpu.stp || s->cpu.wai) {
        return;
    } else {
        a = (uint32_t)s->cpu.pbr << 16 | s->cpu.pc;
    }
    uint8_t kind = s->cheat_page[a >> 13].kind;
    if (kind == SNES_PG_ROM) cost[SNES_PG_ROM] = 4;
    else if (kind == SNES_PG_SA1) cost[SNES_PG_SRAM] = cost[SNES_PG_SA1] = 8;
    else if (kind == SNES_PG_IO && (a & 0xFFFF) >= 0x3000 && (a & 0xFFFF) < 0x3800) cost[SNES_PG_IO] = 6;
}

void snes_sa1_reset(snes_t *s) {
    snes_sa1_t *c = &s->sa1;
    memset(c, 0, sizeof *c);
    c->ccnt = 0x20; /* fullsnes: held in reset until the CPU clears the bit */
    c->bwpa = 0xFF; /* fullsnes: all of BW-RAM protected */
    c->tm_next = UINT64_MAX;
    for (uint8_t i = 0; i < 4; i++) c->mmc[i] = i;
    c->cpu.s = 0x01FF;
}

void snes_sa1_start(snes_t *s) {
    s->sa1.clock = s->clock; /* (back from a DMA's end, perhaps: the timer's next IRQ is planned from here) */
    snes_sa1_timer_plan(s);
    look(s);
    sa1_reset(s);
}

/* An NMI is the rise of its flag AND its enable; the IRQ line is a level. */
void snes_sa1_irq_update(snes_t *s) {
    snes_sa1_t *c = &s->sa1;
    uint8_t nmi = c->cfr & c->cie & 0x10;
    if (nmi && !c->nmi_line) c->cpu.nmi_edge = true;
    c->nmi_line = nmi;
    poll(s);
}

bool snes_sa1_irq(const snes_t *s, uint64_t *at) {
    *at = s->sa1.irq_at;
    return s->sa1.cpu_line != 0;
}

/* The timer reached its target: the flag (whatever CIE says), and the next time. */
static void timer_due(snes_t *s) {
    s->sa1.cfr |= 0x40;
    s->sa1.tm_next += s->sa1.tm_period;
    snes_sa1_irq_update(s);
}

void snes_sa1_run(snes_t *s, uint64_t until) {
    snes_sa1_t *c = &s->sa1;
    while (c->clock >= c->tm_next) timer_due(s); /* (a DMA started from the CPU's side moved the clock on) */
    if (c->clock >= until) return;
    if (c->ccnt & 0x60) { /* held in reset, or waiting: its clock follows the CPU's (the timer counts on: decided
                             here, fullsnes does not know) */
        c->clock = until;
        while (c->tm_next <= until) timer_due(s);
        return;
    }
    look(s);
    while (c->clock < until) {
        if (!sa1_step(s)) c->clock = c->tm_next < until ? c->tm_next : until; /* WAI with no line raised, or STP */
        while (c->clock >= c->tm_next) timer_due(s);
    }
}

/* BW-RAM from the CPU's side: banks $40-$4F, and BMAPS's block at $6000-$7FFF. */
static inline uint32_t cpu_lin(const snes_t *s, uint32_t a) {
    return a & 0x400000 ? a & 0xFFFFF : (s->sa1.bmaps & 0x1Fu) << 13 | (a & 0x1FFF);
}

uint8_t snes_sa1_cpu_read(snes_t *s, uint32_t a) {
    snes_sa1_run(s, s->clock);
    if (s->sa1.cc1) return snes_sa1_conv1(s, cpu_lin(s, a)); /* character conversion type 1: tiles, not the bitmap */
    return s->sram[cpu_lin(s, a) & s->sram_mask];
}

void snes_sa1_cpu_write(snes_t *s, uint32_t a, uint8_t v) {
    snes_sa1_run(s, s->clock);
    uint32_t lin = cpu_lin(s, a);
    if (!bw_writable(s, lin, s->sa1.sbwe)) return;
    s->sram[lin & s->sram_mask] = v;
    s->save_dirty = true;
}

/* A chunk from a file someone else made. Refused: the lines that follow from the flags when they do not, a
 * conversion state the chip cannot be in, and clocks out of step - the chip's at most a DMA's length (65,535 bytes of
 * 4 clocks) and a few instructions ahead of the machine's and at most a frame behind, the IRQ's and the timer's start
 * not after it. Everything else is masked where it is used (addresses, counts, modes), and the timer's next IRQ is
 * worked out again after the load. */
bool snes_sa1_state_ok(const snes_t *s, const uint8_t *chunk, uint64_t clock) {
    (void)s;
    snes_sa1_t c;
    memcpy(&c, chunk, sizeof c);
    return c.cpu_line == (c.sfr & c.sie & 0xA0) && c.nmi_line == (c.cfr & c.cie & 0x10) && c.cc1 <= 1 &&
           c.cc2_row <= 15 && c.clock <= clock + 65535 * 4 + 4096 && clock <= c.clock + 500000 && c.irq_at <= c.clock &&
           c.tm_base <= c.clock;
}

void snes_sa1_state_loaded(snes_t *s) {
    snes_sa1_timer_plan(s);
}
