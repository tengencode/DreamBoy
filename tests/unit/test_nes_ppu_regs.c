/* The picture chip's registers (NESdev wiki: "PPU registers", "PPU scrolling", "PPU memory map", "Open bus
 * behavior", "PPU OAM"). The registers are reached the way the CPU reaches them (nes_bus_read / nes_bus_write: one
 * CPU cycle each); the chip's own state is looked at directly. */
#include <stdlib.h>

#include "nestestutil.h"
#include "test.h"

static nes_t *boot(void) {
    static const uint8_t loop[] = {0x4C, 0x00, 0x80}; /* JMP $8000 */
    return nestu_boot(loop, sizeof loop);
}

static nes_t *boot_rom(size_t chr_kib, uint8_t flags6) {
    size_t size;
    uint8_t *rom = nestu_rom(32, chr_kib, 0, flags6, &size);
    nes_t *n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    return n;
}

static void set_addr(nes_t *n, uint16_t a) {
    nes_bus_write(n, 0x2006, (uint8_t)(a >> 8));
    nes_bus_write(n, 0x2006, (uint8_t)a);
}

static void poke(nes_t *n, uint16_t a, uint8_t v) {
    set_addr(n, a);
    nes_bus_write(n, 0x2007, v);
}

/* Runs dots until the chip's next dot is (line, dot). */
static void run_to(nes_t *n, int line, int dot) {
    for (long i = 0; n->ppu.line != line || n->ppu.dot != dot; i++) {
        if (i > 200000) { /* more than two frames: never reached */
            CHECK(!"position reached");
            return;
        }
        nes_ppu_dot(n);
    }
}

TEST(nes_ppu_ctrl) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2000, 0x03);
    CHECK_EQ(n->ppu.t & 0x0C00, 0x0C00); /* the nametable bits go to t bits 10-11 */
    nes_bus_write(n, 0x2000, 0x01);
    CHECK_EQ(n->ppu.t & 0x0C00, 0x0400);
    CHECK_EQ(n->ppu.ctrl, 0x01);

    /* The NMI enabled while the VBlank flag is set: an NMI, seen by the CPU in the next cycle; off and on again:
     * another. */
    run_to(n, 241, 5);
    CHECK(n->ppu.status & 0x80);
    CHECK(!n->cpu.nmi_edge);
    nes_bus_write(n, 0x2000, 0x80);
    CHECK(n->cpu.nmi_line);
    nes_bus_read(n, 0x0000);
    CHECK(n->cpu.nmi_edge);
    n->cpu.nmi_edge = false;
    nes_bus_write(n, 0x2000, 0x80); /* still on: no new edge */
    nes_bus_read(n, 0x0000);
    CHECK(!n->cpu.nmi_edge);
    nes_bus_write(n, 0x2000, 0x00);
    nes_bus_write(n, 0x2000, 0x80);
    nes_bus_read(n, 0x0000);
    CHECK(n->cpu.nmi_edge);

    nes_bus_write(n, 0x2001, 0x1E);
    CHECK_EQ(n->ppu.mask, 0x1E);
    nes_destroy(n);
}

TEST(nes_ppu_status) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2005, 0x00); /* w = 1 */
    nes_bus_write(n, 0x2000, 0x1F); /* the open-bus latch: $1F */
    CHECK(n->ppu.w);
    run_to(n, 241, 5);
    CHECK_EQ(nes_bus_read(n, 0x2002), 0x9F); /* VBlank, the low 5 bits open bus */
    CHECK_EQ(n->ppu.status & 0x80, 0);
    CHECK(!n->ppu.w);
    CHECK_EQ(nes_bus_read(n, 0x2002), 0x1F);
    nes_destroy(n);
}

