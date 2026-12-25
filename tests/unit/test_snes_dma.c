#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 9: DMA and HDMA. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

/* Channel ch: DMAPx, BBADx, the A-bus address and the byte count (or HDMA's indirect bank in das_bank). */
static void channel(snes_t *s, int ch, uint8_t dmap, uint8_t bbad, uint32_t a, uint16_t count) {
    uint32_t r = 0x4300 + (uint32_t)ch * 0x10;
    w(s, r + 0, dmap);
    w(s, r + 1, bbad);
    w(s, r + 2, (uint8_t)a);
    w(s, r + 3, (uint8_t)(a >> 8));
    w(s, r + 4, (uint8_t)(a >> 16));
    w(s, r + 5, (uint8_t)count);
    w(s, r + 6, (uint8_t)(count >> 8));
}

/* Starts DMA on the channels in mask and runs until it is done. */
static void dma(snes_t *s, uint8_t mask) {
    w(s, 0x420B, mask);
    for (int i = 0; i < 1000000 && s->dma.active; i++) snes_debug_step(s);
    CHECK(!s->dma.active);
}

TEST(snes_dma_modes) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    for (int i = 0; i < 8; i++) s->wram[0x1000 + i] = (uint8_t)(0x11 * (i + 1));
    /* Mode 1 to VMDATAL / VMDATAH. */
    w(s, 0x2115, 0x80);
    w(s, 0x2116, 0x00);
    w(s, 0x2117, 0x00);
    channel(s, 0, 0x01, 0x18, 0x7E1000, 4);
    dma(s, 0x01);
    CHECK_EQ(s->ppu.vram[0], 0x11);
    CHECK_EQ(s->ppu.vram[1], 0x22);
    CHECK_EQ(s->ppu.vram[2], 0x33);
    CHECK_EQ(s->ppu.vram[3], 0x44);
    CHECK_EQ(s->dma.ch[0].das, 0);           /* the count runs down to 0 */
    CHECK_EQ(s->dma.ch[0].a1t, 0x1004);      /* and the address on */
    /* Mode 0 to CGDATA and to OAMDATA, on channel 7. */
    w(s, 0x2121, 0x00);
    channel(s, 7, 0x00, 0x22, 0x7E1000, 4);
    dma(s, 0x80);
    CHECK_EQ(s->ppu.cgram[0], 0x11);
    CHECK_EQ(s->ppu.cgram[3], 0x44 & 0x7F);
    w(s, 0x2102, 0x00);
    w(s, 0x2103, 0x00);
    channel(s, 3, 0x00, 0x04, 0x7E1000, 4);
    dma(s, 0x08);
    CHECK_EQ(s->ppu.oam[0], 0x11);
    CHECK_EQ(s->ppu.oam[3], 0x44);
    /* ROM into WRAM through $2180. */
    for (int i = 0; i < 4; i++) s->rom[0x10000 + i] = (uint8_t)(0xA0 + i); /* bank 2, $8000 */
    w(s, 0x2181, 0x00);
    w(s, 0x2182, 0x20);
    w(s, 0x2183, 0x00);
    channel(s, 1, 0x00, 0x80, 0x028000, 4);
    dma(s, 0x02);
    CHECK_EQ(s->wram[0x2000], 0xA0);
    CHECK_EQ(s->wram[0x2003], 0xA3);
    /* B to A: VRAM back into WRAM through the read port (the buffer was filled by the address write). */
    w(s, 0x2116, 0x00);
    w(s, 0x2117, 0x00);
    channel(s, 2, 0x81, 0x39, 0x7E3000, 4);
    dma(s, 0x04);
    CHECK_EQ(s->wram[0x3000], 0x11);
    CHECK_EQ(s->wram[0x3001], 0x22);
    CHECK_EQ(s->wram[0x3002], 0x11); /* word 0 twice: the buffer refills from the address before it steps (Task 7) */
    CHECK_EQ(s->wram[0x3003], 0x22);
    /* The B-bus patterns of modes 0-7, seen in WH0-WH3 ($2126-$2129) after 8 bytes 1..8. */
    for (int i = 0; i < 8; i++) s->wram[0x1100 + i] = (uint8_t)(i + 1);
    static const uint8_t want[8][4] = {{8, 0, 0, 0}, {7, 8, 0, 0}, {8, 0, 0, 0}, {6, 8, 0, 0},
                                       {5, 6, 7, 8}, {7, 8, 0, 0}, {8, 0, 0, 0}, {6, 8, 0, 0}};
    for (int mode = 0; mode < 8; mode++) {
        for (int r = 0; r < 4; r++) w(s, 0x2126 + (uint32_t)r, 0);
        channel(s, 0, (uint8_t)mode, 0x26, 0x7E1100, 8);
        dma(s, 0x01);
        for (int r = 0; r < 4; r++) CHECK_EQ(s->ppu.wh[r], want[mode][r]);
    }
    /* A-bus step: decrement, and fixed. */
    channel(s, 0, 0x10, 0x26, 0x7E1107, 2); /* bit 4: down */
    dma(s, 0x01);
    CHECK_EQ(s->ppu.wh[0], 7);
    CHECK_EQ(s->dma.ch[0].a1t, 0x1105);
    channel(s, 0, 0x08, 0x26, 0x7E1102, 3); /* bit 3: fixed */
    dma(s, 0x01);
    CHECK_EQ(s->ppu.wh[0], 3);
    CHECK_EQ(s->dma.ch[0].a1t, 0x1102);
    /* The registers read back; $43xB and $43xF are one spare byte. */
    CHECK_EQ(snes_debug_read(s, 0x4300), 0x08);
    CHECK_EQ(snes_debug_read(s, 0x4301), 0x26);
    w(s, 0x430B, 0x5A);
    CHECK_EQ(snes_debug_read(s, 0x430F), 0x5A);
    snes_destroy(s);
}

