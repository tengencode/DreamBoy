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
    nes_cpu_reset(n);
}

void nes_run_frame(nes_t *n) {
    if (!n->info.prg) return;
    n->ppu.frame_ready = false;
    while (!n->ppu.frame_ready) nes_cpu_step(n);
    nes_cheats_run(n); /* before the snapshot, so a rewound frame holds the cheats' bytes as played */
    nes_rewind_after_frame(n);
}

/* One CPU cycle before its bus access. The CPU looks at the NMI line after the cycle's first dot (that is where
 * ppu_vbl_nmi's NMI timing tests put it) and polls the interrupts from what it saw. PAL: 16 dots every 5 cycles, as
 * 3, 3, 3, 3, 4 (the 4 in every fifth cycle since power-on). */
void nes_tick(nes_t *n) {
    nes_cpu_t *c = &n->cpu;
    n->cycles++;
    nes_ppu_dot(n);
    if (c->nmi_line && !c->nmi_seen) c->nmi_edge = true;
    c->nmi_seen = c->nmi_line;
    c->poll = c->nmi_edge || (c->irq && !(c->p & NES_FLAG_I));
    nes_ppu_dot(n);
    nes_ppu_dot(n);
    if (n->run_timing == NES_PAL && n->cycles % 5 == 0) nes_ppu_dot(n);
    nes_apu_cycle(n);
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
