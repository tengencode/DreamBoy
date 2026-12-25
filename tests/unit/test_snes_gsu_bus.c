/* The Super FX (GSU) on the bus: the CPU's memory map, the registers, start and STOP with its IRQ, who owns ROM and
 * RAM, and the catch-up (the 21b plan's Task 2). Expected values come from fullsnes, "SNES Cart GSU-n Memory Map",
 * "... I/O Map" and "GSU CPU JMP and Prefix Opcodes". The CPU sits in STP (the test ROM's reset code) unless a test
 * gives it code; the tests write the registers through the CPU's bus. */
#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

enum { GO = 0x20, IRQ = 0x8000, RAN = 0x08, RON = 0x10 };

#define W(a, v) snes_debug_write(s, (a), (v))
#define R(a) snes_debug_read(s, (a))
#define G(s) snes_debug_gsu(s)

static void start(snes_t *s, uint8_t scmr, uint8_t pbr, uint16_t pc) {
    W(0x303A, scmr);
    W(0x3034, pbr);
    W(0x301E, (uint8_t)pc);
    W(0x301F, (uint8_t)(pc >> 8));
}

/* The table of the CPU's view, written from the memory map: where the address's byte is, or NULL with the kind. */
static const uint8_t *cpu_view(const snes_t *s, unsigned b, unsigned off, uint8_t *kind) {
    unsigned lb = b & 0x7F, rom_size = s->rom_mask + 1 < 0x200000 ? s->rom_mask + 1 : 0x200000;
    if (b == 0x7E || b == 0x7F) return *kind = SNES_PG_RAM, s->wram + ((b & 1) << 16 | off);
    if (lb < 0x40) {
        if (off < 0x2000) return *kind = SNES_PG_RAM, s->wram + off;
        if (off < 0x6000) return *kind = SNES_PG_IO, NULL;
        if (off < 0x8000) return *kind = SNES_PG_SRAM, s->sram + (off - 0x6000) % (s->sram_mask + 1);
        return *kind = SNES_PG_ROM, s->rom + (lb * 0x8000 + off - 0x8000) % rom_size;
    }
    if (lb < 0x60) return *kind = SNES_PG_ROM, s->rom + ((lb - 0x40) * 0x10000 + off) % rom_size;
    if (lb == 0x70 || lb == 0x71) return *kind = SNES_PG_SRAM, s->sram + ((lb - 0x70) * 0x10000 + off) % (s->sram_mask + 1);
    return *kind = SNES_PG_OPEN, NULL;
}

TEST(snes_gsu_cpu_map) {
    static const size_t rom_kib[] = {32, 1024, 2048};
    static const unsigned offs[] = {0x0000, 0x3000, 0x6000, 0x7FFF, 0x8000, 0xFFFF};
    for (int exp = 5; exp <= 7; exp++) /* RAM 32, 64, 128 KiB */
        for (int k = 0; k < 3; k++) {
            snes_t *s = snestu_fx_machine(rom_kib[k], 0x15, exp);
            CHECK(s != NULL);
            if (!s) continue;
            CHECK_EQ(s->sram_mask + 1, 0x400u << exp);
            int bad = 0;
            for (unsigned b = 0; b < 0x100; b++)
                for (int i = 0; i < 6; i++) {
                    uint8_t kind = 0;
                    const uint8_t *want = cpu_view(s, b, offs[i], &kind);
                    const snes_page_t *pg = &s->page[b << 3 | offs[i] >> 13];
                    const uint8_t *got = pg->p ? pg->p + (offs[i] & pg->mask) : NULL;
                    if (got != want || pg->kind != kind) bad++;
                    (void)snes_debug_peek(s, b << 16 | offs[i]);
                }
            CHECK_EQ(bad, 0);
            snes_destroy(s);
        }
}

