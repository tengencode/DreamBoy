/* The SA-1's DMA and both character conversions (the 21b plan's Task 10). Expected values come from fullsnes,
 * "SNES Cart SA-1 DMA Transfers" and "... Character Conversion", and from the SNES's planar tile format (SNESdev wiki,
 * "Tiles"), written out here as a reference. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define C(s) snes_debug_sa1(s)
#define SW(a, v) snes_sa1_bus_write(s, (a), (v))
#define SR(a) snes_sa1_bus_read(s, (a))

static void fill(uint8_t *p, size_t n, uint32_t seed) {
    for (size_t i = 0; i < n; i++) {
        seed = seed * 1664525u + 1013904223u;
        p[i] = (uint8_t)(seed >> 24);
    }
}

/* SDA, DTC, then DDA: its second byte starts a transfer to I-RAM, its third one to BW-RAM. */
static void dma(snes_t *s, uint8_t dcnt, uint32_t sda, uint32_t dda, uint16_t n) {
    SW(0x002230, dcnt);
    SW(0x002232, (uint8_t)sda), SW(0x002233, (uint8_t)(sda >> 8)), SW(0x002234, (uint8_t)(sda >> 16));
    SW(0x002238, (uint8_t)n), SW(0x002239, (uint8_t)(n >> 8));
    SW(0x002235, (uint8_t)dda), SW(0x002236, (uint8_t)(dda >> 8));
    if (dcnt & 4) SW(0x002237, (uint8_t)(dda >> 16));
}

