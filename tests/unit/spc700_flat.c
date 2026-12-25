#include "spc700_flat.h"

#include <stdlib.h>

static void flat_log(spcflat_t *m, uint16_t addr, uint8_t val, char kind) {
    if (m->nlog < SPCFLAT_LOG)
        m->log[m->nlog++] = (spcflat_cycle_t){addr, val, kind};
}

static uint8_t flat_read(spcflat_t *m, uint16_t addr) {
    uint8_t v = m->mem[addr];
    flat_log(m, addr, v, 'r');
    return v;
}

static void flat_write(spcflat_t *m, uint16_t addr, uint8_t v) {
    m->mem[addr] = v;
    flat_log(m, addr, v, 'w');
}

#define SPC_FN(name) flatspc_##name
#define SPC_CTX spcflat_t
#define SPC_REGS(c) ((c)->r)
#define SPC_READ(c, addr) flat_read((c), (addr))
#define SPC_WRITE(c, addr, v) flat_write((c), (addr), (v))
#define SPC_IDLE(c) flat_log((c), 0, 0, 'i')
#include "spc700.h"
#undef SPC_FN
#undef SPC_CTX
#undef SPC_REGS
#undef SPC_READ
#undef SPC_WRITE
#undef SPC_IDLE

spcflat_t *spcflat_create(void) {
    return calloc(1, sizeof(spcflat_t));
}

void spcflat_destroy(spcflat_t *m) {
    free(m);
}

int spcflat_step(spcflat_t *m) {
    m->nlog = 0;
    return flatspc_step(m);
}

void spcflat_reset(spcflat_t *m) {
    m->nlog = 0;
    flatspc_reset(m);
}