TEST(snes_gsu_regs) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* R0-R15: an even address only latches; an odd one sets the high byte and writes the word. */
    W(0x3002, 0x34);
    CHECK_EQ(G(s)->r[1], 0);
    W(0x3003, 0x12);
    CHECK_EQ(G(s)->r[1], 0x1234);
    CHECK_EQ(R(0x3002), 0x34);
    CHECK_EQ(R(0x3003), 0x12);
    W(0x3009, 0xAB); /* no low byte written for R4: the latch still holds $34 */
    CHECK_EQ(G(s)->r[4], 0xAB34);
    W(0x301C, 0xCD); /* R14 */
    W(0x301D, 0xEF);
    CHECK_EQ(G(s)->r[14], 0xEFCD);
    /* SFR: bits 1-5 read back (GO left alone here); nothing else can be written. */
    W(0x3030, 0xDF);
    CHECK_EQ(R(0x3030), 0x1E);
    W(0x3031, 0xFF);
    CHECK_EQ(R(0x3031), 0x00);
    W(0x3030, 0x00);
    CHECK_EQ(R(0x3030), 0x00);
    /* PBR reads back; ROMBR, RAMBR, CBR and VCR are read-only. */
    W(0x3034, 0x5F);
    CHECK_EQ(R(0x3034), 0x5F);
    W(0x3036, 0x12), W(0x303C, 0x01), W(0x303E, 0xF0), W(0x303F, 0xFF), W(0x303B, 0x77);
    CHECK_EQ(R(0x3036), 0x00);
    CHECK_EQ(R(0x303C), 0x00);
    CHECK_EQ(R(0x303E), 0x00);
    CHECK_EQ(R(0x303F), 0x00);
    CHECK_EQ(R(0x303B), 0x04);
    /* The write-only registers take their bits and read $00. */
    W(0x3037, 0xFF), W(0x3038, 0x55), W(0x3039, 0xFF), W(0x303A, 0xE7);
    CHECK_EQ(G(s)->cfgr, 0xA0);
    CHECK_EQ(G(s)->scbr, 0x55);
    CHECK_EQ(G(s)->clsr, 0x01);
    CHECK_EQ(G(s)->scmr, 0x27);
    CHECK_EQ(R(0x3037), 0x00);
    CHECK_EQ(R(0x3038), 0x00);
    CHECK_EQ(R(0x3039), 0x00);
    CHECK_EQ(R(0x303A), 0x00);
    /* Mirrors: $3020-$302F of $3030-$303F; $3040-$30FF and $3300-$34FF of $3000-$303F; open bus from $3500. */
    W(0x3030, 0x06);
    CHECK_EQ(R(0x3020), 0x06);
    CHECK_EQ(R(0x3070), 0x06);
    CHECK_EQ(R(0x34F0), 0x06);
    CHECK_EQ(R(0x3042), 0x34);
    CHECK_EQ(R(0x3303), 0x12);
    CHECK_EQ(R(0x80303B), 0x04); /* banks $00-$3F and $80-$BF */
    W(0x3344, 0x99), W(0x3345, 0x88);
    CHECK_EQ(G(s)->r[2], 0x8899);
    W(0x2100, 0x5A); /* the last byte on the bus */
    CHECK_EQ(R(0x3500), 0x5A);
    s->rom[0x3030] = 0xB7;
    CHECK_EQ(R(0x403030), 0xB7); /* no registers in the ROM banks */
    snes_destroy(s);
    /* The first generation's version code. */
    static const uint8_t first[] = {0x13, 0x14, 0x1A};
    for (int i = 0; i < 3; i++) {
        s = snestu_fx_machine(32, first[i], 5);
        CHECK_EQ(R(0x303B), 0x01);
        snes_destroy(s);
    }
}

TEST(snes_gsu_start_stop) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    static const uint8_t code[] = {0xF1, 0x34, 0x12, 0x00, 0x01}; /* IWT R1,#$1234; STOP; NOP */
    snestu_gsu_code(s, 0x8100, code, sizeof code);
    CHECK_EQ(snes_debug_gsu_cycles(s), 0);
    W(0x303A, RON | RAN);
    W(0x301E, 0x00);
    CHECK_EQ(G(s)->sfr & GO, 0);
    W(0x301F, 0x81);
    CHECK_EQ(G(s)->sfr & GO, GO);
    CHECK_EQ(R(0x3030) & GO, GO);
    snes_run_frame(s);
    CHECK_EQ(G(s)->r[1], 0x1234);
    CHECK_EQ(G(s)->sfr & GO, 0);
    CHECK_EQ(G(s)->sfr & IRQ, IRQ);
    CHECK_EQ(G(s)->r[15], 0x8105); /* the STOP's address + 2 */
    CHECK_EQ(snes_debug_gsu_cycles(s), 15); /* 5 bytes fetched from ROM, 3 cycles each: IWT's 3, STOP, the next */
    CHECK_EQ(R(0x3030), 0x00);
    CHECK_EQ(G(s)->sfr & IRQ, IRQ); /* only $3031 clears it */
    CHECK_EQ(R(0x3031), 0x80);
    CHECK_EQ(G(s)->sfr & IRQ, 0);
    CHECK_EQ(R(0x3031), 0x00);
    /* snestu_gsu_exec does the same; a second run starts from the new address. */
    static const uint8_t two[] = {0xA2, 0x80, 0x00, 0x01}; /* IBT R2,#-128; STOP */
    snestu_gsu_code(s, 0x8200, two, sizeof two);
    snestu_gsu_exec(s, 0x00, 0x8200, 2);
    CHECK_EQ(G(s)->r[2], 0xFF80);
    CHECK_EQ(G(s)->r[15], 0x8204);
    snes_destroy(s);
}