TEST(snes_sa1_dma_normal) {
    snes_t *s = snestu_sa1_machine(4096, 0x35, 8); /* 256 KiB of BW-RAM */
    fill(s->rom + 0x1000, 0x300, 1);
    fill(s->rom + 0x212345, 0x300, 2);
    uint64_t c0;
    /* ROM -> I-RAM: 2 master clocks a byte; the SA-1 waits meanwhile; the end sets CFR bit 5. */
    memset(s->sa1.iram, 0, 0x800);
    c0 = s->sa1.clock;
    dma(s, 0x80, 0x009000, 0x0100, 0x200);
    CHECK(memcmp(s->sa1.iram + 0x100, s->rom + 0x1000, 0x200) == 0);
    CHECK_EQ(s->sa1.iram[0xFF] | s->sa1.iram[0x300], 0);
    CHECK_EQ(s->sa1.clock - c0, 0x200 * 2);
    CHECK_EQ(SR(0x002301) & 0x20, 0x20);
    CHECK(!C(s)->irq_line);
    SW(0x00220A, 0x20); /* CIE: the DMA's IRQ */
    CHECK(C(s)->irq_line);
    SW(0x00220B, 0x20);
    CHECK(!C(s)->irq_line);
    CHECK_EQ(SR(0x002301) & 0x20, 0);
    /* The ROM by the SA-1's map: a HiROM address of block 2. */
    c0 = s->sa1.clock;
    dma(s, 0x80, 0xE12345, 0x0400, 0x100);
    CHECK(memcmp(s->sa1.iram + 0x400, s->rom + 0x212345, 0x100) == 0);
    CHECK_EQ(s->sa1.clock - c0, 0x100 * 2);
    CHECK(C(s)->irq_line);
    SW(0x00220B, 0x20);
    /* ROM -> BW-RAM, BW-RAM -> I-RAM, I-RAM -> BW-RAM: 4 clocks a byte. The write protection is the processors'. */
    memset(s->sram, 0, 0x40000);
    c0 = s->sa1.clock;
    dma(s, 0x84, 0x009000, 0x012340, 0x300);
    CHECK(memcmp(s->sram + 0x12340, s->rom + 0x1000, 0x300) == 0);
    CHECK_EQ(s->sa1.clock - c0, 0x300 * 4);
    CHECK(snes_save_dirty(s));
    fill(s->sram + 0x30000, 0x80, 3);
    c0 = s->sa1.clock;
    dma(s, 0x81, 0x030000, 0x0700, 0x80);
    CHECK(memcmp(s->sa1.iram + 0x700, s->sram + 0x30000, 0x80) == 0);
    CHECK_EQ(s->sa1.clock - c0, 0x80 * 4);
    fill(s->sa1.iram + 0x200, 0x40, 4);
    c0 = s->sa1.clock;
    dma(s, 0x86, 0x0200, 0x03FF00, 0x40);
    CHECK(memcmp(s->sram + 0x3FF00, s->sa1.iram + 0x200, 0x40) == 0);
    CHECK_EQ(s->sa1.clock - c0, 0x40 * 4);
    /* Not enabled, the same memory on both ends, the reserved source, the wrong DDA byte: nothing moves. */
    memset(s->sa1.iram, 0x11, 0x800);
    memset(s->sram, 0x22, 0x1000);
    SW(0x00220B, 0x20);
    c0 = s->sa1.clock;
    dma(s, 0x00, 0x009000, 0x0100, 0x10);
    dma(s, 0x82, 0x0000, 0x0100, 0x10); /* I-RAM -> I-RAM */
    dma(s, 0x85, 0x000000, 0x000100, 0x10); /* BW-RAM -> BW-RAM */
    dma(s, 0x83, 0x000000, 0x0100, 0x10);
    SW(0x002230, 0x84), SW(0x002235, 0x00), SW(0x002236, 0x01); /* to BW-RAM: only $2237 starts */
    SW(0x002230, 0x80), SW(0x002237, 0x00);                     /* to I-RAM: only $2236 */
    CHECK_EQ(s->sa1.iram[0x100], 0x11);
    CHECK_EQ(s->sram[0x100], 0x22);
    CHECK_EQ(s->sa1.clock, c0);
    CHECK_EQ(SR(0x002301) & 0x20, 0);
    snes_destroy(s);

    /* From a program: the instruction after the start runs only when the transfer is over. */
    static const uint8_t prog[] = {0xA9, 0x80, 0x8D, 0x30, 0x22, 0xA9, 0x00, 0x8D, 0x32, 0x22, 0xA9, 0x90, 0x8D, 0x33, 0x22,
                                   0x9C, 0x34, 0x22, 0x9C, 0x38, 0x22, 0xA9, 0x04, 0x8D, 0x39, 0x22, /* DTC $0400 */
                                   0x9C, 0x35, 0x22, 0xA9, 0x04, 0x8D, 0x36, 0x22,                   /* DDA $0400: go */
                                   0xE8, 0x80, 0xFE};                                                /* INX; BRA self */
    s = snestu_sa1_machine(1024, 0x35, 5);
    fill(s->rom + 0x1000, 0x400, 5);
    memcpy(s->sa1.iram, prog, sizeof prog);
    s->sa1.iram[0x7FF] = (uint8_t)~s->rom[0x13FF];
    W(0x2203, 0x00), W(0x2204, 0x00), W(0x2200, 0x00);
    for (int i = 0; i < 200 && s->sa1.iram[0x7FF] != s->rom[0x13FF]; i++) s->clock += 8, snes_debug_chip_sync(s);
    CHECK(memcmp(s->sa1.iram + 0x400, s->rom + 0x1000, 0x400) == 0);
    CHECK_EQ(C(s)->x, 0);
    CHECK(s->sa1.clock > s->clock + 0x400 * 2 - 200); /* its clock is at the transfer's end */
    s->clock += 0x400 * 2 + 100;
    snes_debug_chip_sync(s);
    CHECK_EQ(C(s)->x, 1);
    snes_destroy(s);
}

static const uint8_t depth_code[] = {2, 1, 0}; /* CDMA bits 0-1 for 2, 4, 8 bits a pixel */

/* Pixel n of a packed bitmap: the first pixel in a byte's low bits. */
static unsigned packed(const uint8_t *bm, unsigned bpp, uint32_t n) {
    return bpp == 8 ? bm[n] : bpp == 4 ? bm[n >> 1] >> (n & 1) * 4 & 15 : bm[n >> 2] >> (n & 3) * 2 & 3;
}

