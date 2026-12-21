/* The SA-1 in save states, rewind, the save file and cheats (the 21b plan's Task 11; Review Focus 3). */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define C(s) snes_debug_sa1(s)
#define SW(a, v) snes_sa1_bus_write(s, (a), (v))
#define SR(a) snes_sa1_bus_read(s, (a))

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001B3ull;
    return h;
}

/* Runs n frames: a hash of every picture, all the sound, BW-RAM and the SA-1. */
static uint64_t run(snes_t *s, int n) {
    uint64_t h = 0xCBF29CE484222325ull;
    int16_t buf[4096 * 2];
    for (int i = 0; i < n; i++) {
        snes_run_frame(s);
        h = fnv(h, snes_framebuffer(s), SNES_WIDTH * SNES_HEIGHT * 2);
        size_t k = snes_audio_read(s, buf, 4096);
        h = fnv(h, buf, k * 4);
    }
    h = fnv(h, &s->sa1, sizeof s->sa1);
    return fnv(h, s->sram, s->sram_mask + 1);
}

static uint8_t *state(const snes_t *s, size_t *size) {
    *size = snes_state_size(s);
    uint8_t *buf = malloc(*size);
    CHECK_EQ(snes_state_save(s, buf, *size), *size);
    return buf;
}

/* The start of the chunk's bytes in a state, its length in *len; NULL when the state has no such chunk. */
static uint8_t *chunk(uint8_t *st, size_t size, const char *tag, uint32_t *len) {
    size_t at = 20;
    while (at + 12 <= size) {
        uint32_t n;
        memcpy(&n, st + at + 8, 4);
        if (memcmp(st + at, tag, 4) == 0) {
            *len = n;
            return st + at + 12;
        }
        at += 12 + n;
    }
    return NULL;
}

static void cpu_code(snes_t *s, uint32_t at, const uint8_t *code, size_t n) {
    snestu_code(s, at, code, n);
    w65816_regs_t r = *snes_debug_cpu(s);
    r.stp = r.wai = false;
    r.pbr = 0x00, r.d = 0;
    snes_debug_set_cpu(s, &r);
}

/* A machine with both processors at work: the SA-1 adds products up, reads bits, converts a row of pixels (type 2)
 * and copies 16 KiB from ROM to BW-RAM by DMA, round and round, its timer interrupting every line; the CPU sends it
 * messages and writes BW-RAM. At most frame ends the SA-1 is in the middle of a DMA (its clock ahead). */