TEST(nes_ppu_oam_regs) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2003, 0x10);
    nes_bus_write(n, 0x2004, 0xAA);
    nes_bus_write(n, 0x2004, 0xBB);
    nes_bus_write(n, 0x2004, 0xFF); /* byte 2 of a sprite: bits 2-4 do not exist */
    CHECK_EQ(nes_debug_oam(n)[0x10], 0xAA);
    CHECK_EQ(nes_debug_oam(n)[0x11], 0xBB);
    CHECK_EQ(nes_debug_oam(n)[0x12], 0xE3);
    CHECK_EQ(n->ppu.oam_addr, 0x13);
    nes_bus_write(n, 0x2003, 0x11);
    CHECK_EQ(nes_bus_read(n, 0x2004), 0xBB);
    CHECK_EQ(nes_bus_read(n, 0x2004), 0xBB); /* reads do not move OAMADDR */

    /* Rendering: a read in dots 1-64 of a visible line sees the secondary OAM being cleared ($FF); a write does not
     * land and moves OAMADDR by 4 (from 0: the sprite fetches of the line before set it to 0). */
    nes_bus_write(n, 0x2001, 0x18);
    run_to(n, 10, 20);
    CHECK_EQ(nes_bus_read(n, 0x2004), 0xFF);
    nes_bus_write(n, 0x2004, 0x55);
    CHECK_EQ(n->ppu.oam_addr, 0x04);
    CHECK_EQ(nes_debug_oam(n)[0x11], 0xBB);
    nes_destroy(n);
}

/* The NESdev wiki's "PPU scrolling" example, step by step. */
TEST(nes_ppu_scroll_regs) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2000, 0x00);
    nes_bus_read(n, 0x2002);
    CHECK(!n->ppu.w);
    nes_bus_write(n, 0x2005, 0x7D);
    CHECK_EQ(n->ppu.t, 0x000F);
    CHECK_EQ(n->ppu.x, 5);
    CHECK(n->ppu.w);
    nes_bus_write(n, 0x2005, 0x5E);
    CHECK_EQ(n->ppu.t, 0x616F);
    CHECK(!n->ppu.w);
    nes_bus_write(n, 0x2006, 0x3D);
    CHECK_EQ(n->ppu.t, 0x3D6F); /* bits 8-13, bit 14 cleared */
    CHECK(n->ppu.w);
    nes_bus_write(n, 0x2006, 0xF0);
    CHECK_EQ(n->ppu.t, 0x3DF0);
    CHECK_EQ(n->ppu.v, 0x3DF0);
    CHECK(!n->ppu.w);
    nes_bus_write(n, 0x2006, 0xFF); /* the high write keeps only 6 bits */
    CHECK_EQ(n->ppu.t, 0x3FF0);
    nes_destroy(n);
}

/* A $2007 read with a cycle before it, as a program's reads have (back-to-back reads behave apart). */
static uint8_t data_read(nes_t *n) {
    nes_tick(n);
    return nes_bus_read(n, 0x2007);
}

TEST(nes_ppu_data) {
    nes_t *n = boot();
    set_addr(n, 0x2000);
    nes_bus_write(n, 0x2007, 0x11);
    nes_bus_write(n, 0x2007, 0x22);
    CHECK_EQ(n->ppu.v, 0x2002);
    set_addr(n, 0x2000);
    data_read(n); /* the old buffer */
    CHECK_EQ(data_read(n), 0x11);
    CHECK_EQ(data_read(n), 0x22);

    nes_bus_write(n, 0x2000, 0x04); /* +32 */
    set_addr(n, 0x2100);
    nes_bus_write(n, 0x2007, 0x33);
    nes_bus_write(n, 0x2007, 0x44);
    CHECK_EQ(n->ppu.v, 0x2140);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x2120), 0x44);
    nes_bus_write(n, 0x2000, 0x00);

    /* The palette: read at once (6 bits, the top 2 from open bus); the buffer gets the nametable byte under it. */
    poke(n, 0x2F00, 0x55);
    poke(n, 0x3F00, 0xFF);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3F00), 0x3F);
    set_addr(n, 0x3F00);
    nes_bus_write(n, 0x2003, 0xC0); /* open bus $C0 */
    CHECK_EQ(nes_bus_read(n, 0x2007), 0xFF);
    set_addr(n, 0x2000);
    CHECK_EQ(nes_bus_read(n, 0x2007), 0x55);

    /* The palette's mirrors: $3F10 / 14 / 18 / 1C are $3F00 / 04 / 08 / 0C; the rest is its own; $3F20+ repeats. */
    poke(n, 0x3F10, 0x01);
    poke(n, 0x3F14, 0x02);
    poke(n, 0x3F1C, 0x03);
    poke(n, 0x3F11, 0x04);
    poke(n, 0x3F01, 0x05);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3F00), 0x01);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3F04), 0x02);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3F0C), 0x03);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3F11), 0x04);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3F01), 0x05);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3FE4), 0x02);

    /* $3000-$3EFF mirror the nametables; addresses wrap at $4000. */
    CHECK_EQ(nes_debug_ppu_peek(n, 0x3000), 0x11);
    set_addr(n, 0x3FFF);
    nes_bus_write(n, 0x2007, 0x3F);
    CHECK_EQ(n->ppu.v, 0x4000);
    CHECK_EQ(nes_debug_ppu_peek(n, 0x4400), 1); /* the peek wraps too ($0400 = CHR bank 1) */
    nes_destroy(n);
}

