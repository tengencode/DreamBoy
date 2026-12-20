/* The SA-1 on the bus: both memory maps, the ROM bank registers, start-up, the vectors and the access times (the 21b
 * plan's Task 7). Expected values come from fullsnes, "SNES Cart SA-1" (memory map, I/O map, interrupt / control) and
 * VitorVilela7's SA-1 doc and Speed Test README (bus speeds). The CPU sits in STP (the test ROM's reset code) unless a
 * test gives it code; the SA-1's programs are put into its I-RAM. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define C(s) snes_debug_sa1(s)

/* SA-1 code into I-RAM at `at`, CRV pointing there, and the reset let go. */
static void sa1_go(snes_t *s, uint16_t at, const uint8_t *code, size_t n) {
    memcpy(s->sa1.iram + (at & 0x7FF), code, n);
    W(0x2203, (uint8_t)at);
    W(0x2204, (uint8_t)(at >> 8));
    W(0x2200, 0x00);
}

/* The CPU's clock moves on by itself (it is stopped) and the SA-1 catches up. */
static void advance(snes_t *s, unsigned clocks) {
    s->clock += clocks;
    snes_debug_chip_sync(s);
}

static void fill_ram(snes_t *s) {
    for (uint32_t i = 0; s->sram && i <= s->sram_mask; i++) s->sram[i] = (uint8_t)(i * 7 + (i >> 8) * 3 + 1);
}

/* The ROM byte of a bank's address by the map: the four areas hold blocks 0-3 at reset. */
static uint32_t rom_lin(unsigned b, unsigned off) {
    if (b >= 0xC0) return (b >> 4 & 3u) << 20 | (b & 0xFu) << 16 | off;
    unsigned area = (b >> 5 & 1) | (b >> 7) << 1;
    return area << 20 | (b & 0x1Fu) << 15 | (off & 0x7FFF);
}

static const size_t rom_kib[] = {1024, 4096, 8192};
static const uint8_t ram_bytes[] = {1, 5, 8}; /* 2, 32, 256 KiB */
static const unsigned offs[] = {0x0000, 0x07FF, 0x2200, 0x3000, 0x37FF, 0x6000, 0x8000, 0xFFFF};

TEST(snes_sa1_cpu_map) {
    for (int k = 0; k < 3; k++)
        for (int m = 0; m < 3; m++) {
            snes_t *s = snestu_sa1_machine(rom_kib[k], 0x35, ram_bytes[m]);
            CHECK(s != NULL);
            if (!s) continue;
            CHECK_EQ(s->sram_mask + 1, 0x400u << ram_bytes[m]);
            fill_ram(s);
            int bad = 0;
            for (unsigned b = 0; b < 0x100; b++)
                for (int i = 0; i < 8; i++) {
                    unsigned off = offs[i];
                    const snes_page_t *pg = &s->page[b << 3 | off >> 13];
                    const uint8_t *got = pg->p ? pg->p + (off & pg->mask) : NULL, *want = NULL;
                    uint8_t kind = SNES_PG_OPEN;
                    if (b == 0x7E || b == 0x7F) kind = SNES_PG_RAM, want = s->wram + ((b & 1) << 16 | off);
                    else if (!(b & 0x40) && off < 0x2000) kind = SNES_PG_RAM, want = s->wram + off;
                    else if (!(b & 0x40) && off < 0x6000) kind = SNES_PG_IO;
                    else if (!(b & 0x40) && off < 0x8000) kind = SNES_PG_SA1; /* BW-RAM: the SA-1 catches up first */
                    else if (!(b & 0x40) || b >= 0xC0) kind = SNES_PG_ROM, want = s->rom + (rom_lin(b, off) & s->rom_mask);
                    else if (b < 0x50) kind = SNES_PG_SA1;
                    if (got != want || pg->kind != kind) bad++;
                }
            CHECK_EQ(bad, 0);
            /* BW-RAM through the CPU's bus: banks $40-$4F mirror it by its size; block 0 at $6000. */
            CHECK_EQ(R(0x400000), s->sram[0]);
            CHECK_EQ(R(0x41FFFF), s->sram[0x1FFFF & s->sram_mask]);
            CHECK_EQ(R(0x4F1234), s->sram[0xF1234 & s->sram_mask]);
            CHECK_EQ(R(0x006000), s->sram[0]);
            CHECK_EQ(R(0xBF7FFF), s->sram[0x1FFF & s->sram_mask]);
            W(0x2224, 0x03); /* BMAPS: block 3 */
            CHECK_EQ(R(0x006001), s->sram[0x6001 & s->sram_mask]);
            /* I-RAM at $3000-$37FF in the system banks. */
            s->sa1.iram[0] = 0x5A, s->sa1.iram[0x7FF] = 0xA5;
            CHECK_EQ(R(0x003000), 0x5A);
            CHECK_EQ(R(0x8037FF), 0xA5);
            CHECK_EQ(R(0x500000), 0xA5); /* nothing at $50: the open bus */
            snes_destroy(s);
        }
}