static snes_t *busy(void) {
    static const uint8_t sa1[] = {
        0xA9, 0xFF, 0x8D, 0x2A, 0x22,                               /* CIWP */
        0xA9, 0x80, 0x8D, 0x27, 0x22,                               /* CBWE */
        0xA9, 0x02, 0x8D, 0x50, 0x22,                               /* MCNT: sum */
        0xA9, 0x85, 0x8D, 0x58, 0x22,                               /* VBD: 5 bits, auto */
        0x9C, 0x59, 0x22, 0xA9, 0x90, 0x8D, 0x5A, 0x22, 0x9C, 0x5B, 0x22, /* VDA $009000 */
        0xA9, 0x64, 0x8D, 0x12, 0x22, 0x9C, 0x13, 0x22,             /* HCNT 100 */
        0xA9, 0x01, 0x8D, 0x10, 0x22,                               /* TMC: H */
        0xA9, 0x40, 0x8D, 0x0A, 0x22, 0x8D, 0x11, 0x22, 0x58,       /* CIE: the timer; CTR; CLI */
        /* loop ($0035): */
        0x8E, 0x51, 0x22, 0x9C, 0x52, 0x22, 0xA9, 0x34, 0x8D, 0x53, 0x22, 0xA9, 0x12, 0x8D, 0x54, 0x22, /* X x $1234 */
        0xAD, 0x0C, 0x23, 0xAD, 0x0D, 0x23, 0x8D, 0x20, 0x07,       /* VDP -> $0720 */
        0xA9, 0xA0, 0x8D, 0x30, 0x22, 0xA9, 0x01, 0x8D, 0x31, 0x22, /* DCNT: type 2; CDMA: 4 bits */
        0x9C, 0x35, 0x22, 0xA9, 0x06, 0x8D, 0x36, 0x22,             /* DDA $0600 */
        0xA0, 0x07, 0x98, 0x99, 0x40, 0x22, 0x88, 0x10, 0xF9,       /* 8 pixels into BRF */
        0xA9, 0x84, 0x8D, 0x30, 0x22,                               /* DCNT: ROM -> BW-RAM */
        0x9C, 0x32, 0x22, 0xA9, 0x80, 0x8D, 0x33, 0x22, 0x9C, 0x34, 0x22, /* SDA $008000 */
        0x9C, 0x38, 0x22, 0xA9, 0x40, 0x8D, 0x39, 0x22,             /* DTC $4000 */
        0x9C, 0x35, 0x22, 0xA9, 0x10, 0x8D, 0x36, 0x22, 0x9C, 0x37, 0x22, /* DDA $001000: go */
        0xE8, 0x4C, 0x35, 0x00,                                     /* INX; JMP loop */
    };
    static const uint8_t timer[] = {0x48, 0xEE, 0x30, 0x07, 0xA9, 0x40, 0x8D, 0x0B, 0x22, 0x68, 0x40};
    static const uint8_t cpu[] = {0xAD, 0x01, 0x10, 0x29, 0x0F, 0x8D, 0x00, 0x22, /* a message */
                                  0x8D, 0x00, 0x60, 0xEE, 0x01, 0x10, 0x80, 0xF0}; /* STA $6000; INC $1001; again */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    for (uint32_t i = 0x100; i < 0x4000; i++) s->rom[i] = (uint8_t)(i * 13 + (i >> 7)); /* the DMA's and the bit reader's source */
    memcpy(s->sa1.iram, sa1, sizeof sa1);
    memcpy(s->sa1.iram + 0x100, timer, sizeof timer);
    W(0x2226, 0x80); /* SBWE */
    W(0x2207, 0x00), W(0x2208, 0x01);
    W(0x2203, 0x00), W(0x2204, 0x00), W(0x2200, 0x00);
    cpu_code(s, 0x7E0200, cpu, sizeof cpu);
    return s;
}

/* Runs frames until one ends with the SA-1 inside a DMA. */
static void to_mid_dma(snes_t *s) {
    for (int f = 0; f < 3; f++) snes_run_frame(s);
    for (int f = 0; f < 40 && s->sa1.clock < s->clock + 2000; f++) snes_run_frame(s);
    CHECK(s->sa1.clock >= s->clock + 2000);
}

TEST(snes_sa1_state_round_trip) {
    snes_t *a = busy();
    to_mid_dma(a);
    CHECK(C(a)->x > 2);                  /* the loop goes round */
    CHECK(a->sa1.iram[0x730] != 0);      /* the timer interrupts */
    CHECK(a->sa1.mr != 0);
    CHECK(a->sa1.tm_next > a->sa1.clock);
    CHECK(a->wram[0x1001] != 0x55);      /* the CPU runs */
    CHECK_EQ(a->sram[0x1100], a->rom[0x100]);
    CHECK_EQ(a->sram[0x4FFF], a->rom[0x3FFF]);
    size_t n, n2;
    uint8_t *st = state(a, &n);
    uint32_t len = 0;
    CHECK(chunk(st, n, "SA1 ", &len) != NULL);
    CHECK_EQ(len, sizeof(snes_sa1_t));
    /* Into a new machine, saved again: the same bytes; then both run on alike. */
    snes_t *b = snestu_sa1_machine(1024, 0x35, 5);
    memcpy(b->rom, a->rom, 0x100000);
    snes_sa1_bus_write(b, 0x002225, 0x03); /* its own map is thrown away by the load */
    CHECK_EQ(snes_state_load(b, st, n), SNES_OK);
    uint8_t *st2 = state(b, &n2);
    CHECK_EQ(n, n2);
    CHECK(memcmp(st, st2, n) == 0);
    CHECK(memcmp(&a->sa1, &b->sa1, sizeof a->sa1) == 0);
    CHECK(memcmp(a->sa1_page, b->sa1_page, sizeof a->sa1_page) != 0); /* pointers into each machine's own memory */
    CHECK_EQ(snes_sa1_bus_read(b, 0x006000), b->sram[0]);
    uint16_t x0 = C(a)->x;
    CHECK_EQ(run(a, 30), run(b, 30));
    CHECK(C(a)->x != x0);
    CHECK(memcmp(&a->sa1, &b->sa1, sizeof a->sa1) == 0);
    CHECK(memcmp(a->wram, b->wram, sizeof a->wram) == 0);
    free(st), free(st2);
    snes_destroy(a), snes_destroy(b);
}

