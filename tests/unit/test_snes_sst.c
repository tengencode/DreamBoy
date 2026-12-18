#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spc700_flat.h"
#include "test.h"
#include "w65816_flat.h"

/* SingleStepTests (MIT) for the SNES's processors, converted by tools/fetch_test_roms.py (fetch_snes_sst) to one test
 * a line: `name <regs> ; addr=val ... | <regs> ; addr=val ... | cycles`, hex. Registers, the listed memory bytes and
 * the cycle total are compared; the order of the accesses inside an instruction is not (spec §10.1). A missing file
 * skips the test. */

#define SST_LINE (256 * 1024)
#define SST_RAM 4096

typedef struct {
    unsigned regs[10];
    unsigned addr[SST_RAM], val[SST_RAM];
    int n;
} sst_side_t;

/* One side: `nregs` registers, ';', addr=val pairs up to '|'. Returns the text after the '|', or NULL. */
static const char *sst_side(const char *p, int nregs, sst_side_t *s) {
    char *end;
    for (int i = 0; i < nregs; i++, p = end) {
        s->regs[i] = (unsigned)strtoul(p, &end, 16);
        if (end == p)
            return NULL;
    }
    p = strchr(p, ';');
    if (!p)
        return NULL;
    p++;
    for (s->n = 0;; s->n++) {
        while (*p == ' ')
            p++;
        if (*p == '|')
            return p + 1;
        s->addr[s->n] = (unsigned)strtoul(p, &end, 16);
        if (end == p || *end != '=' || s->n == SST_RAM)
            return NULL;
        s->val[s->n] = (unsigned)strtoul(end + 1, &end, 16);
        p = end;
    }
}

/* Reads the next test: its name, both sides and its cycles. 0 at the end; -1 for a line that does not parse. */
static int sst_next(FILE *f, char *line, int nregs, char *name, sst_side_t *in, sst_side_t *out, unsigned *cycles) {
    if (!fgets(line, SST_LINE, f))
        return 0;
    const char *p = strchr(line, ' ');
    if (!p || p - line > 31)
        return -1;
    memcpy(name, line, (size_t)(p - line));
    name[p - line] = 0;
    if (!(p = sst_side(p, nregs, in)) || !(p = sst_side(p, nregs, out)))
        return -1;
    *cycles = (unsigned)strtoul(p, NULL, 16);
    return 1;
}

/* Where SingleStepTests' model differs from the SNES: gilyon's snes-tests README (cputest), checked on the console,
 * says that in emulation mode with D low != 0, (dp,X) reads its pointer's high byte at the low byte's address + 1
 * wrapped within the page; the single-step data reads it from the next page. Such a case shows only when the low
 * byte sits at $xxFF. */
static bool w65_skip(const w65flat_t *m, uint8_t op) {
    const w65816_regs_t *r = &m->r;
    uint8_t operand = m->mem[(uint32_t)r->pbr << 16 | (uint16_t)(r->pc + 1)];
    return r->e && (r->d & 0xFF) && (op & 0x1F) == 0x01 && ((r->d + operand + r->x) & 0xFF) == 0xFF;
}

static const char *const w65_names[10] = {"e", "pc", "s", "p", "a", "x", "y", "dbr", "d", "pbr"};

TEST(snes_sst_65816) {
    FILE *f = fopen(SNES_SST_DIR "/65816.txt", "r");
    if (!f) {
        printf("  snes_sst_65816: skipped (no %s/65816.txt; run tools/fetch_test_roms.py)\n", SNES_SST_DIR);
        return;
    }
    char *line = malloc(SST_LINE), name[32];
    sst_side_t *in = malloc(sizeof *in), *out = malloc(sizeof *out);
    w65flat_t *m = w65flat_create();
    long total = 0, failed = 0, skipped = 0, by_op[2][256] = {{0}};
    unsigned want_cycles;
    int got;
    while ((got = sst_next(f, line, 10, name, in, out, &want_cycles)) != 0) {
        total++;
        if (got < 0) {
            if (++failed <= 20)
                printf("  line %ld: does not parse\n", total);
            continue;
        }
        const unsigned *r = in->regs;
        /* The registers as the chip can hold them: in emulation mode S high is $01 and M, X are set; X set means the
         * index registers' high bytes are 0 (the source's random start values do not always keep these). */
        m->r = (w65816_regs_t){.e = r[0], .pc = (uint16_t)r[1], .s = (uint16_t)r[2], .p = (uint8_t)r[3],
                               .a = (uint16_t)r[4], .x = (uint16_t)r[5], .y = (uint16_t)r[6], .dbr = (uint8_t)r[7],
                               .d = (uint16_t)r[8], .pbr = (uint8_t)r[9]};
        if (m->r.e) {
            m->r.s = (uint16_t)(0x100 | (m->r.s & 0xFF));
            m->r.p |= W65_M | W65_X;
        }
        if (m->r.p & W65_X) {
            m->r.x &= 0xFF;
            m->r.y &= 0xFF;
        }
        for (int i = 0; i < in->n; i++)
            m->mem[in->addr[i] & 0xFFFFFF] = (uint8_t)in->val[i];

        /* One instruction; a block move runs until PC leaves it. */
        uint8_t op = m->mem[(uint32_t)m->r.pbr << 16 | m->r.pc];
        bool skip = w65_skip(m, op);
        uint16_t pc0 = m->r.pc;
        unsigned cycles = 0;
        int steps = 0;
        do
            cycles += (unsigned)w65flat_step(m);
        while ((op == 0x44 || op == 0x54) && m->r.pc == pc0 && ++steps < 70000);

        const unsigned have[10] = {m->r.e, m->r.pc, m->r.s, m->r.p, m->r.a, m->r.x, m->r.y, m->r.dbr, m->r.d, m->r.pbr};
        char why[128] = "";
        for (int i = 0; i < 10 && !why[0]; i++)
            if (have[i] != out->regs[i])
                snprintf(why, sizeof why, "%s %x, want %x", w65_names[i], have[i], out->regs[i]);
        for (int i = 0; i < out->n && !why[0]; i++)
            if (m->mem[out->addr[i] & 0xFFFFFF] != out->val[i])
                snprintf(why, sizeof why, "[%06x] %02x, want %02x", out->addr[i], m->mem[out->addr[i] & 0xFFFFFF],
                         out->val[i]);
        if (!why[0] && cycles != want_cycles)
            snprintf(why, sizeof why, "%u cycles, want %u", cycles, want_cycles);
        if (why[0] && skip) {
            skipped++;
        } else if (why[0]) {
            by_op[in->regs[0] & 1][op]++;
            if (++failed <= 20)
                printf("  %s: %s\n", name, why);
        }

        for (int i = 0; i < in->n; i++)
            m->mem[in->addr[i] & 0xFFFFFF] = 0;
        for (int i = 0; i < out->n; i++)
            m->mem[out->addr[i] & 0xFFFFFF] = 0;
    }
    for (int e = 0; e < 2; e++)
        for (int op = 0; op < 256; op++)
            if (by_op[e][op])
                printf("  failing: %02x.%c x%ld\n", op, e ? 'e' : 'n', by_op[e][op]);
    printf("  snes_sst_65816: %ld of %ld pass, %ld skipped (the console differs)\n", total - failed - skipped, total,
           skipped);
    CHECK(total > 0);
    CHECK_EQ(failed, 0);
    w65flat_destroy(m);
    free(out);
    free(in);
    free(line);
    fclose(f);
}