TEST(snes_sa1_own_map) {
    for (int k = 0; k < 3; k++)
        for (int m = 0; m < 3; m++) {
            snes_t *s = snestu_sa1_machine(rom_kib[k], 0x35, ram_bytes[m]);
            CHECK(s != NULL);
            if (!s) continue;
            fill_ram(s);
            int bad = 0;
            for (unsigned b = 0; b < 0x100; b++)
                for (int i = 0; i < 8; i++) {
                    unsigned off = offs[i];
                    const snes_page_t *pg = &s->sa1_page[b << 3 | off >> 13];
                    const uint8_t *got = pg->p ? pg->p + (off & pg->mask) : NULL, *want = NULL;
                    uint8_t kind = SNES_PG_OPEN;
                    if (!(b & 0x40) && off < 0x4000) kind = SNES_PG_IO; /* I-RAM and the registers, by the address */
                    else if (!(b & 0x40) && off >= 0x8000) kind = SNES_PG_ROM, want = s->rom + (rom_lin(b, off) & s->rom_mask);
                    else if (!(b & 0x40) && off >= 0x6000) kind = SNES_PG_SRAM, want = s->sram + (off & 0x1FFF & s->sram_mask);
                    else if (b >= 0xC0) kind = SNES_PG_ROM, want = s->rom + (rom_lin(b, off) & s->rom_mask);
                    else if (b >= 0x40 && b < 0x50) kind = SNES_PG_SRAM, want = s->sram + (((b & 0xFu) << 16 | off) & s->sram_mask);
                    else if (b >= 0x60 && b < 0x70) kind = SNES_PG_SA1; /* the bitmap view */
                    if (got != want || pg->kind != kind) bad++;
                    (void)snes_sa1_bus_read(s, b << 16 | off);
                }
            CHECK_EQ(bad, 0);
            /* I-RAM at $0000-$07FF and $3000-$37FF of the system banks; nothing at $0800-$1FFF (no WRAM for it). */
            snes_sa1_bus_write(s, 0x00222A, 0xFF); /* CIWP: I-RAM writable */
            snes_sa1_bus_write(s, 0x000000, 0x11);
            snes_sa1_bus_write(s, 0x8037FF, 0x22);
            CHECK_EQ(s->sa1.iram[0], 0x11);
            CHECK_EQ(s->sa1.iram[0x7FF], 0x22);
            CHECK_EQ(snes_sa1_bus_read(s, 0x3F3000), 0x11);
            CHECK_EQ(snes_sa1_bus_read(s, 0xBF07FF), 0x22);
            CHECK_EQ(snes_sa1_bus_read(s, 0x000800), 0x22); /* open: the SA-1's last byte */
            CHECK_EQ(snes_sa1_bus_read(s, 0x7E0000), 0x22);
            CHECK_EQ(s->wram[0], 0x55);
            CHECK_EQ(snes_sa1_bus_read(s, 0x400123), s->sram[0x123 & s->sram_mask]);
            CHECK_EQ(snes_sa1_bus_read(s, 0x006005), s->sram[5]);
            snes_sa1_bus_write(s, 0x002225, 0x02); /* BMAP: block 2 */
            CHECK_EQ(snes_sa1_bus_read(s, 0x006005), s->sram[0x4005 & s->sram_mask]);
            CHECK_EQ(R(0x006005), s->sram[5]); /* the CPU's block is BMAPS's */
            snes_destroy(s);
        }
}