TEST(snes_dma_timing) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    channel(s, 0, 0x00, 0x26, 0x7E1000, 10);
    channel(s, 1, 0x00, 0x27, 0x7E1000, 5);
    snestu_go(s, 10, 5); /* far from the refresh pause; the write ends 3 clocks past an 8-clock edge */
    w(s, 0x420B, 0x03);
    uint64_t at = s->clock; /* the write cycle's end */
    while (s->dma.active) snes_debug_step(s); /* line events (the draw point) come in between */
    /* Aligned to 8 clocks, 8 of overhead, then 8 a channel and 8 a byte. */
    uint64_t start = (at + 7) & ~(uint64_t)7;
    CHECK_EQ(s->clock - start, 8 + (8 + 10 * 8) + (8 + 5 * 8));
    snes_destroy(s);
}

/* Review Focus 2. */
TEST(snes_dma_wraps) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    s->wram[0xFFFF] = 0x12;
    s->wram[0x0000] = 0x34;
    s->wram[0x10000] = 0x56;
    w(s, 0x2121, 0x00);
    channel(s, 0, 0x00, 0x22, 0x7EFFFF, 2); /* the A-bus address wraps inside its bank */
    dma(s, 0x01);
    CHECK_EQ(s->ppu.cgram[0], 0x12);
    CHECK_EQ(s->ppu.cgram[1], 0x34);
    CHECK_EQ(s->dma.ch[0].a1t, 0x0001);
    CHECK_EQ(s->dma.ch[0].a1b, 0x7E);
    /* A count of 0 is 65,536 bytes: the WRAM port gets $7F:0000-$7F:FFFF and wraps back to $7F:0000... */
    s->rom[0x8000] = 0x77; /* bank 1, $8000 */
    w(s, 0x2181, 0x00);
    w(s, 0x2182, 0x00);
    w(s, 0x2183, 0x01);
    channel(s, 0, 0x08, 0x80, 0x018000, 0);
    dma(s, 0x01);
    CHECK_EQ(s->wram[0x10000], 0x77);
    CHECK_EQ(s->wram[0x1FFFF], 0x77);
    CHECK_EQ(s->wram[0x0FFFF], 0x12);
    CHECK_EQ(s->wmadd, 0x00000); /* $1FFFF + 1 wraps to 0 */
    CHECK_EQ(s->dma.ch[0].das, 0);
    snes_destroy(s);
}

