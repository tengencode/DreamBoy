#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 7: the picture chip's registers and its memory ports. */

static void w(snes_t *s, uint32_t reg, uint8_t v) {
    snes_debug_write(s, reg, v);
}

static uint8_t r(snes_t *s, uint32_t reg) {
    return snes_debug_read(s, reg);
}

/* VMAIN's address translations (fullsnes, "SNES PPU Video Memory (VRAM)"): the low 8, 9 or 10 bits rotated by 3. */
static uint16_t remap(uint16_t a, int mode) {
    switch (mode) {
    case 1: return (uint16_t)((a & 0xFF00) | (a & 0x1F) << 3 | (a >> 5 & 7));
    case 2: return (uint16_t)((a & 0xFE00) | (a & 0x3F) << 3 | (a >> 6 & 7));
    case 3: return (uint16_t)((a & 0xFC00) | (a & 0x7F) << 3 | (a >> 7 & 7));
    default: return a;
    }
}

TEST(snes_ppu_vram_ports) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t *vram = snes_debug_vram(s);
    static const int steps[4] = {1, 32, 128, 128};
    for (int mode = 0; mode < 4; mode++) {
        for (int st = 0; st < 4; st++) {
            for (int high = 0; high < 2; high++) {
                memset(s->ppu.vram, 0, sizeof s->ppu.vram);
                w(s, 0x2115, (uint8_t)(high << 7 | mode << 2 | st));
                w(s, 0x2116, 0x34);
                w(s, 0x2117, 0x12);
                for (int i = 0; i < 3; i++) {
                    w(s, 0x2118, (uint8_t)(0xA0 + i));
                    w(s, 0x2119, (uint8_t)(0xB0 + i));
                }
                /* Increment after the low byte: each high byte lands one word on; after the high byte: in pairs. */
                for (int i = 0; i < 3; i++) {
                    uint16_t lo = remap((uint16_t)((0x1234 + i * steps[st]) & 0x7FFF), mode);
                    uint16_t hi = remap((uint16_t)((0x1234 + (i + !high) * steps[st]) & 0x7FFF), mode);
                    CHECK_EQ(vram[lo * 2], 0xA0 + i);
                    CHECK_EQ(vram[hi * 2 + 1], 0xB0 + i);
                }
            }
        }
    }
    /* The read buffer: the address write prefetches; each read returns the buffer, then refills it and steps. */
    memset(s->ppu.vram, 0, sizeof s->ppu.vram);
    for (int i = 0; i < 8; i++) s->ppu.vram[0x200 + i] = (uint8_t)(0x10 + i);
    w(s, 0x2115, 0x00); /* step 1, after the low byte */
    w(s, 0x2116, 0x00);
    w(s, 0x2117, 0x01); /* word $0100 */
    s->ppu.vram[0x200] = 0x99; /* after the prefetch: not seen */
    CHECK_EQ(r(s, 0x213A), 0x11);
    CHECK_EQ(r(s, 0x2139), 0x10);
    CHECK_EQ(r(s, 0x2139), 0x99); /* the refill came from word $0100 before the step */
    CHECK_EQ(r(s, 0x213A), 0x13);
    CHECK_EQ(r(s, 0x2139), 0x12);
    snes_destroy(s);
}

TEST(snes_ppu_oam_ports) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t *oam = snes_debug_oam(s);
    w(s, 0x2102, 0x02); /* word 2: byte 4 */
    w(s, 0x2103, 0x00);
    w(s, 0x2104, 0x11);
    CHECK_EQ(oam[4], 0x00); /* the low byte waits in the latch */
    w(s, 0x2104, 0x22);
    CHECK_EQ(oam[4], 0x11);
    CHECK_EQ(oam[5], 0x22);
    /* The high table: bytes written at once. */
    w(s, 0x2102, 0x00);
    w(s, 0x2103, 0x01); /* byte 512 */
    w(s, 0x2104, 0x33);
    w(s, 0x2104, 0x44);
    CHECK_EQ(oam[512], 0x33);
    CHECK_EQ(oam[513], 0x44);
    /* Reading steps the address too. */
    w(s, 0x2102, 0x02);
    w(s, 0x2103, 0x00);
    CHECK_EQ(r(s, 0x2138), 0x11);
    CHECK_EQ(r(s, 0x2138), 0x22);
    CHECK_EQ(s->ppu.oam_addr, 6);
    /* The priority-rotation bit. */
    w(s, 0x2103, 0x80);
    CHECK(s->ppu.oam_prio);
    /* At VBlank's start the address is reloaded from OAMADD (not in forced blank). */
    w(s, 0x2100, 0x0F);
    w(s, 0x2102, 0x10);
    w(s, 0x2103, 0x00);
    w(s, 0x2104, 0x55);
    w(s, 0x2104, 0x66);
    CHECK_EQ(s->ppu.oam_addr, 0x22);
    snes_run_frame(s);
    CHECK_EQ(s->ppu.oam_addr, 0x20);
    w(s, 0x2104, 0x77);
    w(s, 0x2104, 0x88);
    CHECK_EQ(oam[0x20], 0x77);
    w(s, 0x2100, 0x80); /* forced blank: no reload */
    snes_run_frame(s);
    CHECK_EQ(s->ppu.oam_addr, 0x22);
    snes_destroy(s);
}