TEST(snes_gsu_delayed_branch) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    /* BRA to $8103 with an IBT's first byte behind it: that byte still runs, its operand comes from the target. */
    static const uint8_t a[] = {0x05, 0x01, 0xA1, 0x22, 0x00, 0x01};
    snestu_gsu_code(s, 0x8100, a, sizeof a);
    snestu_gsu_exec(s, 0x00, 0x8100, 2);
    CHECK_EQ(G(s)->r[1], 0x22);
    CHECK_EQ(G(s)->r[15], 0x8106);
    /* BRA over an IBT R2 (skipped) with a NOP behind the branch. */
    static const uint8_t b[] = {0x05, 0x03, 0x01, 0xA2, 0x55, 0xA3, 0x33, 0x00, 0x01};
    snestu_gsu_code(s, 0x8200, b, sizeof b);
    snestu_gsu_exec(s, 0x00, 0x8200, 2);
    CHECK_EQ(G(s)->r[2], 0);
    CHECK_EQ(G(s)->r[3], 0x33);
    /* IWT R15,#$8320: the byte behind it runs first (an IBT R4 whose operand is the target's first byte). */
    static const uint8_t c[] = {0xFF, 0x20, 0x83, 0xA4, 0xA5, 0x66};
    static const uint8_t c2[] = {0x44, 0x00, 0x01};
    snestu_gsu_code(s, 0x8300, c, sizeof c);
    snestu_gsu_code(s, 0x8320, c2, sizeof c2);
    snestu_gsu_exec(s, 0x00, 0x8300, 2);
    CHECK_EQ(G(s)->r[4], 0x44);
    CHECK_EQ(G(s)->r[5], 0);
    CHECK_EQ(G(s)->r[15], 0x8323);
    /* JMP R9 (R9 set by the CPU), a NOP behind it. */
    static const uint8_t d[] = {0x99, 0x01, 0xA6, 0x11, 0x00, 0x01};
    static const uint8_t d2[] = {0xA7, 0x7F, 0x00, 0x01};
    snestu_gsu_code(s, 0x8400, d, sizeof d);
    snestu_gsu_code(s, 0x8480, d2, sizeof d2);
    W(0x3012, 0x80), W(0x3013, 0x84);
    snestu_gsu_exec(s, 0x00, 0x8400, 2);
    CHECK_EQ(G(s)->r[6], 0);
    CHECK_EQ(G(s)->r[7], 0x7F);
    /* The ten conditions, each flag set alone and together: taken skips the IBT R1,#1. */
    for (unsigned op = 0x05; op <= 0x0F; op++)
        for (unsigned f = 0; f < 16; f++) {
            bool z = f & 1, cy = f & 2, sg = f & 4, ov = f & 8, taken;
            switch (op) {
            case 0x05: taken = true; break;
            case 0x06: taken = sg == ov; break; /* BGE */
            case 0x07: taken = sg != ov; break; /* BLT */
            case 0x08: taken = !z; break;
            case 0x09: taken = z; break;
            case 0x0A: taken = !sg; break;
            case 0x0B: taken = sg; break;
            case 0x0C: taken = !cy; break;
            case 0x0D: taken = cy; break;
            case 0x0E: taken = !ov; break;
            default: taken = ov; break;
            }
            const uint8_t e[] = {(uint8_t)op, 0x03, 0x01, 0xA1, 0x01, 0x00, 0x01};
            snestu_gsu_code(s, 0x8500, e, sizeof e);
            W(0x3002, 0), W(0x3003, 0);
            W(0x3030, (uint8_t)(f << 1)); /* Z, CY, S, OV are bits 1-4 */
            snestu_gsu_exec(s, 0x00, 0x8500, 2);
            if (G(s)->r[1] != !taken) fprintf(stderr, "  branch $%02X with flags %X\n", op, f);
            CHECK_EQ(G(s)->r[1], !taken);
            CHECK_EQ(G(s)->sfr & 0x1E, f << 1); /* no flag changes */
        }
    /* A prefix before a branch is kept for the byte behind it; any other opcode clears it. Seen in SFR while the
     * GSU spins: ALT1 (bit 8) set by ALT1; BRA to itself with ALT2 behind it keeps adding; a NOP clears. */
    static const uint8_t g[] = {0x3D, 0x05, 0xFE, 0x3E};
    snestu_gsu_code(s, 0x8600, g, sizeof g);
    start(s, RON | RAN, 0x00, 0x8600);
    snes_debug_step(s);
    CHECK_EQ(G(s)->sfr & 0x0300, 0x0300);
    static const uint8_t h[] = {0x3D, 0x01, 0x05, 0xFE, 0x01};
    snestu_gsu_code(s, 0x8700, h, sizeof h);
    start(s, RON | RAN, 0x00, 0x8700);
    snes_debug_step(s);
    CHECK_EQ(G(s)->sfr & 0x0300, 0);
    snes_destroy(s);
}