TEST(snes_sa1_bank_switch) {
    snes_t *s = snestu_sa1_machine(8192, 0x35, 5);
    /* Each 32 KiB of the test ROM starts with its number; a 1 MiB block is 32 of them. Reset: blocks 0, 1, 2, 3. */
    CHECK_EQ(R(0x008000), 0);
    CHECK_EQ(R(0x208000), 32);
    CHECK_EQ(R(0x808000), 64);
    CHECK_EQ(R(0xA08000), 96);
    CHECK_EQ(R(0xC00000), 0);
    CHECK_EQ(R(0xD00000), 32);
    CHECK_EQ(R(0xE00000), 64);
    CHECK_EQ(R(0xF18000), 99);
    /* CXB = 4 with bit 7 clear: block 4 in $C0-$CF only; $00-$1F keeps block 0. */
    W(0x2220, 0x04);
    CHECK_EQ(R(0xC00000), 128);
    CHECK_EQ(R(0xCF8000), 128 + 31);
    CHECK_EQ(R(0x008000), 0);
    CHECK_EQ(R(0x1F8000), 31);
    CHECK_EQ(snes_sa1_bus_read(s, 0xC00000), 128); /* both processors see it at once */
    CHECK_EQ(snes_sa1_bus_read(s, 0x008000), 0);
    /* Bit 7 set: the block in the LoROM area too. */
    W(0x2220, 0x84);
    CHECK_EQ(R(0x008000), 128);
    CHECK_EQ(R(0x018000), 129);
    CHECK_EQ(R(0xC00000), 128);
    CHECK_EQ(snes_sa1_bus_read(s, 0x1F8000), 128 + 31);
    CHECK_EQ(R(0x208000), 32); /* the other areas stay */
    W(0x2221, 0x87);
    CHECK_EQ(R(0x208000), 224);
    CHECK_EQ(R(0xD18000), 227);
    W(0x2222, 0x05);
    CHECK_EQ(R(0x808000), 64);
    CHECK_EQ(R(0xE00000), 160);
    W(0x2223, 0x86);
    CHECK_EQ(R(0xBF8000), 192 + 31);
    CHECK_EQ(snes_sa1_bus_read(s, 0xFF8000), 192 + 31);
    /* The registers are the CPU's: the SA-1's write changes nothing. */
    snes_sa1_bus_write(s, 0x002220, 0x81);
    CHECK_EQ(R(0x008000), 128);
    snes_destroy(s);
}

TEST(snes_sa1_starts) {
    static const uint8_t count[] = {0xE8, 0x80, 0xFD};       /* INX; BRA -3 */
    static const uint8_t other[] = {0xC8, 0x80, 0xFD};       /* INY; BRA -3 */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    CHECK(C(s) != NULL);
    CHECK(snes_debug_iram(s) == s->sa1.iram);
    /* Held in reset at power-on: nothing runs, its clock follows the CPU's. */
    memcpy(s->sa1.iram + 0x100, count, 3);
    advance(s, 20000);
    CHECK_EQ(C(s)->x, 0);
    CHECK_EQ(s->sa1.clock, s->clock);
    /* Clearing CCNT bit 5 starts it at CRV, as a 65816 after reset. */
    sa1_go(s, 0x0100, count, 3);
    advance(s, 60);
    CHECK(C(s)->e);
    CHECK(C(s)->p & W65_I);
    CHECK_EQ(C(s)->pbr, 0);
    CHECK(C(s)->pc >= 0x0100 && C(s)->pc <= 0x0103);
    CHECK(C(s)->x > 2);
    /* Bit 6 holds it where it is; letting go continues. */
    W(0x2200, 0x40);
    uint16_t x = C(s)->x, pc = C(s)->pc;
    advance(s, 5000);
    CHECK_EQ(C(s)->x, x);
    CHECK_EQ(C(s)->pc, pc);
    CHECK_EQ(s->sa1.clock, s->clock);
    W(0x2200, 0x00);
    advance(s, 100);
    CHECK(C(s)->x != x);
    CHECK_EQ(C(s)->y, 0);
    /* Bit 5 again: held; cleared: from CRV again. */
    W(0x2200, 0x20);
    x = C(s)->x;
    advance(s, 5000);
    CHECK_EQ(C(s)->x, x);
    memcpy(s->sa1.iram + 0x200, other, 3);
    W(0x2203, 0x00);
    W(0x2204, 0x02);
    W(0x2200, 0x00);
    advance(s, 100);
    CHECK_EQ(C(s)->x, x);
    CHECK(C(s)->y > 2);
    CHECK(C(s)->pc >= 0x0200 && C(s)->pc <= 0x0203);
    snes_destroy(s);
    /* No chip, no registers. */
    s = snestu_machine(SNES_MAP_LOROM, 256, 0x02, 3);
    CHECK(C(s) == NULL);
    CHECK(snes_debug_iram(s) == NULL);
    snes_destroy(s);
}