/* Byte k of a planar tile whose row r, column x is px(r, x): plane pairs 16 bytes apart, a row's two planes side by
 * side, the left pixel in bit 7. */
static uint8_t planar(const uint8_t px[8][8], unsigned k) {
    unsigned row = (k & 15) >> 1, plane = (k >> 4) * 2 + (k & 1);
    uint8_t v = 0;
    for (unsigned x = 0; x < 8; x++) v |= (uint8_t)((px[row][x] >> plane & 1) << (7 - x));
    return v;
}

static void cpu_dma_to_vram(snes_t *s, uint32_t from, uint16_t n) {
    W(0x2100, 0x80);
    W(0x2115, 0x80), W(0x2116, 0x00), W(0x2117, 0x00);
    W(0x4300, 0x01), W(0x4301, 0x18);
    W(0x4302, (uint8_t)from), W(0x4303, (uint8_t)(from >> 8)), W(0x4304, (uint8_t)(from >> 16));
    W(0x4305, (uint8_t)n), W(0x4306, (uint8_t)(n >> 8));
    W(0x420B, 0x01);
    for (int i = 0; i < 100000 && s->dma.active; i++) snes_debug_step(s);
}

TEST(snes_sa1_conv_type1) {
    static const unsigned widths[] = {1, 8, 32};
    for (int d = 0; d < 3; d++)
        for (int w = 0; w < 3; w++) {
            unsigned bpp = 2u << d, bpc = bpp * 8, wide = widths[w], wcode = w == 0 ? 0 : w == 1 ? 3 : 5;
            uint32_t sda = 0x1000, n = 2 * wide * bpc; /* two rows of characters */
            snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
            fill(s->sram, 0x8000, 7 + (uint32_t)(d * 3 + w));
            /* Before the conversion is set up the CPU reads BW-RAM as it is. */
            CHECK_EQ(R(0x400000 + sda), s->sram[sda]);
            SW(0x002230, 0xB0); /* the SA-1: character conversion, type 1 */
            W(0x2232, (uint8_t)sda), W(0x2233, (uint8_t)(sda >> 8)), W(0x2234, 0x00);
            W(0x2231, (uint8_t)(depth_code[d] | wcode << 2));
            CHECK_EQ(R(0x2300) & 0x20, 0);
            W(0x2235, 0x00), W(0x2236, 0x04); /* DDA: the I-RAM buffer; the SA-1 says it is ready */
            CHECK_EQ(R(0x2300) & 0x20, 0x20);
            uint64_t at;
            W(0x2201, 0x20);
            CHECK(snes_coproc_irq(s, &at));
            W(0x2202, 0x20);
            CHECK(!snes_coproc_irq(s, &at));
            cpu_dma_to_vram(s, 0x400000 + sda, (uint16_t)n);
            int bad = 0;
            for (uint32_t i = 0; i < n; i++) {
                uint32_t t = i / bpc, cx = t % wide, cy = t / wide;
                uint8_t px[8][8];
                for (unsigned r = 0; r < 8; r++)
                    for (unsigned x = 0; x < 8; x++)
                        px[r][x] = (uint8_t)packed(s->sram + sda, bpp, (cy * 8 + r) * wide * 8 + cx * 8 + x);
                if (s->ppu.vram[i] != planar(px, i % bpc)) bad++;
            }
            CHECK_EQ(bad, 0);
            CHECK_EQ(s->ppu.vram[n], 0); /* nothing past the count */
            /* The last characters went through the I-RAM buffer at DDA, two characters long. */
            CHECK(memcmp(s->sa1.iram + 0x400, s->ppu.vram + n - 2 * bpc, 2 * bpc) == 0);
            /* CDMA bit 7 ends it: BW-RAM as it is again. */
            SW(0x002231, 0x80);
            CHECK_EQ(R(0x400000 + sda), s->sram[sda]);
            CHECK_EQ(R(0x400001 + sda), s->sram[sda + 1]);
            snes_destroy(s);
        }
}

