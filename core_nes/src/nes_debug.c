#include "nes_internal.h"

uint16_t nes_debug_reg(const nes_t *n, int which) {
    const nes_cpu_t *c = &n->cpu;
    switch (which) {
    case NES_REG_A: return c->a;
    case NES_REG_X: return c->x;
    case NES_REG_Y: return c->y;
    case NES_REG_P: return c->p;
    case NES_REG_S: return c->s;
    default: return c->pc;
    }
}

void nes_debug_set_reg(nes_t *n, int which, uint16_t v) {
    nes_cpu_t *c = &n->cpu;
    switch (which) {
    case NES_REG_A: c->a = (uint8_t)v; break;
    case NES_REG_X: c->x = (uint8_t)v; break;
    case NES_REG_Y: c->y = (uint8_t)v; break;
    case NES_REG_P: c->p = (uint8_t)((v & ~NES_FLAG_B) | NES_FLAG_U); break;
    case NES_REG_S: c->s = (uint8_t)v; break;
    default: c->pc = v; break;
    }
}

uint8_t nes_debug_peek(const nes_t *n, uint16_t addr) {
    return nes_bus_peek(n, addr);
}

void nes_debug_step(nes_t *n) {
    nes_sync_enter(n);
    nes_cpu_step(n);
    nes_sync(n);
}

uint64_t nes_debug_cycles(const nes_t *n) {
    return n->cycles;
}

void nes_debug_press_reset(nes_t *n) {
    n->dma_pending = false;
    nes_ppu_reset(n, false);
    nes_apu_reset(n, false);
    nes_sync_enter(n);
    nes_cpu_reset(n);
    nes_sync(n);
}

void nes_debug_ppu_pos(const nes_t *n, int *line, int *dot) {
    *line = n->ppu.line;
    *dot = n->ppu.dot;
}

uint64_t nes_debug_frames(const nes_t *n) {
    return n->ppu.frames;
}

uint8_t nes_debug_ppu_peek(const nes_t *n, uint16_t addr) {
    return nes_ppu_peek(n, addr);
}

const uint8_t *nes_debug_oam(const nes_t *n) {
    return n->ppu.oam;
}