/* The CPU out of its STP, at code in WRAM. */
static void cpu_code(snes_t *s, uint32_t at, const uint8_t *code, size_t n) {
    snestu_code(s, at, code, n);
    w65816_regs_t r = *snes_debug_cpu(s);
    r.stp = r.wai = false;
    snes_debug_set_cpu(s, &r);
}

TEST(snes_sa1_vectors) {
    static const uint8_t spin[] = {0x80, 0xFE};                 /* BRA self */
    static const uint8_t cli_spin[] = {0x58, 0x80, 0xFE};       /* CLI; BRA self */
    static const uint8_t ldx[] = {0xA2, 0x11, 0x80, 0xFE};      /* LDX #$11; BRA self */
    static const uint8_t ldy[] = {0xA0, 0x22, 0x80, 0xFE};      /* LDY #$22; BRA self */
    static const uint8_t brk[] = {0x00, 0x00};
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    memcpy(s->sa1.iram + 0x100, ldx, 4);
    memcpy(s->sa1.iram + 0x200, ldy, 4);
    W(0x2205, 0x00), W(0x2206, 0x01); /* CNV $0100 */
    W(0x2207, 0x00), W(0x2208, 0x02); /* CIV $0200 */
    /* The SA-1's NMI goes to CNV, whatever the ROM's vector says. */
    sa1_go(s, 0x0000, spin, 2);
    advance(s, 100);
    W(0x220A, 0x00); /* (the CPU cannot write CIE: nothing) */
    snes_sa1_bus_write(s, 0x00220A, 0x90); /* CIE: the CPU's NMI and IRQ */
    W(0x2200, 0x10); /* CCNT: NMI */
    advance(s, 200);
    CHECK_EQ(C(s)->x, 0x11);
    CHECK_EQ(C(s)->y, 0);
    CHECK(C(s)->pc >= 0x0102 && C(s)->pc <= 0x0104);
    /* Its IRQ to CIV. */
    W(0x2200, 0x20);
    sa1_go(s, 0x0000, cli_spin, 3);
    advance(s, 100);
    W(0x2200, 0x80); /* CCNT: IRQ */
    advance(s, 200);
    CHECK_EQ(C(s)->y, 0x22);
    CHECK(C(s)->pc >= 0x0202 && C(s)->pc <= 0x0204);
    /* BRK reads the ROM's vector ($FFFE in emulation mode), not CIV. */
    static const uint8_t ldx33[] = {0xA2, 0x33, 0x80, 0xFE};
    memcpy(s->sa1.iram + 0x400, ldx33, 4);
    s->rom[0x7FFE] = 0x00, s->rom[0x7FFF] = 0x04;
    W(0x2200, 0x20);
    sa1_go(s, 0x0000, brk, 2);
    advance(s, 200);
    CHECK_EQ(C(s)->x, 0x33);
    CHECK(C(s)->pc >= 0x0402 && C(s)->pc <= 0x0404);
    snes_destroy(s);

    /* The CPU's NMI and IRQ: the ROM's vectors, or SNV / SIV when SCNT bits 4 / 6 say so. */
    for (int pass = 0; pass < 4; pass++) {
        bool nmi = pass & 1, reg = pass & 2;
        s = snestu_sa1_machine(1024, 0x35, 5);
        s->rom[0x7FFA] = 0x00, s->rom[0x7FFB] = 0x13; /* the ROM's NMI vector (emulation mode): $1300 */
        s->rom[0x7FFE] = 0x00, s->rom[0x7FFF] = 0x14; /* its IRQ vector: $1400 */
        static const uint8_t h[4][4] = {{0xA2, 0x44, 0x80, 0xFE}, {0xA2, 0x55, 0x80, 0xFE}, {0xA2, 0x66, 0x80, 0xFE},
                                        {0xA2, 0x77, 0x80, 0xFE}};
        memcpy(s->wram + 0x1300, h[0], 4);
        memcpy(s->wram + 0x1400, h[1], 4);
        memcpy(s->wram + 0x1500, h[2], 4);
        memcpy(s->wram + 0x1600, h[3], 4);
        snes_sa1_bus_write(s, 0x00220C, 0x00), snes_sa1_bus_write(s, 0x00220D, 0x15); /* SNV $1500 */
        snes_sa1_bus_write(s, 0x00220E, 0x00), snes_sa1_bus_write(s, 0x00220F, 0x16); /* SIV $1600 */
        if (reg) snes_sa1_bus_write(s, 0x002209, 0x50);                               /* SCNT: both from the registers */
        cpu_code(s, 0x7E0100, cli_spin, 3);
        snes_debug_step(s);
        if (nmi) {
            s->cpu.nmi_edge = true;
        } else {
            W(0x4209, 30), W(0x420A, 0); /* an IRQ at line 30 */
            W(0x4200, 0x20);
        }
        snes_run_frame(s);
        CHECK_EQ(snes_debug_cpu(s)->x, reg ? (nmi ? 0x66 : 0x77) : (nmi ? 0x44 : 0x55));
        CHECK_EQ(snes_debug_cpu(s)->pbr, 0);
        snes_destroy(s);
    }
}