/* $2007 read on two cycles in a row (LDA $20F7,X with X = $10: the dummy read at $2007, then $2107): the second
 * still gets the buffer from before the first, whose refill lands later; both move the address and refill
 * (blargg's double_2007_read, one of its outcomes). */
TEST(nes_ppu_data_back_to_back) {
    nes_t *n = boot();
    set_addr(n, 0x2000);
    for (int i = 1; i <= 7; i++) nes_bus_write(n, 0x2007, (uint8_t)(i * 0x11));
    set_addr(n, 0x2001);
    data_read(n); /* the buffer: $22 */
    nes_debug_set_reg(n, NES_REG_X, 0x10);
    nestu_exec(n, (const uint8_t[]){0xBD, 0xF7, 0x20}, 3); /* LDA $20F7,X */
    CHECK_EQ(nes_debug_reg(n, NES_REG_A), 0x22);
    CHECK_EQ(n->ppu.v, 0x2004);
    CHECK_EQ(data_read(n), 0x44);
    nes_destroy(n);
}

TEST(nes_ppu_nametable_mirroring) {
    nes_t *h = boot_rom(8, 0x00); /* horizontal: $2000 = $2400, $2800 = $2C00 */
    poke(h, 0x2000, 0xA1);
    poke(h, 0x2800, 0xB2);
    CHECK_EQ(nes_debug_ppu_peek(h, 0x2400), 0xA1);
    CHECK_EQ(nes_debug_ppu_peek(h, 0x2C00), 0xB2);
    CHECK_EQ(nes_debug_ppu_peek(h, 0x2000), 0xA1);
    nes_destroy(h);

    nes_t *v = boot_rom(8, 0x01); /* vertical: $2000 = $2800, $2400 = $2C00 */
    poke(v, 0x2000, 0xA1);
    poke(v, 0x2400, 0xB2);
    CHECK_EQ(nes_debug_ppu_peek(v, 0x2800), 0xA1);
    CHECK_EQ(nes_debug_ppu_peek(v, 0x2C00), 0xB2);
    nes_destroy(v);

    nes_t *f = boot_rom(8, 0x08); /* four-screen: four tables of their own */
    poke(f, 0x2000, 1);
    poke(f, 0x2400, 2);
    poke(f, 0x2800, 3);
    poke(f, 0x2C00, 4);
    CHECK_EQ(nes_debug_ppu_peek(f, 0x2000), 1);
    CHECK_EQ(nes_debug_ppu_peek(f, 0x2400), 2);
    CHECK_EQ(nes_debug_ppu_peek(f, 0x2800), 3);
    CHECK_EQ(nes_debug_ppu_peek(f, 0x2FFF), 0);
    CHECK_EQ(nes_debug_ppu_peek(f, 0x2C00), 4);
    nes_destroy(f);
}