/* Review Focus 4: eight channels of 65,536 bytes, over ten frames; each frame still ends at its VBlank. */
TEST(snes_dma_longer_than_frame) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    for (int ch = 0; ch < 8; ch++) channel(s, ch, 0x08, 0x22, 0x018000, 0);
    s->wram[0x10] = 0;
    const uint8_t code[] = {0xA9, 0xFF, 0x8D, 0x0B, 0x42, 0xEE, 0x10, 0x00, 0xDB}; /* LDA #$FF; STA $420B; INC $10; STP */
    snestu_code(s, 0x7E0400, code, sizeof code);
    snes_run_frame(s); /* the DMA starts early in this frame */
    CHECK(s->dma.active);
    uint64_t t = s->clock;
    int frames = 0;
    while (s->dma.active && frames < 20) {
        CHECK_EQ(s->wram[0x10], 0); /* the CPU waits */
        uint64_t f = snes_debug_frames(s);
        snes_run_frame(s);
        CHECK_EQ(snes_debug_frames(s), f + 1);
        CHECK_EQ(s->io.v, 225);
        int64_t d = (int64_t)(s->clock - t) - (s->io.field ? 357368 : 357364);
        CHECK(d > -100 && d < 100);
        t = s->clock;
        frames++;
    }
    CHECK(frames >= 10 && frames <= 13); /* 8 x (8 + 65,536 x 8) clocks, plus the refresh pauses */
    snes_run_frame(s);
    CHECK_EQ(s->wram[0x10], 1); /* the next instruction ran after it */
    snes_destroy(s);
}

/* To the next frame's start, before its HDMA set-up. */
static void next_frame(snes_t *s) {
    snestu_go(s, 0, 0);
}

/* The line's HDMA point has passed: the transfers of line v are in. */
static void after_hdma(snes_t *s, int v) {
    snestu_go(s, v, 1200);
    snes_sync(s);
}

TEST(snes_hdma_direct) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    uint8_t *t = s->wram + 0x4000;
    for (int i = 0; i < 11; i++) t[i * 3] = 1, t[i * 3 + 1] = (uint8_t)(i * 3), t[i * 3 + 2] = (uint8_t)(i & 1);
    t[33] = 0;
    channel(s, 2, 0x02, 0x0D, 0x7E4000, 0); /* mode 2 (one register twice) to BG1HOFS */
    w(s, 0x420C, 0x04);
    next_frame(s);
    for (int v = 0; v <= 10; v++) {
        after_hdma(s, v);
        CHECK_EQ(s->ppu.hofs[0] & 0x3FF, (unsigned)((v & 1) << 8 | v * 3));
    }
    after_hdma(s, 20); /* ended: the last value stays */
    CHECK_EQ(s->ppu.hofs[0] & 0x3FF, 30u);
    CHECK_EQ(s->dma.ch[2].a2a, 0x4022); /* one past the terminating 0 */
    snes_destroy(s);
}

TEST(snes_hdma_indirect) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* [count, address] entries; the data in bank $7F (DASBx). */
    const uint8_t table[] = {0x02, 0x00, 0x50, 0x81, 0x10, 0x50, 0x00};
    memcpy(s->wram + 0x4000, table, sizeof table);
    s->wram[0x15000] = 0xAA;
    s->wram[0x15010] = 0xBB;
    channel(s, 0, 0x40, 0x26, 0x7E4000, 0); /* indirect, mode 0, to WH0 */
    w(s, 0x4307, 0x7F);
    w(s, 0x420C, 0x01);
    next_frame(s);
    after_hdma(s, 0);
    CHECK_EQ(s->ppu.wh[0], 0xAA);
    CHECK_EQ(s->dma.ch[0].das, 0x5001);
    s->ppu.wh[0] = 0;
    after_hdma(s, 1); /* not repeating: nothing on the second line */
    CHECK_EQ(s->ppu.wh[0], 0);
    after_hdma(s, 2);
    CHECK_EQ(s->ppu.wh[0], 0xBB);
    snes_destroy(s);
}