TEST(snes_sa1_conv_type2) {
    for (int d = 0; d < 3; d++) {
        unsigned bpp = 2u << d, bpc = bpp * 8;
        snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
        memset(s->sa1.iram, 0xEE, 0x800);
        SW(0x002230, 0xA0);              /* enabled, character conversion, type 2 */
        SW(0x002231, depth_code[d]);
        SW(0x002235, 0x00), SW(0x002236, 0x03); /* DDA $0300 */
        uint8_t px[3][8][8];
        fill(&px[0][0][0], sizeof px, 99 + (uint32_t)d);
        for (unsigned t = 0; t < 3; t++) {
            for (unsigned y = 0; y < 8; y++)
                for (unsigned x = 0; x < 8; x++) {
                    SW(0x002240 + x + (y & 1) * 8, px[t][y][x]); /* the rows go to the two halves of BRF in turn */
                    px[t][y][x] &= (uint8_t)((1u << bpp) - 1);
                }
            /* The first character at DDA, the second behind it, the third over the first. */
            const uint8_t *got = s->sa1.iram + 0x300 + (t & 1) * bpc;
            int bad = 0;
            for (unsigned k = 0; k < bpc; k++)
                if (got[k] != planar(px[t], k)) bad++;
            CHECK_EQ(bad, 0);
        }
        CHECK_EQ(s->sa1.iram[0x2FF], 0xEE);
        CHECK_EQ(s->sa1.iram[0x300 + 2 * bpc], 0xEE);
        /* A row is converted when its eighth pixel is written, not before. */
        memset(s->sa1.iram + 0x300, 0, 2 * bpc);
        SW(0x002235, 0x00), SW(0x002236, 0x03); /* DDA again: the buffer's first row */
        for (unsigned x = 0; x < 7; x++) SW(0x002240 + x, 0xFF);
        CHECK_EQ(s->sa1.iram[0x300], 0);
        SW(0x002247, 0xFF);
        CHECK_EQ(s->sa1.iram[0x300], 0xFF);
        CHECK_EQ(s->sa1.iram[0x301], 0xFF);
        /* With DCNT's enable clear the pixels are only kept. */
        SW(0x002230, 0x20);
        memset(s->sa1.iram + 0x300, 0, 2 * bpc);
        for (unsigned x = 0; x < 8; x++) SW(0x002240 + x, 0xFF);
        CHECK_EQ(s->sa1.iram[0x300], 0);
        snes_destroy(s);
    }
}

TEST(snes_sa1_dma_edges) {
    /* Review Focus 2. DTC = 0 moves nothing (and still ends); 65,535 bytes wrap in I-RAM's 2 KiB. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 1); /* 2 KiB of BW-RAM */
    memset(s->sa1.iram, 0x11, 0x800);
    uint64_t c0 = s->sa1.clock;
    dma(s, 0x80, 0x008000, 0x0000, 0);
    CHECK_EQ(s->sa1.iram[0], 0x11);
    CHECK_EQ(s->sa1.clock, c0);
    CHECK_EQ(SR(0x002301) & 0x20, 0x20);
    SW(0x00220B, 0x20);
    dma(s, 0x80, 0xC00001, 0x07F0, 0xFFFF);
    CHECK_EQ(s->sa1.clock - c0, 0xFFFFu * 2);
    for (unsigned i = 0xFFFF - 0x800; i < 0xFFFF; i++) /* the last 2,048 bytes are the ones that stay */
        if (s->sa1.iram[(0x7F0 + i) & 0x7FF] != s->rom[(1 + i) & 0xFFFFF]) {
            CHECK(false);
            break;
        }
    /* A destination across BW-RAM's end (folded by its size), a source at the top of the address space. */
    dma(s, 0x84, 0xFFFFF0, 0x03FFF0, 0x40);
    CHECK_EQ(s->sram[0x7F0], s->rom[0xFFFF0]);
    dma(s, 0x86, 0x07FF, 0x03FFFF, 0xFFFF);
    dma(s, 0x81, 0x03FFFF, 0x07FF, 0xFFFF);
    /* Character conversion at its widest and deepest, at the end of BW-RAM, and with the reserved depth and widths. */
    for (unsigned cdma = 0; cdma < 0x80; cdma++) {
        SW(0x002230, 0xB0);
        W(0x2232, 0xF0), W(0x2233, 0xFF), W(0x2234, 0x03);
        W(0x2231, (uint8_t)cdma);
        W(0x2235, 0xFF), W(0x2236, 0x07);
        (void)R(0x400000), (void)R(0x43FFFF), (void)R(0x4FFFFF), (void)R(0x007FFF);
        SW(0x002230, 0xA0);
        SW(0x002231, (uint8_t)cdma);
        SW(0x002235, 0xFF), SW(0x002236, 0x07);
        for (unsigned i = 0; i < 64; i++) SW(0x002240 + (i & 15), (uint8_t)i);
    }
    snes_destroy(s);
    /* No BW-RAM at all. */
    s = snestu_sa1_machine(1024, 0x34, 0);
    dma(s, 0x84, 0x008000, 0x000000, 0x100);
    dma(s, 0x81, 0x000000, 0x0000, 0x100);
    SW(0x002230, 0xB0);
    W(0x2235, 0x00), W(0x2236, 0x00);
    (void)R(0x400000);
    snes_destroy(s);
}