TEST(nes_ppu_chr) {
    nes_t *rom = boot_rom(8, 0); /* CHR-ROM: each 1 KiB starts with its number; writes do nothing */
    CHECK_EQ(nes_debug_ppu_peek(rom, 0x0400), 1);
    CHECK_EQ(nes_debug_ppu_peek(rom, 0x1C00), 7);
    poke(rom, 0x0400, 0x99);
    CHECK_EQ(nes_debug_ppu_peek(rom, 0x0400), 1);
    set_addr(rom, 0x1C00);
    data_read(rom);
    CHECK_EQ(data_read(rom), 7); /* through the read buffer */
    nes_destroy(rom);

    nes_t *ram = boot_rom(0, 0); /* CHR-RAM */
    poke(ram, 0x1234, 0x99);
    CHECK_EQ(nes_debug_ppu_peek(ram, 0x1234), 0x99);
    nes_destroy(ram);
}

/* The registers' open bus: the last value written, a read of a write-only register returns it; each bit decays to 0
 * after about 600 ms (36 frames) without being driven. A $2002 read drives bits 7-5. */
TEST(nes_ppu_open_bus_decay) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2003, 0xFF);
    CHECK_EQ(nes_bus_read(n, 0x2001), 0xFF);
    CHECK_EQ(nes_bus_read(n, 0x2000), 0xFF);
    for (int i = 0; i < 20; i++) nes_run_frame(n);
    run_to(n, 241, 10);
    CHECK_EQ(nes_bus_read(n, 0x2002), 0x9F); /* VBlank; bits 6-5 driven to 0 */
    CHECK_EQ(nes_bus_read(n, 0x2005), 0x9F);
    for (int i = 0; i < 20; i++) nes_run_frame(n);
    CHECK_EQ(nes_bus_read(n, 0x2005), 0x80); /* 40 frames: the low bits decayed; bit 7 was driven 20 frames ago */
    for (int i = 0; i < 20; i++) nes_run_frame(n);
    CHECK_EQ(nes_bus_read(n, 0x2005), 0x00);
    nes_destroy(n);
}

/* $4014: 256 bytes from page XX to OAM from OAMADDR on, 513 cycles, 514 when started on an odd CPU cycle. */
TEST(nes_ppu_oam_dma) {
    nes_t *n = boot();
    for (int i = 0; i < 256; i++) n->ram[0x300 + i] = (uint8_t)(i ^ 0x5A);
    nes_bus_write(n, 0x2003, 0x10);
    nestu_exec(n, (const uint8_t[]){0xA9, 0x03}, 2); /* LDA #$03 */
    uint64_t first = 0;
    for (int k = 0; k < 2; k++) {
        uint64_t start = nes_debug_cycles(n) + 4; /* STA abs: the DMA starts after its 4 cycles */
        if (k && (start & 1) == (first & 1)) { /* BIT $00 (3 cycles): the other parity */
            nestu_exec(n, (const uint8_t[]){0x24, 0x00}, 2);
            start += 3;
        }
        if (!k) first = start;
        uint64_t ran = nestu_exec(n, (const uint8_t[]){0x8D, 0x14, 0x40}, 3); /* STA $4014 */
        CHECK_EQ(ran, 4 + 513 + (start & 1));
    }
    for (int i = 0; i < 256; i++) {
        uint8_t want = (uint8_t)(i ^ 0x5A);
        if (((0x10 + i) & 3) == 2) want &= 0xE3;
        CHECK_EQ(nes_debug_oam(n)[(0x10 + i) & 0xFF], want);
    }
    CHECK_EQ(n->ppu.oam_addr, 0x10); /* 256 increments */
    nes_destroy(n);
}

/* The reset button: $2000 and $2001 cleared, the write toggle and the read buffer too; VBlank and OAM kept. */
TEST(nes_ppu_reset_button) {
    nes_t *n = boot();
    nes_bus_write(n, 0x2004, 0x77);
    nes_bus_write(n, 0x2000, 0x84);
    nes_bus_write(n, 0x2001, 0x1E);
    nes_bus_write(n, 0x2005, 0x10);
    n->ppu.buffer = 0x42;
    run_to(n, 241, 5);
    nes_debug_press_reset(n);
    CHECK_EQ(n->ppu.ctrl, 0);
    CHECK_EQ(n->ppu.mask, 0);
    CHECK(!n->ppu.w);
    CHECK_EQ(n->ppu.buffer, 0);
    CHECK(n->ppu.status & 0x80);
    CHECK_EQ(nes_debug_oam(n)[0], 0x77);
    nes_destroy(n);
}
