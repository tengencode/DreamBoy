#include <stdlib.h>
#include <string.h>

#include "nes_internal.h"

const nes_region_t nes_regions[2] = {
    [NES_NTSC] = {NES_NTSC_CPU_HZ, 59561, 262, 15},
    [NES_PAL] = {NES_PAL_CPU_HZ, 66495, 312, 16},
};

nes_t *nes_create(void) {
    return calloc(1, sizeof(nes_t));
}

void nes_destroy(nes_t *n) {
    if (!n) return;
    nes_cart_free(n);
    free(n);
}

nes_err_t nes_load_rom(nes_t *n, const uint8_t *rom, size_t size) {
    nes_err_t err = nes_cart_load(n, rom, size);
    if (err != NES_OK) return err;
    nes_reset(n);
    return NES_OK;
}

void nes_reset(nes_t *n) {
    if (!n->info.prg) return;
    memset(n->ram, 0, sizeof n->ram); /* power-on memory: all zero, the same every time */
    n->open_bus = 0;
    n->cycles = 0;
    nes_cart_reset(n);
    memset(&n->cpu, 0, sizeof n->cpu);
    n->cpu.p = NES_FLAG_U; /* S = 0: the reset sequence takes it to $FD */
    nes_cpu_reset(n);
    n->frame_end_x2 = n->cycles * 2;
}

/* shortcut: the frame ends on a CPU-cycle count until the picture chip exists (Task 4: at line 240). */
void nes_run_frame(nes_t *n) {
    n->frame_end_x2 += nes_regions[n->timing].cycles_per_frame_x2;
    while (n->cycles * 2 < n->frame_end_x2) nes_cpu_step(n);
}

void nes_tick(nes_t *n) {
    nes_cpu_t *c = &n->cpu;
    c->poll = c->nmi_edge || (c->irq && !(c->p & NES_FLAG_I)); /* the lines as the last cycle left them */
    n->cycles++;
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

/* shortcut: black until the picture chip draws (Task 5). */
const uint16_t *nes_framebuffer(const nes_t *n) {
    return n->frame;
}

/* shortcut: silent until the sound chip exists (Task 7 replaces this). */
size_t nes_audio_read(nes_t *n, int16_t *out, size_t max_frames) {
    return 0;
}

uint32_t nes_rom_crc32(const nes_t *n) {
    return n->info.crc32;
}