TEST(snes_gsu_ownership) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    static const uint8_t loop[] = {0x05, 0xFE, 0x01}; /* BRA to itself; NOP */
    static const uint8_t stop[] = {0x00, 0x01};
    snestu_gsu_code(s, 0x8100, loop, sizeof loop);
    snestu_gsu_code(s, 0x8200, stop, sizeof stop);
    s->rom[4] = 0xC4, s->rom[0x7FEA] = 0xEA, s->rom[0x7FEB] = 0xEB, s->rom[0x7FEE] = 0xEE;
    s->rom[1] = 0xA1, s->rom[2] = 0xA2, s->rom[3] = 0xA3;
    W(0x700000, 0x5A);
    CHECK_EQ(R(0x700000), 0x5A);
    CHECK_EQ(R(0x006000), 0x5A); /* the window on the RAM's first 8 KiB */
    /* RON and RAN without GO: the CPU has both. */
    W(0x303A, RON | RAN);
    CHECK_EQ(R(0x008004), 0xC4);
    CHECK_EQ(R(0x700000), 0x5A);
    /* Running with both: the fixed vector bytes for ROM, open bus for RAM. */
    start(s, RON | RAN, 0x00, 0x8100);
    CHECK_EQ(R(0x00FFEA), 0x08);
    CHECK_EQ(R(0x00FFEB), 0x01);
    CHECK_EQ(R(0x00FFEE), 0x0C);
    CHECK_EQ(R(0x008004), 0x04);
    CHECK_EQ(R(0x008000), 0x00);
    CHECK_EQ(R(0x408006), 0x00); /* the 64 KiB banks too */
    CHECK_EQ(R(0x80FFE4), 0x04);
    CHECK_EQ(R(0x00FFE5), 0x01);
    CHECK_EQ(R(0x700000), 0x01); /* open bus: the last byte */
    CHECK_EQ(R(0x006000), 0x01);
    W(0x700000, 0x77);
    W(0x006001, 0x78);
    CHECK_EQ(s->sram[0], 0x5A);
    CHECK_EQ(s->sram[1], 0xFF);
    /* The CPU's DMA from ROM while the GSU owns it: open bus, here the $420B write's own byte. */
    W(0x2181, 0x00), W(0x2182, 0x10), W(0x2183, 0x00); /* the WRAM port at $7E:1000 */
    W(0x4300, 0x00), W(0x4301, 0x80), W(0x4302, 0x01), W(0x4303, 0x80), W(0x4304, 0x00), W(0x4305, 0x03),
        W(0x4306, 0x00);
    W(0x420B, 0x01);
    for (int i = 0; i < 8; i++) snes_debug_step(s);
    CHECK_EQ(s->wram[0x1000], 0x01);
    CHECK_EQ(s->wram[0x1001], 0x01);
    CHECK_EQ(s->wram[0x1002], 0x01);
    /* RON taken away while it runs: the CPU reads ROM again and the GSU waits until it is back. */
    W(0x303A, RAN);
    CHECK_EQ(R(0x00FFEA), 0xEA);
    CHECK_EQ(R(0x00FFEB), 0xEB);
    CHECK_EQ(R(0x00FFEE), 0xEE);
    CHECK_EQ(R(0x008004), 0xC4);
    CHECK_EQ(R(0x700000), 0xC4); /* RAM still the GSU's */
    uint64_t before = snes_debug_gsu_cycles(s);
    snes_run_frame(s);
    CHECK_EQ(snes_debug_gsu_cycles(s), before);
    CHECK_EQ(G(s)->sfr & GO, GO);
    W(0x303A, RON); /* and RAN away: the RAM is the CPU's */
    CHECK_EQ(R(0x700000), 0x5A);
    CHECK_EQ(R(0x008004), 0x04);
    snes_run_frame(s);
    CHECK(snes_debug_gsu_cycles(s) > before + 100000);
    /* Code in RAM waits for RAN the same way. */
    W(0x3030, 0x00);
    W(0x700100, 0xA1), W(0x700101, 0x42), W(0x700102, 0x00), W(0x700103, 0x01); /* IBT R1,#$42; STOP */
    start(s, RON, 0x70, 0x0100);
    before = snes_debug_gsu_cycles(s);
    snes_run_frame(s);
    CHECK_EQ(snes_debug_gsu_cycles(s), before);
    W(0x303A, RON | RAN);
    snes_run_frame(s);
    CHECK_EQ(G(s)->r[1], 0x42);
    CHECK_EQ(G(s)->sfr & GO, 0);
    /* After STOP both are the CPU's again, whatever RON and RAN say. */
    start(s, RON | RAN, 0x00, 0x8200);
    snes_run_frame(s);
    CHECK_EQ(G(s)->sfr & GO, 0);
    CHECK_EQ(G(s)->scmr, RON | RAN);
    CHECK_EQ(R(0x008004), 0xC4);
    CHECK_EQ(R(0x00FFEA), 0xEA);
    CHECK_EQ(R(0x700000), 0x5A);
    W(0x700000, 0x77);
    CHECK_EQ(s->sram[0], 0x77);
    snes_destroy(s);
}