/* The CPU's DMA copies one BW-RAM byte 256 times to WRAM while the SA-1 keeps adding 1 to it. */
static uint32_t dma_race(uint8_t *first, uint8_t *last) {
    static const uint8_t prog[] = {0xA9, 0x80, 0x8D, 0x27, 0x22, 0xEE, 0x00, 0x60, 0x80, 0xFB}; /* CBWE; INC $6000 */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    s->sram[0] = 0;
    memcpy(s->sa1.iram, prog, sizeof prog);
    W(0x2203, 0x00), W(0x2204, 0x00), W(0x2200, 0x00);
    W(0x2181, 0x00), W(0x2182, 0x10), W(0x2183, 0x00);
    W(0x4300, 0x08), W(0x4301, 0x80); /* A fixed, to $2180 */
    W(0x4302, 0x00), W(0x4303, 0x00), W(0x4304, 0x40);
    W(0x4305, 0x00), W(0x4306, 0x01);
    W(0x420B, 0x01);
    for (int i = 0; i < 100000 && s->dma.active; i++) snes_debug_step(s);
    *first = s->wram[0x1000], *last = s->wram[0x10FF];
    uint32_t crc = snestu_crc32(s->wram + 0x1000, 0x100) ^ (uint32_t)s->sa1.clock;
    snes_destroy(s);
    return crc;
}

TEST(snes_sa1_dma_vs_cpu) {
    /* Review Focus 4: the bytes the DMA saw change as the SA-1 runs between them, and two runs see the same. */
    uint8_t f1, l1, f2, l2;
    uint32_t a = dma_race(&f1, &l1), b = dma_race(&f2, &l2);
    CHECK_EQ(a, b);
    CHECK_EQ(f1, f2);
    CHECK_EQ(l1, l2);
    CHECK((uint8_t)(l1 - f1) >= 20);  /* about one INC every four bytes */
    CHECK((uint8_t)(l1 - f1) <= 128);
}

