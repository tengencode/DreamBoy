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
    memset(n->ram, 0, sizeof n->ram); /* power-on memory: all zero, the same every time */
    nes_cart_reset(n);
    return NES_OK;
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

uint32_t nes_rom_crc32(const nes_t *n) {
    return n->info.crc32;
}