/* The SA-1 runs `code` (one instruction, repeated to fill I-RAM from $0100) and each one takes `want` clocks. */
static void timing_case(snes_t *s, const uint8_t *code, size_t n, unsigned want) {
    W(0x2200, 0x20);
    for (size_t at = 0x100; at + n <= 0x700; at += n) memcpy(s->sa1.iram + at, code, n);
    W(0x2203, 0x00), W(0x2204, 0x01), W(0x2200, 0x00);
    advance(s, 40);
    uint16_t pc0 = C(s)->pc;
    uint64_t c0 = s->sa1.clock;
    advance(s, 800);
    unsigned ran = (unsigned)(C(s)->pc - pc0) / (unsigned)n;
    CHECK(ran >= 800 / (want + 2));
    CHECK_EQ(s->sa1.clock - c0, (uint64_t)ran * want);
}

TEST(snes_sa1_timing) {
    static const uint8_t nop[] = {0xEA};
    static const uint8_t lda_bw[] = {0xAD, 0x00, 0x60};  /* LDA $6000 */
    static const uint8_t lda_rom[] = {0xAD, 0x00, 0x80}; /* LDA $8000 */
    static const uint8_t spin[] = {0x80, 0xFE};
    snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
    /* The CPU stopped: a cycle in I-RAM or inside the chip is 2 master clocks, a ROM byte 2, a BW-RAM byte 4. */
    timing_case(s, nop, 1, 4);
    timing_case(s, lda_bw, 3, 10);
    timing_case(s, lda_rom, 3, 8);
    /* The CPU running from WRAM: the same. */
    cpu_code(s, 0x7E0100, spin, 2);
    timing_case(s, lda_rom, 3, 8);
    timing_case(s, lda_bw, 3, 10);
    timing_case(s, nop, 1, 4);
    /* The CPU on the ROM: the SA-1's ROM bytes take 4; nothing else changes. */
    s->rom[0x0020] = 0x80, s->rom[0x0021] = 0xFE;
    w65816_regs_t r = *snes_debug_cpu(s);
    r.pbr = 0x00, r.pc = 0x8020;
    snes_debug_set_cpu(s, &r);
    timing_case(s, lda_rom, 3, 10);
    timing_case(s, lda_bw, 3, 10);
    timing_case(s, nop, 1, 4);
    /* The CPU on BW-RAM: 8 a byte. */
    r.pbr = 0x40, r.pc = 0x0000;
    snes_debug_set_cpu(s, &r);
    timing_case(s, lda_bw, 3, 14);
    timing_case(s, lda_rom, 3, 8);
    /* The CPU on I-RAM: 6 a byte there. */
    r.pbr = 0x00, r.pc = 0x3700;
    snes_debug_set_cpu(s, &r);
    timing_case(s, nop, 1, 8);
    timing_case(s, lda_rom, 3, 20);
    /* A stopped CPU is on nothing. */
    r.stp = true;
    snes_debug_set_cpu(s, &r);
    timing_case(s, nop, 1, 4);
    snes_destroy(s);
}