TEST(snes_sa1_state_refuses) {
    snes_t *a = busy(), *s = busy();
    for (int f = 0; f < 2; f++) snes_run_frame(a), snes_run_frame(s);
    snes_run_frame(a);
    size_t n, ns;
    uint8_t *st = state(a, &n), *before = state(s, &ns);
    uint32_t len = 0;
    uint8_t *g = chunk(st, n, "SA1 ", &len);
    size_t at = (size_t)(g - st);
#define REFUSED(buf, size) \
    do { \
        CHECK_EQ(snes_state_load(s, (buf), (size)), SNES_ERR_STATE); \
        size_t n3; \
        uint8_t *now = state(s, &n3); \
        CHECK(n3 == ns && memcmp(now, before, ns) == 0); \
        free(now); \
    } while (0)
    REFUSED(st, at);            /* truncated at the chunk's bytes */
    REFUSED(st, at - 12);       /* and at its head */
    REFUSED(st, n - 1);         /* one byte short */
    uint8_t *bad = malloc(n + 1);
    memcpy(bad, st, n), bad[n] = 0;
    REFUSED(bad, n + 1);        /* one byte long */
    memcpy(bad, st, n), bad[at - 8]++;
    REFUSED(bad, n);            /* the chunk's version */
    memcpy(bad, st, n), bad[at - 4]--;
    REFUSED(bad, n);            /* its length */
    memcpy(bad, st, n), bad[at - 12] = 'G', bad[at - 11] = 'S', bad[at - 10] = 'U';
    REFUSED(bad, n);            /* its tag */
    /* A plain cartridge's state into the SA-1 machine, and the SA-1 one into a plain machine. */
    snes_t *plain = snestu_machine(SNES_MAP_LOROM, 1024, 0x02, 0x05);
    snes_run_frame(plain);
    size_t np;
    uint8_t *sp = state(plain, &np);
    CHECK(chunk(sp, np, "SA1 ", &len) == NULL); /* no chunk without the chip */
    REFUSED(sp, np);
    CHECK_EQ(snes_state_load(plain, st, n), SNES_ERR_STATE);
#undef REFUSED
    CHECK_EQ(snes_state_load(s, st, n), SNES_OK); /* the good one still loads */
    free(st), free(before), free(bad), free(sp);
    snes_destroy(a), snes_destroy(s), snes_destroy(plain);
}

/* Review Focus 3: the chunk's fields at their largest. Each is refused with the machine unchanged, or loads and
 * runs 10 frames (the sanitizer build is the judge). */