TEST(snes_sa1_cpu_dma_iram) {
    /* The CPU's own DMA reaches I-RAM at $3000-$37FF (it reads conversion type 2's tiles from there, fullsnes):
     * memory on the A bus, though it sits among the registers. Writing needs SIWP's bit. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    fill(s->sa1.iram, 0x800, 21);
    W(0x2181, 0x00), W(0x2182, 0x10), W(0x2183, 0x00);
    W(0x4300, 0x00), W(0x4301, 0x80);                     /* A -> $2180 */
    W(0x4302, 0xF0), W(0x4303, 0x35), W(0x4304, 0x80);    /* from $80:35F0 */
    W(0x4305, 0x40), W(0x4306, 0x00);
    W(0x420B, 0x01);
    for (int i = 0; i < 1000 && s->dma.active; i++) snes_debug_step(s);
    CHECK(memcmp(s->wram + 0x1000, s->sa1.iram + 0x5F0, 0x40) == 0);
    /* B -> A into I-RAM: only the block SIWP allows. */
    memset(s->sa1.iram, 0x11, 0x800);
    W(0x2229, 0x04);                                      /* block 2: $3200-$32FF */
    W(0x2181, 0x00), W(0x2182, 0x10), W(0x2183, 0x00);
    W(0x4300, 0x80);
    W(0x4302, 0xF8), W(0x4303, 0x31), W(0x4304, 0x00);    /* to $00:31F8 on */
    W(0x4305, 0x10), W(0x4306, 0x00);
    W(0x420B, 0x01);
    for (int i = 0; i < 1000 && s->dma.active; i++) snes_debug_step(s);
    CHECK_EQ(s->sa1.iram[0x1FF], 0x11);
    CHECK(memcmp(s->sa1.iram + 0x200, s->wram + 0x1008, 8) == 0);
    /* The registers beside it are still not memory for DMA: the open bus. */
    W(0x2181, 0x00), W(0x2182, 0x20), W(0x2183, 0x00);
    W(0x4300, 0x08), W(0x4302, 0x00), W(0x4303, 0x23), W(0x4304, 0x00); /* $00:2300 (SFR), fixed */
    W(0x4305, 0x04), W(0x4306, 0x00);
    snes_sa1_bus_write(s, 0x002209, 0x0F);
    W(0x420B, 0x01);
    for (int i = 0; i < 1000 && s->dma.active; i++) snes_debug_step(s);
    CHECK(s->wram[0x2000] != 0x0F);
    snes_destroy(s);
    /* A plain cartridge's DMA from $3000 reads the open bus, as before. */
    s = snestu_machine(SNES_MAP_LOROM, 64, 0x00, 0x00);
    s->wram[0x1000] = 0x77;
    W(0x2181, 0x00), W(0x2182, 0x10), W(0x2183, 0x00);
    W(0x4300, 0x00), W(0x4301, 0x80), W(0x4302, 0x00), W(0x4303, 0x30), W(0x4304, 0x00);
    W(0x4305, 0x01), W(0x4306, 0x00);
    uint8_t bus = s->mdr;
    W(0x420B, 0x01);
    for (int i = 0; i < 1000 && s->dma.active; i++) snes_debug_step(s);
    CHECK(s->wram[0x1000] != 0x77 || bus == 0x77);
    snes_destroy(s);
}

TEST(snes_sa1_dma_restarted) {
    /* A start while the last transfer's time still runs is ignored (found by the 21b review): the CPU can write DDA
     * too, and a loop of such writes would run the chip's clock away and copy megabytes a frame. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    SW(0x002230, 0x80);
    fill(s->rom, 0x10, 31), fill(s->rom + 0xF000, 0x1000, 32);
    SW(0x002232, 0x00), SW(0x002233, 0x00), SW(0x002234, 0xC0); /* from $C0:0000: the ROM's first 64 KiB */
    SW(0x002238, 0xFF), SW(0x002239, 0xFF);
    W(0x2235, 0x00);
    for (int i = 0; i < 100; i++) W(0x2236, 0x00);
    CHECK(s->sa1.clock > s->clock + 100000);          /* one transfer is under way */
    CHECK(s->sa1.clock <= s->clock + 65535 * 2);      /* and only one */
    size_t n = snes_state_size(s);
    uint8_t *st = malloc(n);
    CHECK_EQ(snes_state_save(s, st, n), n);
    CHECK_EQ(snes_state_load(s, st, n), SNES_OK);     /* the core loads what it saved */
    free(st);
    /* When its time is over the next start counts again. */
    s->clock += 65535 * 2 + 100;
    snes_debug_chip_sync(s);
    memset(s->sa1.iram, 0x11, 0x800);
    W(0x2236, 0x00);
    CHECK_EQ(s->sa1.iram[0x7FF], s->rom[0xF7FF]); /* 65,535 bytes into 2 KiB: the last ones stay */
    CHECK_EQ(s->sa1.iram[0x000], s->rom[0xF800]);
    snes_destroy(s);
}