/* The CPU in WAI at $7E:1001 with IRQs on (emulation mode: the IRQ vector $FFFE points at an STP at $8020); the
 * GSU runs 50 NOPs and a STOP. Line 5, clock 600: no line event comes before the STOP. */
static snes_t *wai_machine(uint8_t cfgr, uint64_t *t0) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    uint8_t code[52];
    memset(code, 0x01, sizeof code);
    code[50] = 0x00;
    snestu_gsu_code(s, 0x8100, code, sizeof code);
    s->rom[0x7FFE] = 0x20, s->rom[0x7FFF] = 0x80, s->rom[0x20] = 0xDB;
    static const uint8_t cpu[] = {0x58, 0xCB, 0xDB}; /* CLI; WAI; STP */
    snestu_go(s, 5, 600);
    snestu_code(s, 0x7E1000, cpu, sizeof cpu);
    w65816_regs_t r = *snes_debug_cpu(s);
    r.stp = false;
    snes_debug_set_cpu(s, &r);
    snes_debug_step(s);
    snes_debug_step(s);
    CHECK(snes_debug_cpu(s)->wai);
    W(0x3037, cfgr);
    start(s, RON | RAN, 0x00, 0x8100);
    *t0 = snes_debug_clock(s);
    return s;
}

TEST(snes_gsu_irq_to_cpu) {
    uint64_t t0, at = 0;
    snes_t *s = wai_machine(0x00, &t0);
    for (int i = 0; i < 50 && !at; i++) {
        snes_debug_step(s);
        if (snes_debug_cpu(s)->pc == 0x8020) at = snes_debug_clock(s);
    }
    /* The STOP begins 51 fetches from ROM (3 GSU cycles of 2 master clocks each) after the start: the first NOP's and
     * one behind each of the 50 NOPs; the CPU's interrupt entry takes 52 clocks. */
    uint64_t stop = t0 + 306;
    CHECK(at >= stop);
    CHECK(at <= stop + 80);
    int v, h;
    snes_debug_pos(s, &v, &h);
    CHECK_EQ(v, 5); /* not at the next line */
    CHECK(h < 1300);
    CHECK_EQ(G(s)->sfr & IRQ, IRQ);
    snes_destroy(s);
    /* Masked by CFGR bit 7: the flag is set, the CPU sleeps on. */
    s = wai_machine(0x80, &t0);
    for (int i = 0; i < 3; i++) snes_run_frame(s);
    CHECK_EQ(G(s)->sfr & (IRQ | GO), IRQ);
    CHECK(snes_debug_cpu(s)->wai);
    CHECK_EQ(snes_debug_cpu(s)->pc, 0x1002);
    /* Unmasked later with the flag still set: the line rises and the CPU wakes. */
    W(0x3037, 0x00);
    snes_run_frame(s);
    CHECK_EQ(snes_debug_cpu(s)->pc, 0x8021);
    snes_destroy(s);
}