static const char *const spc_names[6] = {"pc", "a", "x", "y", "sp", "psw"};

TEST(snes_sst_spc700) {
    FILE *f = fopen(SNES_SST_DIR "/spc700.txt", "r");
    if (!f) {
        printf("  snes_sst_spc700: skipped (no %s/spc700.txt; run tools/fetch_test_roms.py)\n", SNES_SST_DIR);
        return;
    }
    char *line = malloc(SST_LINE), name[32];
    sst_side_t *in = malloc(sizeof *in), *out = malloc(sizeof *out);
    spcflat_t *m = spcflat_create();
    long total = 0, failed = 0, by_op[256] = {0};
    unsigned want_cycles;
    int got;
    while ((got = sst_next(f, line, 6, name, in, out, &want_cycles)) != 0) {
        total++;
        if (got < 0) {
            if (++failed <= 20)
                printf("  line %ld: does not parse\n", total);
            continue;
        }
        const unsigned *r = in->regs;
        m->r = (spc700_regs_t){.pc = (uint16_t)r[0], .a = (uint8_t)r[1], .x = (uint8_t)r[2], .y = (uint8_t)r[3],
                               .sp = (uint8_t)r[4], .psw = (uint8_t)r[5]};
        for (int i = 0; i < in->n; i++)
            m->mem[in->addr[i] & 0xFFFF] = (uint8_t)in->val[i];
        uint8_t op = m->mem[m->r.pc];
        unsigned cycles = (unsigned)spcflat_step(m);
        /* SLEEP and STOP: the source's list goes on with the halted chip's cycles (a read of PC and a wait, again and
         * again) after the instruction's own 3 (read, read, wait), which fullsnes gives. */
        if (op == 0xEF || op == 0xFF)
            want_cycles = 3;

        const unsigned have[6] = {m->r.pc, m->r.a, m->r.x, m->r.y, m->r.sp, m->r.psw};
        char why[128] = "";
        for (int i = 0; i < 6 && !why[0]; i++)
            if (have[i] != out->regs[i])
                snprintf(why, sizeof why, "%s %x, want %x", spc_names[i], have[i], out->regs[i]);
        for (int i = 0; i < out->n && !why[0]; i++)
            if (m->mem[out->addr[i] & 0xFFFF] != out->val[i])
                snprintf(why, sizeof why, "[%04x] %02x, want %02x", out->addr[i], m->mem[out->addr[i] & 0xFFFF],
                         out->val[i]);
        if (!why[0] && cycles != want_cycles)
            snprintf(why, sizeof why, "%u cycles, want %u", cycles, want_cycles);
        if (why[0]) {
            by_op[op]++;
            if (++failed <= 20)
                printf("  %s: %s\n", name, why);
        }

        for (int i = 0; i < in->n; i++)
            m->mem[in->addr[i] & 0xFFFF] = 0;
        for (int i = 0; i < out->n; i++)
            m->mem[out->addr[i] & 0xFFFF] = 0;
    }
    for (int op = 0; op < 256; op++)
        if (by_op[op])
            printf("  failing: %02x x%ld\n", op, by_op[op]);
    printf("  snes_sst_spc700: %ld of %ld pass\n", total - failed, total);
    CHECK(total > 0);
    CHECK_EQ(failed, 0);
    spcflat_destroy(m);
    free(out);
    free(in);
    free(line);
    fclose(f);
}