TEST(snes_sa1_map_edges) {
    /* Review Focus 2: every bank register value with a 1 MiB ROM; BMAPS 31 and BMAP 127 with 2 KiB of BW-RAM. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 1);
    fill_ram(s);
    int bad = 0;
    for (unsigned v = 0; v < 0x100; v++) {
        for (unsigned i = 0; i < 4; i++) W(0x2220 + i, (uint8_t)v);
        static const uint32_t at[] = {0x008000, 0x3FFFFF, 0x808000, 0xBFFFFF, 0xC00000, 0xFFFFFF};
        for (int k = 0; k < 6; k++) {
            unsigned b = at[k] >> 16, off = at[k] & 0xFFFF;
            uint8_t want = b >= 0xC0 ? s->rom[((b & 0xFu) << 16 | off) & 0xFFFFF] : s->rom[(b & 0x1Fu) << 15 | (off & 0x7FFF)];
            if (R(at[k]) != want || snes_sa1_bus_read(s, at[k]) != want) bad++;
        }
    }
    CHECK_EQ(bad, 0);
    W(0x2224, 0xFF); /* BMAPS: 31 */
    CHECK_EQ(R(0x006000), s->sram[0]);
    CHECK_EQ(R(0x007FFF), s->sram[0x7FF]);
    for (unsigned v = 0; v < 0x100; v++) {
        snes_sa1_bus_write(s, 0x002225, (uint8_t)v);
        (void)snes_sa1_bus_read(s, 0x006000);
        (void)snes_sa1_bus_read(s, 0x007FFF);
        snes_sa1_bus_write(s, 0x007FFF, 0x00);
    }
    snes_sa1_bus_write(s, 0x002225, 0x7F); /* BMAP: 127 */
    CHECK_EQ(snes_sa1_bus_read(s, 0x006000), s->sram[0]);
    CHECK_EQ(snes_sa1_bus_read(s, 0x4FFFFF), s->sram[0x7FF]);
    snes_destroy(s);
    /* No BW-RAM at all: open bus on both sides. */
    s = snestu_sa1_machine(1024, 0x34, 0);
    CHECK(s->sram == NULL);
    (void)R(0x006000), (void)R(0x400000);
    W(0x400000, 1), W(0x006000, 1);
    (void)snes_sa1_bus_read(s, 0x006000), (void)snes_sa1_bus_read(s, 0x400000);
    snes_sa1_bus_write(s, 0x400000, 1);
    snes_destroy(s);
}

TEST(snes_sa1_stuck_frames_end) {
    /* Review Focus 1: the SA-1 waiting with every interrupt off, stopped, held in reset, spinning in I-RAM. */
    static const uint8_t progs[4][2] = {{0xCB, 0xCB}, {0xDB, 0xDB}, {0, 0}, {0x80, 0xFE}};
    for (int k = 0; k < 4; k++) {
        snes_t *s = snestu_sa1_machine(1024, 0x35, 5);
        if (k != 2) sa1_go(s, 0x0000, progs[k], 2);
        snes_run_frame(s); /* the rest of the first frame */
        int bad = 0;
        for (int f = 0; f < 600; f++) {
            uint64_t c0 = snes_debug_clock(s), f0 = snes_debug_frames(s);
            snes_run_frame(s);
            uint64_t d = snes_debug_clock(s) - c0;
            if (d < 357364 - 16 || d > 357368 + 16 || snes_debug_frames(s) != f0 + 1) bad++;
            if (s->sa1.clock + 64 < s->clock || s->sa1.clock > s->clock + 64) bad++; /* the chip keeps up */
        }
        CHECK_EQ(bad, 0);
        CHECK_EQ(C(s)->wai, k == 0);
        CHECK_EQ(C(s)->stp, k == 1);
        int16_t snd[64];
        CHECK(snes_audio_read(s, snd, 32) == 32); /* sound keeps coming */
        snes_destroy(s);
    }
}