/* A frame's master clocks: 262 lines of 1,364, NTSC's short line every other frame. */
static void check_frames(snes_t *s, int n) {
    int bad = 0;
    for (int f = 0; f < n; f++) {
        uint64_t c0 = snes_debug_clock(s), f0 = snes_debug_frames(s);
        snes_run_frame(s);
        uint64_t d = snes_debug_clock(s) - c0;
        if (d < 357364 - 16 || d > 357368 + 16 || snes_debug_frames(s) != f0 + 1) bad++;
    }
    CHECK_EQ(bad, 0);
}

TEST(snes_gsu_irq_masked_wai) {
    uint64_t t0;
    snes_t *s = wai_machine(0x80, &t0);
    snes_run_frame(s);
    check_frames(s, 60);
    CHECK(snes_debug_cpu(s)->wai);
    CHECK_EQ(G(s)->sfr & (IRQ | GO), IRQ);
    snes_destroy(s);
}

TEST(snes_gsu_never_stops) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    static const uint8_t loop[] = {0x05, 0xFE, 0x01};
    snestu_gsu_code(s, 0x8100, loop, sizeof loop);
    W(0x3039, 0x01); /* 21.48 MHz: a GSU cycle a master clock */
    start(s, RON | RAN, 0x00, 0x8100);
    snes_run_frame(s);
    uint64_t c0 = snes_debug_clock(s), g0 = snes_debug_gsu_cycles(s);
    check_frames(s, 600);
    uint64_t dc = snes_debug_clock(s) - c0, dg = snes_debug_gsu_cycles(s) - g0;
    CHECK(dg + 4 >= dc && dg <= dc + 4);
    CHECK_EQ(G(s)->sfr & GO, GO);
    /* At 10.74 MHz half as many. */
    W(0x3039, 0x00);
    c0 = snes_debug_clock(s), g0 = snes_debug_gsu_cycles(s);
    check_frames(s, 2);
    dc = snes_debug_clock(s) - c0, dg = snes_debug_gsu_cycles(s) - g0;
    CHECK(dg * 2 + 8 >= dc && dg * 2 <= dc + 8);
    snes_destroy(s);
}

TEST(snes_gsu_bad_banks) {
    /* Code bytes read $FF there: IWT R15,#$FFFF for ever. */
    static const struct {
        int exp_ram;
        uint8_t pbr, scmr;
    } cases[] = {{5, 0x7F, RON | RAN}, {5, 0xFF, RON | RAN}, {5, 0x60, 0}, {5, 0x72, 0}, {5, 0xC0, 0},
                 {0, 0x70, RON | RAN}, {0, 0x71, RAN}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        snes_t *s = snestu_fx_machine(32, 0x15, cases[i].exp_ram);
        CHECK(s != NULL);
        if (!s) continue;
        CHECK_EQ(s->sram == NULL, cases[i].exp_ram == 0);
        start(s, cases[i].scmr, cases[i].pbr, 0x1234);
        CHECK_EQ(R(0x3034), cases[i].pbr);
        snes_run_frame(s);
        uint64_t g0 = snes_debug_gsu_cycles(s);
        check_frames(s, 3);
        CHECK(snes_debug_gsu_cycles(s) > g0 + 300000); /* it runs: no bus to wait for */
        CHECK_EQ(G(s)->sfr & GO, GO);
        CHECK_EQ(G(s)->r[15], 0xFFFF);
        (void)R(0x700000), (void)R(0x006000);
        W(0x700000, 0x12);
        snes_destroy(s);
    }
    /* R15 running off a bank's end wraps inside the bank ($00:FFFF, then the ROM's mirror at $00:0000). */
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    static const uint8_t code[] = {0xA1, 0x09, 0x00, 0x01};
    snestu_gsu_code(s, 0x8000, code, sizeof code);
    s->rom[0x7FFF] = 0x01;
    snestu_gsu_exec(s, 0x00, 0xFFFF, 2);
    CHECK_EQ(G(s)->r[1], 0x09);
    CHECK_EQ(G(s)->r[15], 0x0004);
    /* ROMB $FF: the ROM buffer reads $FF there. */
    static const uint8_t romb[] = {0xA0, 0xFF, 0x3F, 0xDF, 0xFE, 0x00, 0x90, 0x11, 0xEF, 0x00, 0x01};
    snestu_gsu_code(s, 0x8100, romb, sizeof romb); /* IBT R0,#-1; ROMB; IWT R14,#$9000; TO R1; GETB; STOP */
    snestu_gsu_exec(s, 0x00, 0x8100, 2);
    CHECK_EQ(R(0x3036), 0xFF);
    CHECK_EQ(G(s)->r[1], 0x00FF);
    /* LJMP to bank $FF: code bytes $FF for ever, and the frames still end. */
    static const uint8_t ljmp[] = {0xA9, 0xFF, 0x3D, 0x99, 0x01}; /* IBT R9,#-1; LJMP R9; NOP */
    snestu_gsu_code(s, 0x8200, ljmp, sizeof ljmp);
    start(s, RON | RAN, 0x00, 0x8200);
    snes_run_frame(s);
    check_frames(s, 3);
    CHECK_EQ(R(0x3034), 0xFF);
    CHECK_EQ(G(s)->sfr & GO, GO);
    snes_destroy(s);
}

