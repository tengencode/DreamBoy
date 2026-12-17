#include "sms_internal.h"

uint16_t sms_debug_reg(const sms_t *s, int which) {
    const sms_z80_t *c = &s->z80;
    switch (which) {
    case SMS_REG_AF: return c->af;
    case SMS_REG_BC: return c->bc;
    case SMS_REG_DE: return c->de;
    case SMS_REG_HL: return c->hl;
    case SMS_REG_IX: return c->ix;
    case SMS_REG_IY: return c->iy;
    case SMS_REG_SP: return c->sp;
    case SMS_REG_PC: return c->pc;
    case SMS_REG_AF2: return c->af2;
    case SMS_REG_BC2: return c->bc2;
    case SMS_REG_DE2: return c->de2;
    case SMS_REG_HL2: return c->hl2;
    case SMS_REG_I: return c->i;
    case SMS_REG_R: return c->r;
    case SMS_REG_WZ: return c->wz;
    case SMS_REG_IFF1: return c->iff1;
    case SMS_REG_IFF2: return c->iff2;
    case SMS_REG_IM: return c->im;
    default: return 0;
    }
}

void sms_debug_set_reg(sms_t *s, int which, uint16_t v) {
    sms_z80_t *c = &s->z80;
    switch (which) {
    case SMS_REG_AF: c->af = v; break;
    case SMS_REG_BC: c->bc = v; break;
    case SMS_REG_DE: c->de = v; break;
    case SMS_REG_HL: c->hl = v; break;
    case SMS_REG_IX: c->ix = v; break;
    case SMS_REG_IY: c->iy = v; break;
    case SMS_REG_SP: c->sp = v; break;
    case SMS_REG_PC: c->pc = v; break;
    case SMS_REG_AF2: c->af2 = v; break;
    case SMS_REG_BC2: c->bc2 = v; break;
    case SMS_REG_DE2: c->de2 = v; break;
    case SMS_REG_HL2: c->hl2 = v; break;
    case SMS_REG_I: c->i = (uint8_t)v; break;
    case SMS_REG_R: c->r = (uint8_t)v; break;
    case SMS_REG_WZ: c->wz = v; break;
    case SMS_REG_IFF1: c->iff1 = v != 0; break;
    case SMS_REG_IFF2: c->iff2 = v != 0; break;
    case SMS_REG_IM: c->im = (uint8_t)(v > 2 ? 2 : v); break;
    default: break;
    }
}

uint8_t sms_debug_peek(const sms_t *s, uint16_t addr) {
    return s->rom ? sms_mem_peek(s, addr) : 0xFF;
}

void sms_debug_step(sms_t *s) {
    if (!s->rom) return;
    sms_z80_step(s);
    sms_sync(s);
}

uint64_t sms_debug_cycles(const sms_t *s) {
    return s->cycles;
}

uint8_t sms_debug_in(sms_t *s, uint8_t port) {
    return sms_port_in(s, port);
}

void sms_debug_out(sms_t *s, uint8_t port, uint8_t v) {
    sms_port_out(s, port, v);
}

int sms_debug_mapper(const sms_t *s) {
    return s->mapper.type;
}

void sms_debug_vdp_pos(const sms_t *s, int *line, int *cycle) {
    *line = s->vdp.line;
    *cycle = (int)(s->cycles - s->vdp.line_start);
}

uint64_t sms_debug_frames(const sms_t *s) {
    return s->vdp.frames;
}

const uint8_t *sms_debug_vram(const sms_t *s) {
    return s->vdp.vram;
}

const uint8_t *sms_debug_cram(const sms_t *s) {
    return s->vdp.cram;
}

uint8_t sms_debug_vdp_reg(const sms_t *s, int r) {
    return s->vdp.reg[r & 15];
}