TEST(snes_ppu_cgram_ports) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t *cg = snes_debug_cgram(s);
    w(s, 0x2121, 0x10);
    w(s, 0x2122, 0x34);
    CHECK_EQ(cg[0x20], 0x00); /* a word written whole on the second byte */
    w(s, 0x2122, 0xFF);
    CHECK_EQ(cg[0x20], 0x34);
    CHECK_EQ(cg[0x21], 0x7F); /* 15 bits */
    w(s, 0x2122, 0x56);
    w(s, 0x2122, 0x01);
    CHECK_EQ(cg[0x22], 0x56);
    w(s, 0x2121, 0x10); /* also resets the byte flip-flop */
    s->mdr = 0x80;
    CHECK_EQ(r(s, 0x213B), 0x34);
    s->ppu.mdr2 = 0x80;
    CHECK_EQ(r(s, 0x213B), 0xFF); /* bit 7 of the high byte is the chip's open bus */
    s->ppu.mdr2 = 0x00;
    CHECK_EQ(r(s, 0x213B), 0x56);
    CHECK_EQ(r(s, 0x213B), 0x01);
    snes_destroy(s);
}

TEST(snes_ppu_scroll_latch) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* H: (v << 8) | (prev & ~7) | (reg >> 8 & 7); V: (v << 8) | prev; one latch shared by every layer. */
    w(s, 0x210D, 0x34);
    w(s, 0x210D, 0x01);
    CHECK_EQ(s->ppu.hofs[0] & 0x3FF, 0x134);
    w(s, 0x210E, 0x78);
    w(s, 0x210E, 0x02);
    CHECK_EQ(s->ppu.vofs[0] & 0x3FF, 0x278);
    w(s, 0x210F, 0xFF); /* BG2HOFS: low byte $FF, then high byte 3 */
    w(s, 0x210F, 0x03);
    CHECK_EQ(s->ppu.hofs[1] & 0x3FF, 0x3FF);
    w(s, 0x2111, 0x05);
    w(s, 0x2112, 0x00); /* BG3VOFS's low byte comes from the shared latch: BG3HOFS's 5 */
    CHECK_EQ(s->ppu.vofs[2] & 0x3FF, 0x05);
    w(s, 0x2113, 0x0A);
    w(s, 0x2113, 0x00);
    w(s, 0x2114, 0x0B);
    w(s, 0x2114, 0x01);
    CHECK_EQ(s->ppu.hofs[3] & 0x3FF, 0x00A);
    CHECK_EQ(s->ppu.vofs[3] & 0x3FF, 0x10B);
    snes_destroy(s);
}

TEST(snes_ppu_mode7_latch_multiplier) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    /* M7A-M7Y and M7HOFS / M7VOFS: (v << 8) | latch, latch = v, their own latch. */
    w(s, 0x211B, 0x00);
    w(s, 0x211B, 0x01); /* M7A = $0100 */
    w(s, 0x211C, 0xFF);
    w(s, 0x211C, 0xFE); /* M7B = $FEFF: high byte -2 */
    CHECK_EQ(s->ppu.m7[0], 0x0100);
    CHECK_EQ(s->ppu.m7[1], 0xFEFF);
    uint32_t mpy = r(s, 0x2134) | r(s, 0x2135) << 8 | (uint32_t)r(s, 0x2136) << 16;
    CHECK_EQ(mpy, (uint32_t)(256 * -2) & 0xFFFFFF);
    w(s, 0x211B, 0x34);
    w(s, 0x211B, 0x92); /* M7A = $9234 = -28108 */
    mpy = r(s, 0x2134) | r(s, 0x2135) << 8 | (uint32_t)r(s, 0x2136) << 16;
    CHECK_EQ(mpy, (uint32_t)(-28108 * -2) & 0xFFFFFF);
    w(s, 0x210D, 0x12); /* BG1HOFS and M7HOFS at once; M7's own latch */
    w(s, 0x210D, 0x1F);
    CHECK_EQ(s->ppu.m7hofs, 0x1F12);
    w(s, 0x211F, 0x80);
    w(s, 0x211F, 0x10);
    CHECK_EQ(s->ppu.m7[4], 0x1080);
    w(s, 0x211A, 0xC1);
    CHECK_EQ(s->ppu.m7sel, 0xC1);
    snes_destroy(s);
}