/* The CPU and a running GSU: reads see what the GSU has reached at the access's clock, a write of R15 restarts it,
 * SFR = 0 aborts. The machine's state at the end. */
static uint8_t *meets(size_t *n) {
    snes_t *s = snestu_fx_machine(32, 0x15, 5);
    uint8_t code[203];
    for (int k = 0; k < 100; k++) code[k * 2] = 0xA0, code[k * 2 + 1] = (uint8_t)(k + 1); /* IBT R0,#1 ... #100 */
    code[200] = 0x05, code[201] = 0xFE, code[202] = 0x01;
    snestu_gsu_code(s, 0x8100, code, sizeof code);
    static const uint8_t other[] = {0xA1, 0x77, 0x00, 0x01}; /* IBT R1,#$77; STOP */
    snestu_gsu_code(s, 0x8300, other, sizeof other);
    start(s, RON | RAN, 0x00, 0x8100);
    uint64_t t0 = snes_debug_clock(s);
    /* The first fetch takes 3 cycles (6 clocks), each IBT two fetches (12 clocks): IBT #k has begun, and so run,
     * when its first clock is before the read's. */
    for (int i = 0; i < 12; i++) {
        uint8_t r0 = R(0x3000);
        uint64_t t = snes_debug_clock(s);
        CHECK_EQ(r0, (t - t0 - 6 + 11) / 12);
        CHECK_EQ(R(0x3030) & GO, GO);
    }
    CHECK(G(s)->r[0] < 100);
    /* R15 written while it runs: it goes on from the new address. */
    W(0x301E, 0x00);
    W(0x301F, 0x83);
    snes_debug_step(s);
    CHECK_EQ(G(s)->r[1], 0x77);
    CHECK_EQ(G(s)->sfr & GO, 0);
    CHECK(G(s)->r[0] < 100);
    CHECK_EQ(G(s)->r[15], 0x8304);
    /* SFR = 0 while it runs: stopped at once, CBR 0, no IRQ. */
    (void)R(0x3031);
    start(s, RON | RAN, 0x00, 0x8100 + 200);
    snes_debug_step(s);
    CHECK_EQ(G(s)->sfr & GO, GO);
    W(0x3030, 0x00);
    CHECK_EQ(G(s)->sfr, 0);
    CHECK_EQ(G(s)->cbr, 0);
    CHECK_EQ(R(0x008004), s->rom[4]); /* the ROM is the CPU's again */
    uint64_t g0 = snes_debug_gsu_cycles(s);
    snes_run_frame(s);
    CHECK_EQ(snes_debug_gsu_cycles(s), g0);
    /* GO set again through SFR: it goes on where it was. */
    W(0x3030, GO);
    snes_run_frame(s);
    CHECK(snes_debug_gsu_cycles(s) > g0 + 100000);
    *n = snes_state_size(s);
    uint8_t *buf = malloc(*n);
    CHECK_EQ(snes_state_save(s, buf, *n), *n);
    snes_destroy(s);
    return buf;
}

TEST(snes_gsu_cpu_meets_running) {
    size_t n1, n2;
    uint8_t *a = meets(&n1), *b = meets(&n2);
    CHECK_EQ(n1, n2);
    CHECK(n1 == n2 && memcmp(a, b, n1) == 0);
    free(a);
    free(b);
}

/* Milestone 21c: the run loop checks the buses only when the CPU holds one. The digests below were taken from the code
 * that checked them before every instruction. */
