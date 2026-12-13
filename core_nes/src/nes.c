#include <stdlib.h>
#include <string.h>

#include "nes_internal.h"
#include "rewind_ring.h"

const nes_region_t nes_regions[2] = {
    [NES_NTSC] = {NES_NTSC_CPU_HZ, 59561, 262, 15},
    [NES_PAL] = {NES_PAL_CPU_HZ, 66495, 312, 16},
};

nes_t *nes_create(void) {
    nes_t *n = calloc(1, sizeof(nes_t));
    if (n) nes_apu_init(n);
    return n;
}

void nes_destroy(nes_t *n) {
    if (!n) return;
    nes_cart_free(n);
    rewind_ring_free(n->rewind);
    free(n);
}

nes_err_t nes_load_rom(nes_t *n, const uint8_t *rom, size_t size) {
    nes_err_t err = nes_cart_load(n, rom, size);
    if (err != NES_OK) return err;
    n->ncheats = 0; /* the codes were for the other game */
    nes_reset(n);
    nes_rewind_configure(n, n->rewind_budget, n->rewind_interval); /* the state's size may be another now */
    return NES_OK;
}

void nes_reset(nes_t *n) {
    if (!n->info.prg) return;
    memset(n->ram, 0, sizeof n->ram); /* power-on memory: all zero, the same every time */
    n->open_bus = 0;
    n->cycles = 0;
    n->run_timing = n->timing;
    n->dma_pending = false;
    nes_mapper_reset(n);
    nes_ppu_reset(n, true);
    nes_apu_reset(n, true);
    memset(&n->cpu, 0, sizeof n->cpu);
    n->cpu.p = NES_FLAG_U; /* S = 0: the reset sequence takes it to $FD */
    rewind_ring_clear(n->rewind);
    nes_sync_enter(n);
    nes_cpu_reset(n);
    nes_sync(n);
}

void nes_run_frame(nes_t *n) {
    if (!n->info.prg) return;
    nes_sync_enter(n);
    n->ppu.frame_ready = false;
    while (!n->ppu.frame_ready) nes_cpu_step(n);
    nes_sync(n);
    nes_cheats_run(n); /* before the snapshot, so a rewound frame holds the cheats' bytes as played */
    nes_rewind_after_frame(n);
}

uint64_t nes_dots_through(const nes_t *n, uint64_t cycle) {
    return 3 * cycle + (n->run_timing == NES_PAL ? cycle / 5 : 0); /* PAL: a 4th dot in every fifth cycle */
}

uint64_t nes_cycle_of_dot(const nes_t *n, uint64_t dot) {
    if (n->run_timing != NES_PAL) return (dot + 2) / 3;
    if (!dot) return 0;
    uint64_t group = (dot - 1) / 16, r = (dot - 1) % 16; /* 16 dots every 5 cycles: 3, 3, 3, 3, 4 */
    return group * 5 + (r < 12 ? r / 3 : 4) + 1;
}

void nes_sync_enter(nes_t *n) {
    n->ppu_at = n->apu_at = n->cycles;
    n->ppu_clock = nes_dots_through(n, n->cycles);
    n->sync_at = 0;
    n->ppu_rgb_stale = true; /* (the caller may have set the palette or $2001 itself) */
}

void nes_sync(nes_t *n) {
    nes_ppu_run_to(n, n->cycles);
    nes_apu_run_to(n, n->cycles);
    nes_apu_settle(n); /* whoever looks next sees every counter as it is */
}

/* The first CPU cycle after this one that must run as a whole: the next picture event (line 239's last dot ends the
 * frame, line 241's dot 1 sets VBlank, the pre-render line's dot 1 clears it - the NMI line's only changes outside
 * register accesses), the MMC3's next possible IRQ, or the sound chip's (nes_apu_horizon). Early is only slower. */
static uint64_t horizon(const nes_t *n) {
    const nes_ppu_t *p = &n->ppu;
    uint32_t lines = nes_regions[n->run_timing].lines, frame = lines * 341, at = p->line * 341u + p->dot;
    const uint32_t events[3] = {239 * 341 + 340, 241 * 341 + 1, (lines - 1) * 341 + 1};
    uint32_t d = frame;
    for (int i = 0; i < 3; i++) {
        uint32_t e = (events[i] + frame - at) % frame; /* 0: the next dot (the odd frame's short line: one less) */
        if (e < d) d = e;
    }
    uint64_t h = nes_cycle_of_dot(n, n->ppu_clock + (d ? d : 1));
    const nes_mapper_t *m = &n->mapper;
    if (n->info.mapper == 4 && m->irq_on) { /* the k-th clock can raise it; clocks come at least 3 cycles apart */
        uint64_t k = m->counter == 0 || m->reload ? (m->latch ? m->latch + 1u : 1u) : m->counter;
        uint64_t irq = n->cycles + 1 + 3 * (k - 1);
        if (irq < h) h = irq;
    }
    uint64_t apu = nes_apu_horizon(n);
    return apu < h ? apu : h;
}

/* A whole CPU cycle, as every cycle ran before the chips were lazy: the CPU looks at the NMI line after the cycle's
 * first dot (that is where ppu_vbl_nmi's NMI timing tests put it) and polls the interrupts from what it saw. PAL: 16
 * dots every 5 cycles, as 3, 3, 3, 3, 4 (the 4 in every fifth cycle since power-on). */
void nes_tick_slow(nes_t *n) {
    nes_cpu_t *c = &n->cpu;
    nes_ppu_run_to(n, n->cycles - 1);
    nes_apu_run_to(n, n->cycles - 1);
    nes_ppu_dot(n);
    if (c->nmi_line && !c->nmi_seen) c->nmi_edge = true;
    c->nmi_seen = c->nmi_line;
    c->poll = c->nmi_edge || (c->irq && !(c->p & NES_FLAG_I));
    nes_ppu_dot(n);
    nes_ppu_dot(n);
    if (n->run_timing == NES_PAL && n->cycles % 5 == 0) nes_ppu_dot(n);
    nes_apu_cycle(n);
    n->ppu_at = n->apu_at = n->cycles;
    n->sync_at = n->lockstep ? 0 : horizon(n);
}

void nes_tick(nes_t *n) {
    nes_sync_enter(n);
    nes_tick_fast(n);
    nes_sync(n);
}

void nes_set_timing(nes_t *n, nes_timing_t t) {
    n->timing = t == NES_PAL ? NES_PAL : NES_NTSC;
}

nes_timing_t nes_timing(const nes_t *n) {
    return n->timing;
}

double nes_fps(const nes_t *n) {
    const nes_region_t *r = &nes_regions[n->timing];
    return r->cpu_hz * 2.0 / r->cycles_per_frame_x2;
}

void nes_set_keys(nes_t *n, uint8_t pressed) {
    n->keys = (uint8_t)((pressed & 0x0F) | (pressed & NES_KEY_UP ? 0x10 : 0) | (pressed & NES_KEY_DOWN ? 0x20 : 0) |
                        (pressed & NES_KEY_LEFT ? 0x40 : 0) | (pressed & NES_KEY_RIGHT ? 0x80 : 0));
}

const uint16_t *nes_framebuffer(const nes_t *n) {
    return n->frame;
}

uint32_t nes_rom_crc32(const nes_t *n) {
    return n->info.crc32;
}
