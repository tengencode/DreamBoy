#include "snes_internal.h"

const snes_cart_info_t *snes_debug_cart(const snes_t *s) {
    return &s->cart;
}

const w65816_regs_t *snes_debug_cpu(const snes_t *s) {
    return &s->cpu;
}

void snes_debug_set_cpu(snes_t *s, const w65816_regs_t *r) {
    s->cpu = *r;
}

uint8_t snes_debug_peek(const snes_t *s, uint32_t addr24) {
    return snes_bus_peek(s, addr24);
}

void snes_debug_step(snes_t *s) {
    snes_cpu_run(s);
}

uint64_t snes_debug_clock(const snes_t *s) {
    return s->clock;
}

uint8_t snes_debug_read(snes_t *s, uint32_t addr24) {
    return snes_bus_read(s, addr24 & 0xFFFFFF);
}

void snes_debug_write(snes_t *s, uint32_t addr24, uint8_t v) {
    snes_bus_write(s, addr24 & 0xFFFFFF, v);
}

void snes_debug_pos(const snes_t *s, int *v, int *hclock) {
    *v = s->io.v;
    *hclock = (int)(s->clock - s->io.line_start);
}

uint64_t snes_debug_frames(const snes_t *s) {
    return s->io.frames;
}

const uint8_t *snes_debug_vram(const snes_t *s) {
    return s->ppu.vram;
}

const uint8_t *snes_debug_cgram(const snes_t *s) {
    return s->ppu.cgram;
}

const uint8_t *snes_debug_oam(const snes_t *s) {
    return s->ppu.oam;
}

const uint8_t *snes_debug_aram(const snes_t *s) {
    return s->apu.aram;
}

const uint8_t *snes_debug_dsp_regs(const snes_t *s) {
    return s->dsp.reg;
}

const spc700_regs_t *snes_debug_smp(const snes_t *s) {
    return &s->apu.r;
}

unsigned snes_debug_bg_map(const snes_t *s, int bg) {
    return (unsigned)(s->ppu.bgsc[bg & 3] & 0xFC) << 8;
}

const snes_gsu_regs_t *snes_debug_gsu(const snes_t *s) {
    return s->coproc == SNES_COPROC_GSU ? &s->gsu.r : NULL;
}

uint64_t snes_debug_gsu_cycles(const snes_t *s) {
    return s->gsu.cycles;
}

const w65816_regs_t *snes_debug_sa1(const snes_t *s) {
    return s->coproc == SNES_COPROC_SA1 ? &s->sa1.cpu : NULL;
}

const uint8_t *snes_debug_iram(const snes_t *s) {
    return s->coproc == SNES_COPROC_SA1 ? s->sa1.iram : NULL;
}

void snes_debug_chip_sync(snes_t *s) {
    if (s->coproc) snes_coproc_run(s, s->clock);
}

uint64_t snes_debug_chip_entries(const snes_t *s) {
    return s->chip_entries;
}