TEST(snes_sa1_state_bad_values_safe) {
    snes_t *a = busy();
    to_mid_dma(a);
    size_t n;
    uint8_t *st = state(a, &n), *bad = malloc(n);
    uint32_t len = 0;
    size_t at = (size_t)(chunk(st, n, "SA1 ", &len) - st);
#define AT(field) offsetof(snes_sa1_t, field), sizeof(((snes_sa1_t *)0)->field)
    static const struct {
        size_t off, size;
        bool must_refuse;
    } f[] = {
        /* the 65816: a bool that is not 0 or 1, S outside page 1 and 16-bit X / Y in emulation mode */
        {AT(cpu.e), true},    {AT(cpu.wai), true},  {AT(cpu.stp), true},   {AT(cpu.nmi_edge), true},
        {AT(cpu.irq_line), true}, {AT(cpu.irq_delayed), true}, {AT(cpu.s), true}, {AT(cpu.x), true}, {AT(cpu.y), true},
        /* the lines that follow from the flags, the conversion's place, the clocks */
        {AT(cpu_line), true}, {AT(nmi_line), true}, {AT(cc1), true},       {AT(cc2_row), true},
        {AT(clock), true},    {AT(irq_at), true},   {AT(tm_base), true},
        {AT(cpu.a), false},   {AT(cpu.d), false},   {AT(cpu.pc), false},   {AT(cpu.pbr), false}, {AT(cpu.dbr), false},
        {AT(cpu.p), false},   {AT(mdr), false},     {AT(ccnt), false},     {AT(scnt), false},    {AT(cie), false},
        {AT(cfr), false},     {AT(mmc), false},     {AT(bmaps), false},    {AT(bmap), false},    {AT(sie), false},
        {AT(sfr), false},     {AT(tmc), false},     {AT(sbwe), false},     {AT(cbwe), false},    {AT(bwpa), false},
        {AT(siwp), false},    {AT(ciwp), false},    {AT(bbf), false},      {AT(mcnt), false},    {AT(of), false},
        {AT(vbd), false},     {AT(dcnt), false},    {AT(cdma), false},     {AT(brf), false},     {AT(crv), false},
        {AT(cnv), false},     {AT(civ), false},     {AT(snv), false},      {AT(siv), false},     {AT(hcnt), false},
        {AT(vcnt), false},    {AT(lat_h), false},   {AT(lat_v), false},    {AT(ma), false},      {AT(mb), false},
        {AT(dtc), false},     {AT(tm_period), false}, {AT(sda), false},    {AT(dda), false},     {AT(vda), false},
        {AT(vpos), false},    {AT(mr), false},      {AT(tm_next), false},  {AT(iram), false},
    };
#undef AT
    int refused = 0, want_refused = 0;
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) {
        snes_t *s = busy();
        snes_run_frame(s);
        size_t ns, n3;
        uint8_t *before = state(s, &ns);
        memcpy(bad, st, n);
        memset(bad + at + f[i].off, 0xFF, f[i].size);
        want_refused += f[i].must_refuse;
        if (snes_state_load(s, bad, n) != SNES_OK) {
            uint8_t *now = state(s, &n3);
            CHECK(n3 == ns && memcmp(now, before, ns) == 0);
            free(now);
            refused++;
            if (!f[i].must_refuse) fprintf(stderr, "  field %d refused\n", (int)i);
        } else if (f[i].must_refuse) {
            fprintf(stderr, "  field %d loaded\n", (int)i);
        }
        uint64_t f0 = s->io.frames;
        for (int k = 0; k < 10; k++) snes_run_frame(s);
        CHECK_EQ(s->io.frames - f0, 10);
        /* And through every door at once: both buses, the bit reader, a conversion read, a DMA. */
        (void)R(0x006000), (void)R(0x400000), (void)R(0x003000), (void)R(0x00FFFF);
        (void)SR(0x006000), (void)SR(0x6FFFFF), (void)SR(0x00230C), (void)SR(0x00230D), (void)SR(0x002302);
        SW(0x002240, 1), SW(0x002247, 1), SW(0x002237, 0), SW(0x002236, 0), SW(0x002254, 1);
        for (int k = 0; k < 2; k++) snes_run_frame(s);
        free(before);
        snes_destroy(s);
    }
    CHECK_EQ(refused, want_refused);
    /* The chip's clock: ahead by a DMA's length is what this core leaves; further ahead, or a frame behind, is not. */
    snes_t *s = busy();
    uint64_t clock;
    memcpy(&clock, st + at + offsetof(snes_sa1_t, clock), 8);
    static const int64_t delta[] = {1000000, 300000, -600000, -1000000000};
    for (int i = 0; i < 4; i++) {
        uint64_t c = clock + (uint64_t)delta[i];
        memcpy(bad, st, n);
        memcpy(bad + at + offsetof(snes_sa1_t, clock), &c, 8);
        CHECK_EQ(snes_state_load(s, bad, n), SNES_ERR_STATE);
    }
    uint64_t near = clock + 1400;
    memcpy(bad, st, n);
    memcpy(bad + at + offsetof(snes_sa1_t, clock), &near, 8);
    CHECK_EQ(snes_state_load(s, bad, n), SNES_OK);
    for (int k = 0; k < 3; k++) snes_run_frame(s);
    free(st), free(bad);
    snes_destroy(a), snes_destroy(s);
}

TEST(snes_sa1_rewind) {
    snes_t *s = busy();
    CHECK_EQ(snes_rewind_configure(s, 32u * 1024 * 1024, 1), SNES_OK);
    uint64_t at[12];
    for (int f = 1; f <= 9; f++) {
        snes_run_frame(s);
        at[f] = fnv(fnv(0, &s->sa1, sizeof s->sa1), s->sram, s->sram_mask + 1);
    }
    /* Two steps back from frame 9: frame 7 as it ended, both processors and BW-RAM. */
    CHECK_EQ(snes_rewind_step_back(s), 1);
    CHECK_EQ(snes_rewind_step_back(s), 1);
    CHECK_EQ(fnv(fnv(0, &s->sa1, sizeof s->sa1), s->sram, s->sram_mask + 1), at[7]);
    CHECK(at[7] != at[8] && at[8] != at[9]);
    /* And forward again to the same frames. */
    snes_run_frame(s);
    CHECK_EQ(fnv(fnv(0, &s->sa1, sizeof s->sa1), s->sram, s->sram_mask + 1), at[8]);
    snes_run_frame(s);
    CHECK_EQ(fnv(fnv(0, &s->sa1, sizeof s->sa1), s->sram, s->sram_mask + 1), at[9]);
    snes_destroy(s);
}