TEST(snes_hdma_repeat) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t table[] = {0x83, 0x01, 0x02, 0x03, 0x02, 0x04, 0x00};
    memcpy(s->wram + 0x4000, table, sizeof table);
    channel(s, 5, 0x00, 0x26, 0x7E4000, 0);
    w(s, 0x420C, 0x20);
    next_frame(s);
    static const uint8_t want[] = {1, 2, 3, 4};
    for (int v = 0; v < 4; v++) {
        after_hdma(s, v);
        CHECK_EQ(s->ppu.wh[0], want[v]);
    }
    s->ppu.wh[0] = 0xEE;
    after_hdma(s, 4); /* line 4: the count runs on without a transfer */
    CHECK_EQ(s->ppu.wh[0], 0xEE);
    snes_destroy(s);
}

/* Review Focus 2: a table across its bank's end wraps inside the bank. */
TEST(snes_hdma_table_wraps) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    s->wram[0xFFFE] = 0x01, s->wram[0xFFFF] = 0x31;
    s->wram[0x0000] = 0x01, s->wram[0x0001] = 0x32, s->wram[0x0002] = 0x00;
    s->wram[0x10000] = 0x01, s->wram[0x10001] = 0x99; /* not read */
    channel(s, 1, 0x00, 0x26, 0x7EFFFE, 0);
    w(s, 0x420C, 0x02);
    next_frame(s);
    after_hdma(s, 0);
    CHECK_EQ(s->ppu.wh[0], 0x31);
    after_hdma(s, 1);
    CHECK_EQ(s->ppu.wh[0], 0x32);
    CHECK_EQ(s->dma.ch[1].a2a, 0x0003);
    /* An indirect address at $FFFF reads its data across the wrap in its own bank. */
    s->wram[0x4000] = 0x01, s->wram[0x4001] = 0xFF, s->wram[0x4002] = 0xFF, s->wram[0x4003] = 0x00;
    s->wram[0x1FFFF] = 0x41, s->wram[0x10000] = 0x42;
    channel(s, 1, 0x41, 0x26, 0x7E4000, 0); /* indirect, mode 1: WH0, WH1 */
    w(s, 0x4317, 0x7F);
    after_hdma(s, 0);
    CHECK_EQ(s->ppu.wh[0], 0x41);
    CHECK_EQ(s->ppu.wh[1], 0x42);
    snes_destroy(s);
}

TEST(snes_hdma_init_each_frame) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t table[] = {0x01, 0x05, 0x01, 0x06, 0x00};
    memcpy(s->wram + 0x4000, table, sizeof table);
    channel(s, 0, 0x00, 0x26, 0x7E4000, 0);
    w(s, 0x420C, 0x01);
    next_frame(s);
    after_hdma(s, 1);
    CHECK_EQ(s->ppu.wh[0], 6);
    after_hdma(s, 0); /* the next frame starts over at the table's start */
    CHECK_EQ(s->ppu.wh[0], 5);
    snes_destroy(s);
}

TEST(snes_hdma_cuts_dma) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* Repeat for 127 lines: line n writes n to WH0. */
    s->wram[0x4000] = 0xFF;
    for (int i = 0; i < 127; i++) s->wram[0x4001 + i] = (uint8_t)i;
    s->wram[0x4080] = 0x00;
    channel(s, 3, 0x00, 0x26, 0x7E4000, 0);
    w(s, 0x420C, 0x08);
    next_frame(s);
    snestu_go(s, 5, 600);
    /* A DMA of 200 bytes from clock ~600 runs past the HDMA point (1,104): the HDMA comes in between. */
    channel(s, 0, 0x08, 0x22, 0x7E5000, 200);
    w(s, 0x2121, 0x00);
    w(s, 0x420B, 0x01);
    uint64_t at = (s->clock + 7) & ~(uint64_t)7;
    while (s->dma.active) snes_debug_step(s);
    CHECK_EQ(s->ppu.wh[0], 5);
    CHECK_EQ(s->ppu.cg_addr, 100); /* every byte arrived: 100 words */
    CHECK(s->clock - at > 8 + 8 + 200 * 8 + 18); /* longer by the HDMA's time */
    /* A channel used by both: the HDMA wins and the DMA on it stops. */
    snestu_go(s, 8, 600);
    channel(s, 3, 0x00, 0x22, 0x7E5000, 400);
    w(s, 0x420B, 0x08);
    while (s->dma.active) snes_debug_step(s);
    CHECK(s->dma.ch[3].das != 0); /* stopped with bytes left */
    CHECK_EQ(s->io.v, 8);
    snes_destroy(s);
}