static uint32_t digest(const snes_t *s, uint32_t crc, size_t ram) {
    return crc * 31 + snestu_crc32((const uint8_t *)&s->gsu, sizeof s->gsu) * 7 + snestu_crc32(s->sram, ram);
}

/* A loop that loads and stores RAM, from the code cache (even i) and from ROM (odd i): after each of 64 run lengths the
 * CPU takes the RAM, then the ROM too, waits 1,000 clocks each time, and gives both back. */
TEST(snes_gsu_bus_taken_midway) {
    static const uint8_t code[] = {0x02,             /* 8100 CACHE */
                                   0xF1, 0x00, 0x01, /* 8101 IWT R1,#$0100 */
                                   0xF2, 0x00, 0x02, /* 8104 IWT R2,#$0200 */
                                   0xFC, 0xFF, 0x7F, /* 8107 IWT R12,#$7FFF */
                                   0xFD, 0x0D, 0x81, /* 810A IWT R13,#$810D */
                                   0x41, 0xD0, 0x32, /* 810D LDW (R1); INC R0; STW (R2) */
                                   0xD1, 0xD3, 0x23, 0x54, 0x3C, 0x01}; /* INC R1; INC R3; WITH R3; ADD R4; LOOP; NOP */
    uint32_t crc = 0;
    for (unsigned i = 0; i < 64; i++) {
        snes_t *s = snestu_fx_machine(32, 0x15, 5);
        snestu_gsu_code(s, 0x8100, code, sizeof code);
        for (unsigned k = 0; k < 0x400; k++) s->sram[k] = (uint8_t)(k * 37);
        W(0x3039, i >> 1 & 1); /* both clock speeds */
        start(s, RON | RAN, 0x00, i & 1 ? 0x8101 : 0x8100);
        uint64_t t = s->gsu.clock + 700 + i * 5;
        snes_gsu_run(s, t);
        static const uint8_t scmr[4] = {RON, 0, RAN, RON | RAN};
        for (int k = 0; k < 4; k++) {
            snes_gsu_reg_write(s, 0x303A, scmr[k]);
            snes_gsu_run(s, t += 1000);
            crc = digest(s, crc, 0x400);
        }
        CHECK(s->gsu.r.sfr & GO);
        snes_destroy(s);
    }
    CHECK_EQ(crc, 0x35747B61);
}

static uint32_t seed;

static uint32_t rnd(void) {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return seed >> 7;
}

/* Random bytes as programs: every opcode behind every prefix, both generations and speeds, the CPU stepping in with
 * SCMR now and then. */
TEST(snes_gsu_random_programs) {
    uint32_t crc = 0;
    uint64_t cycles = 0;
    seed = 0x6502;
    for (unsigned i = 0; i < 40; i++) {
        snes_t *s = snestu_fx_machine(64, i & 1 ? 0x15 : 0x14, 7);
        for (unsigned k = 0; k < 0x10000; k++) s->rom[k] = (uint8_t)rnd();
        for (unsigned k = 0; k < 0x20000; k++) s->sram[k] = (uint8_t)rnd();
        uint64_t t = s->clock;
        for (int k = 0; k < 400; k++) {
            if (!(s->gsu.r.sfr & GO)) {
                for (uint16_t a = 0x3000; a < 0x301E; a++) snes_gsu_reg_write(s, a, (uint8_t)rnd());
                snes_gsu_reg_write(s, 0x3037, (uint8_t)rnd()), snes_gsu_reg_write(s, 0x3038, (uint8_t)rnd());
                snes_gsu_reg_write(s, 0x3039, (uint8_t)rnd());
                s->clock = t;
                uint8_t scmr = (uint8_t)(RON | RAN | rnd()), bank = rnd() & 3 ? 0x00 : (uint8_t)rnd();
                start(s, scmr, bank, (uint16_t)rnd());
                t = s->gsu.clock > t ? s->gsu.clock : t;
            }
            if (rnd() % 16 == 0) snes_gsu_reg_write(s, 0x303A, (uint8_t)rnd());
            else if (snes_gsu_owns(s) != (RON | RAN)) snes_gsu_reg_write(s, 0x303A, (uint8_t)(RON | RAN | rnd()));
            snes_gsu_run(s, t += rnd() % 512);
        }
        crc = digest(s, crc, 0x20000), cycles += s->gsu.cycles;
        snes_destroy(s);
    }
    CHECK(cycles > 1000000);
    CHECK_EQ(crc, 0xFAD966E9);
}