TEST(snes_sa1_save_file) {
    static const struct {
        uint8_t chip, ram;
        size_t want;
    } cases[] = {{0x32, 5, 32768}, {0x35, 5, 32768}, {0x32, 8, 262144}, {0x35, 8, 262144}, {0x34, 5, 0}, {0x34, 8, 0}};
    for (int i = 0; i < 6; i++) {
        snes_t *s = snestu_sa1_machine(1024, cases[i].chip, cases[i].ram);
        CHECK(s != NULL && s->sram != NULL);
        CHECK_EQ(snes_save_size(s), cases[i].want);
        snes_destroy(s);
    }
    /* The SA-1's own write of BW-RAM sets the dirty flag; a refused one does not. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 8);
    (void)snes_save_dirty(s);
    SW(0x400123, 0x5A);
    CHECK_EQ(snes_save_dirty(s), 0);
    SW(0x002227, 0x80);
    SW(0x400123, 0x5A);
    CHECK_EQ(snes_save_dirty(s), 1);
    uint8_t *buf = malloc(262145);
    CHECK_EQ(snes_save_write(s, buf, 262144), 262144);
    CHECK_EQ(buf[0x123], 0x5A);
    /* Files of other sizes are taken as far as they go, the rest $FF. */
    static const size_t sizes[] = {0, 1, 255 * 1024, 262144, 262145};
    for (int i = 0; i < 5; i++) {
        memset(buf, 0x3C, 262145);
        snes_save_read(s, buf, sizes[i]);
        size_t fits = sizes[i] < 262144 ? sizes[i] : 262144;
        if (fits) CHECK_EQ(s->sram[fits - 1], 0x3C);
        if (fits < 262144) CHECK_EQ(s->sram[fits], 0xFF);
        CHECK_EQ(s->sram[262143], fits == 262144 ? 0x3C : 0xFF);
        CHECK_EQ(SR(0x400000), fits ? 0x3C : 0xFF); /* the SA-1 reads what was loaded */
    }
    free(buf);
    snes_destroy(s);
}

static snes_err_t cheat(snes_t *s, const char *text, snes_cheat_type_t type) {
    return snes_cheats_set(s, &text, &type, 1);
}