TEST(snes_hdma_enable_midframe) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t table[] = {0x7F, 0x44, 0x00};
    memcpy(s->wram + 0x4000, table, sizeof table);
    channel(s, 0, 0x00, 0x26, 0x7E4000, 0);
    snestu_go(s, 0, 600);
    w(s, 0x420C, 0x01); /* after this frame's set-up: nothing until the next frame */
    after_hdma(s, 10);
    CHECK_EQ(s->ppu.wh[0], 0);
    after_hdma(s, 0);
    CHECK_EQ(s->ppu.wh[0], 0x44);
    s->ppu.wh[0] = 0;
    w(s, 0x420C, 0x00); /* off mid-frame: no more transfers */
    s->dma.ch[0].do_transfer = true;
    after_hdma(s, 5);
    CHECK_EQ(s->ppu.wh[0], 0);
    snes_destroy(s);
}

/* An IRQ raised during DMA is seen from the third CPU cycle counted from the $420B write (Sour's dma_irq_test's
 * README: two 2-cycle instructions run after an 8-bit write, one after a 16-bit write that also writes $420C). */
static uint16_t a_at_irq(bool wide) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    s->rom[0x7FFE] = 0x00, s->rom[0x7FFF] = 0x03; /* IRQ vectors (emulation, native): an STP at $0300 */
    s->rom[0x7FEE] = 0x00, s->rom[0x7FEF] = 0x03;
    s->wram[0x300] = 0xDB;
    channel(s, 0, 0x08, 0x26, 0x7E1000, 256);
    w(s, 0x4207, 200); /* dot 200: while the DMA runs */
    w(s, 0x4208, 0);
    static const uint8_t narrow[] = {0x58, 0xA9, 0x10, 0x8D, 0x00, 0x42, 0xA9, 0x00, 0xA2, 0x01, 0x8E, 0x0B, 0x42,
                                     0x1A, 0x1A, 0x1A, 0xDB}; /* CLI; LDA #$10; STA $4200; LDA #0; LDX #1; STX $420B; INC A x3 */
    static const uint8_t wide16[] = {0x18, 0xFB, 0xC2, 0x10, 0x58, 0xA9, 0x10, 0x8D, 0x00, 0x42, 0xA9, 0x00, 0xA2, 0x01,
                                     0x00, 0x8E, 0x0B, 0x42, 0x1A, 0x1A, 0x1A, 0xDB}; /* native, 16-bit X: STX writes $420B, $420C */
    snestu_code(s, 0x7E0400, wide ? wide16 : narrow, wide ? sizeof wide16 : sizeof narrow);
    snestu_go(s, 20, 0);
    for (int i = 0; i < 400 && !s->cpu.stp; i++) snes_debug_step(s);
    CHECK(s->cpu.stp);
    CHECK_EQ(s->cpu.pc, 0x0301); /* stopped in the handler */
    uint16_t a = s->cpu.a & 0xFF;
    snes_destroy(s);
    return a;
}

TEST(snes_dma_irq_after) {
    CHECK_EQ(a_at_irq(false), 2);
    CHECK_EQ(a_at_irq(true), 1);
}

/* fullsnes, "SNES DMA and HDMA Channel 0..7 Registers": every $43xx register holds $FF after power-on. A program
 * that starts channels it never set up (PeterLemon's 4 bpp 256 x 128 Super FX programs write the line number into
 * MDMAEN) then moves B -> A into ROM, which changes nothing, instead of A -> B into INIDISP. */
TEST(snes_dma_power_on_ff) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 32, 0x00, 0x00);
    int bad = 0;
    for (unsigned ch = 0; ch < 8; ch++)
        for (unsigned reg = 0; reg <= 0x0B; reg++) bad += snes_debug_read(s, 0x4300 + ch * 16 + reg) != 0xFF;
    CHECK_EQ(bad, 0);
    CHECK_EQ(s->dma.hdmaen, 0);
    for (int i = 0; i < 3; i++) snes_run_frame(s); /* HDMA is off: the registers alone start nothing */
    snes_destroy(s);
}
