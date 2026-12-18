#include "w65816_flat.h"

#include <stdlib.h>

static void flat_log(w65flat_t *m, uint32_t addr, uint8_t val, char kind) {
    if (m->nlog < W65FLAT_LOG)
        m->log[m->nlog++] = (w65flat_cycle_t){addr, val, kind};
}

static uint8_t flat_read(w65flat_t *m, uint32_t addr) {
    uint8_t v = m->mem[addr & 0xFFFFFF];
    flat_log(m, addr, v, 'r');
    return v;
}

static void flat_write(w65flat_t *m, uint32_t addr, uint8_t v) {
    m->mem[addr & 0xFFFFFF] = v;
    flat_log(m, addr, v, 'w');
}

#define W65_FN(name) flatcpu_##name
#define W65_CTX w65flat_t
#define W65_REGS(c) ((c)->r)
#define W65_READ(c, addr) flat_read((c), (addr))
#define W65_WRITE(c, addr, v) flat_write((c), (addr), (v))
#define W65_IDLE(c) flat_log((c), 0, 0, 'i')
#define W65_POLL(c) ((c)->polls++)
#include "w65816.h"
#undef W65_FN
#undef W65_CTX
#undef W65_REGS
#undef W65_READ
#undef W65_WRITE
#undef W65_IDLE
#undef W65_POLL

w65flat_t *w65flat_create(void) {
    w65flat_t *m = calloc(1, sizeof *m);
    if (m && !(m->mem = calloc(1, 1u << 24))) {
        free(m);
        return NULL;
    }
    return m;
}

void w65flat_destroy(w65flat_t *m) {
    if (m)
        free(m->mem);
    free(m);
}

int w65flat_step(w65flat_t *m) {
    m->nlog = 0;
    return flatcpu_step(m);
}

void w65flat_reset(w65flat_t *m) {
    m->nlog = 0;
    flatcpu_reset(m);
}