TEST(snes_sa1_cheats) {
    /* The SA-1 copies $40:0100 to I-RAM $0740 for ever. */
    static const uint8_t copy[] = {0xA9, 0xFF, 0x8D, 0x2A, 0x22, 0xAF, 0x00, 0x01, 0x40, 0x8D, 0x40, 0x07, 0x80, 0xF7};
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memset(s->sram, 0, s->sram_mask + 1);
    memcpy(s->sa1.iram + 0x200, copy, sizeof copy);
    W(0x2203, 0x00), W(0x2204, 0x02), W(0x2200, 0x00);
    (void)snes_save_dirty(s);
    /* A raw code in BW-RAM is written every frame (protected or not), so the SA-1 reads it too. */
    CHECK_EQ(cheat(s, "400100:5A", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x100], 0x5A);
    CHECK_EQ(snes_save_dirty(s), 0); /* a cheat's write is not the game's */
    snes_run_frame(s);
    CHECK_EQ(s->sa1.iram[0x740], 0x5A);
    CHECK_EQ(R(0x400100), 0x5A);
    s->sram[0x100] = 0x00; /* the game clears it: back the next frame */
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x100], 0x5A);
    /* The window at $6000 (BMAPS's block now) and its $80 mirror, bank $4F's mirror, a Pro Action Replay code. */
    W(0x2224, 0x01);
    CHECK_EQ(cheat(s, "006012:22", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x2012], 0x22);
    CHECK_EQ(cheat(s, "80601333", SNES_CHEAT_PAR), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x2013], 0x33);
    CHECK_EQ(cheat(s, "4F8014?07:44", SNES_CHEAT_RAW), SNES_OK); /* 32 KiB: $4F:8014 is byte $0014 */
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x14], 0x00);
    s->sram[0x14] = 0x07;
    snes_run_frame(s);
    CHECK_EQ(s->sram[0x14], 0x44);
    /* One in I-RAM: both processors read it. */
    CHECK_EQ(cheat(s, "003010:77", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sa1.iram[0x10], 0x77);
    CHECK_EQ(R(0x003010), 0x77);
    CHECK_EQ(SR(0x000010), 0x77);
    CHECK_EQ(cheat(s, "BF37FF:78", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->sa1.iram[0x7FF], 0x78);
    /* A Game Genie code on ROM ($5A at $00:9000) changes both processors' reads, through every address of that byte;
     * the SA-1's DMA and bit reader take the ROM as it is. */
    s->rom[0x1000] = 0x21;
    CHECK_EQ(cheat(s, "9CBD-DDDD", SNES_CHEAT_GAME_GENIE), SNES_OK);
    CHECK_EQ(R(0x009000), 0x5A);
    CHECK_EQ(SR(0x009000), 0x5A);
    CHECK_EQ(R(0xC01000), 0x5A);
    CHECK_EQ(SR(0xC01000), 0x5A);
    CHECK_EQ(SR(0x009001), s->rom[0x1001]);
    CHECK_EQ(snes_sa1_peek(s, 0x009000), 0x21);
    W(0x2220, 0x80); /* a bank switch keeps the patch on the byte */
    CHECK_EQ(SR(0x009000), 0x5A);
    snes_sa1_bus_write(s, 0x002225, 0x02); /* and so does the SA-1's own remapping */
    CHECK_EQ(SR(0x009000), 0x5A);
    CHECK_EQ(SR(0x006000), s->sram[0x4000]);
    CHECK_EQ(cheat(s, "", SNES_CHEAT_AUTO), SNES_ERR_CHEAT);
    CHECK_EQ(SR(0x009000), 0x21); /* cheats off: the ROM's byte */
    CHECK_EQ(R(0x009000), 0x21);
    /* A Game Genie code is a read patch even in BW-RAM: the SA-1's writes still land underneath. */
    CHECK_EQ(cheat(s, "DDDD-DDDD", SNES_CHEAT_GAME_GENIE), SNES_OK); /* $00 at $000000: WRAM, harmless */
    snes_destroy(s);
    /* On a plain cartridge the same addresses are still read patches. */
    snes_t *p = snestu_machine(SNES_MAP_LOROM, 64, 0x02, 0x05);
    CHECK_EQ(cheat(p, "700010:5A", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(p);
    CHECK(p->sram[0x10] != 0x5A);
    CHECK_EQ(snes_debug_read(p, 0x700010), 0x5A);
    snes_destroy(p);
}

TEST(snes_sa1_state_far_clock) {
    /* A state whose clocks all sit near the end of 64 bits passes every relative check, and the timer's "no IRQ"
     * mark (the largest clock) then never lies ahead: refused (found by the 21b review). */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    snes_run_frame(s);
    size_t n;
    uint8_t *st = state(s, &n);
    uint32_t len = 0;
    static const struct {
        const char *tag;
        size_t off;
    } clocks[] = {{"MISC", 0}, {"TIME", offsetof(snes_io_t, line_start)}, {"TIME", offsetof(snes_io_t, next_event)},
                  {"SMP ", offsetof(snes_apu_t, last) - offsetof(snes_apu_t, r)}, {"SA1 ", offsetof(snes_sa1_t, clock)}};
    for (int far = 0; far < 2; far++) {
        for (size_t i = 0; i < sizeof clocks / sizeof clocks[0]; i++) {
            uint8_t *p = chunk(st, n, clocks[i].tag, &len) + clocks[i].off;
            uint64_t v;
            memcpy(&v, p, 8);
            v += far ? ((uint64_t)1 << 63) - 1000000 : 1000000; /* first a small shift: still a state the core takes */
            memcpy(p, &v, 8);
        }
        CHECK_EQ(snes_state_load(s, st, n), far ? SNES_ERR_STATE : SNES_OK);
    }
    for (int f = 0; f < 3; f++) snes_run_frame(s);
    free(st);
    snes_destroy(s);
}