TEST(snes_ppu_counters_latch) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    w(s, 0x4201, 0x80);
    snestu_go(s, 40, 400 - 6); /* dot 100 */
    r(s, 0x2137);
    CHECK_EQ(r(s, 0x213F) & 0x40, 0x40); /* the latch flag, cleared by the read */
    CHECK_EQ(r(s, 0x213F) & 0x40, 0x00);
    CHECK_EQ(r(s, 0x213C), 100);
    s->ppu.mdr2 = 0xFE;
    CHECK_EQ(r(s, 0x213C), 0xFE); /* bit 8 of 100 is 0, the rest open bus */
    CHECK_EQ(r(s, 0x213D), 40);
    r(s, 0x213F); /* resets both flip-flops */
    CHECK_EQ(r(s, 0x213C), 100);
    CHECK_EQ(r(s, 0x213D), 40);
    CHECK_EQ(r(s, 0x213D) & 1, 0);
    /* WRIO bit 7 going 1 -> 0 latches too. */
    snestu_go(s, 250, 800 - 6);
    w(s, 0x4201, 0x00);
    r(s, 0x213F);
    CHECK_EQ(r(s, 0x213C), 200);
    CHECK_EQ(r(s, 0x213C) & 1, 0);
    CHECK_EQ(r(s, 0x213D), 250);
    /* With WRIO bit 7 clear, SLHV does nothing. */
    snestu_go(s, 10, 100);
    r(s, 0x2137);
    r(s, 0x213F);
    CHECK_EQ(r(s, 0x213D), 250);
    snes_destroy(s);
}

TEST(snes_ppu_stat78_pal) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    for (int tv = 0; tv < 2; tv++) {
        snes_t *s = snes_create();
        snes_set_tv(s, (snes_tv_t)tv);
        CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
        s->ppu.mdr2 = 0;
        uint8_t v = r(s, 0x213F);
        CHECK_EQ(v & 0x10, tv ? 0x10 : 0x00);
        CHECK_EQ(v & 0x0F, 3); /* PPU2's version */
        CHECK_EQ(r(s, 0x213E) & 0x0F, 1); /* PPU1's version */
        snes_run_frame(s);
        snes_run_frame(s); /* field 1 */
        CHECK_EQ(r(s, 0x213F) & 0x80, 0x80);
        snes_destroy(s);
    }
    free(rom);
}

/* Review Focus 2: the ports at their ends. */
TEST(snes_ppu_port_wraps) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 256, 0, 0);
    CHECK(s != NULL);
    const uint8_t *vram = snes_debug_vram(s);
    for (int mode = 0; mode < 4; mode++) {
        w(s, 0x2115, (uint8_t)(0x80 | mode << 2));
        w(s, 0x2116, 0xFF);
        w(s, 0x2117, 0xFF); /* $FFFF: bit 15 is ignored, word $7FFF */
        w(s, 0x2118, (uint8_t)(0x60 + mode));
        w(s, 0x2119, (uint8_t)(0x70 + mode));
        w(s, 0x2118, (uint8_t)(0x80 + mode));
        CHECK_EQ(vram[remap(0x7FFF, mode) * 2], 0x60 + mode);
        CHECK_EQ(vram[remap(0x7FFF, mode) * 2 + 1], 0x70 + mode);
        CHECK_EQ(vram[remap(0x0000, mode) * 2], 0x80 + mode); /* then word 0 */
        r(s, 0x2139);
        r(s, 0x213A);
    }
    /* OAM: the 10-bit address; past 543 the high table's 32 bytes repeat up to 1,023, then 0. */
    const uint8_t *oam = snes_debug_oam(s);
    w(s, 0x2102, 0x0F);
    w(s, 0x2103, 0x01); /* byte 542 */
    w(s, 0x2104, 0xA1);
    w(s, 0x2104, 0xA2);
    w(s, 0x2104, 0xA3); /* byte 544: the high table's byte 0 again */
    CHECK_EQ(oam[542], 0xA1);
    CHECK_EQ(oam[543], 0xA2);
    CHECK_EQ(oam[512], 0xA3);
    w(s, 0x2102, 0xFF);
    w(s, 0x2103, 0x01); /* byte 1,022 */
    w(s, 0x2104, 0xB1);
    w(s, 0x2104, 0xB2);
    CHECK_EQ(oam[512 + 30], 0xB1);
    CHECK_EQ(oam[512 + 31], 0xB2);
    CHECK_EQ(s->ppu.oam_addr, 0);
    w(s, 0x2104, 0xC1);
    w(s, 0x2104, 0xC2);
    CHECK_EQ(oam[0], 0xC1);
    CHECK_EQ(oam[1], 0xC2);
    /* CGRAM: word 255 -> 0. */
    const uint8_t *cg = snes_debug_cgram(s);
    w(s, 0x2121, 0xFF);
    w(s, 0x2122, 0x11);
    w(s, 0x2122, 0x22);
    w(s, 0x2122, 0x33);
    w(s, 0x2122, 0x44);
    CHECK_EQ(cg[510], 0x11);
    CHECK_EQ(cg[511], 0x22);
    CHECK_EQ(cg[0], 0x33);
    CHECK_EQ(cg[1], 0x44);
    snes_destroy(s);
}
