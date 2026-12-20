/* The Super FX (GSU): its registers at $3000-$34FF, its view of the cartridge, start and STOP, and the interpreter the
 * CPU's clock pulls along, with every opcode and the ROM and RAM buffers (the 21b plan's Tasks 2-3; the code cache,
 * the exact cycle counts and PLOT come in Tasks 4-5).
 * Sources: fullsnes, "SNES Cart GSU-n Memory Map", "... I/O Map", the "GSU-n CPU ... Opcodes" chapters and "GSU-n
 * Other Caches"; superfamicom.org's Super FX flag table. Nothing here comes from another emulator's code. */
#include <string.h>

#include "snes_internal.h"

/* SFR's bits (fullsnes, "GSU I/O Map") and SCMR's bus bits. */
enum { F_Z = 0x0002, F_CY = 0x0004, F_S = 0x0008, F_OV = 0x0010, F_GO = 0x0020, F_ALT1 = 0x0100, F_ALT2 = 0x0200,
       F_B = 0x1000, F_IRQ = 0x8000, F_PREFIX = F_ALT1 | F_ALT2 | F_B,
       SCMR_RAN = 0x08, SCMR_RON = 0x10 };

void snes_gsu_reset(snes_t *s) {
    memset(&s->gsu, 0, sizeof s->gsu);
    s->gsu.r.vcr = s->cart.gsu2 ? 0x04 : 0x01; /* fullsnes, VCR: 1 the first chip, 4 the GSU-2 */
    s->gsu.pipe = 0x01;                        /* NOP */
}

/* SCMR's RON and RAN bits while GO is set: the buses the GSU has now. With GO clear the CPU has both, whatever the
 * bits say (decided in the 21b plan). */
uint8_t snes_gsu_owns(const snes_t *s) {
    return s->gsu.r.sfr & F_GO ? s->gsu.r.scmr & (SCMR_RON | SCMR_RAN) : 0;
}

/* The bus a bank of the GSU's view is on: ROM in $00-$5F, RAM in $70-$71, none elsewhere. */
static inline uint8_t bank_bus(uint8_t bank) {
    return bank < 0x60 ? SCMR_RON : bank == 0x70 || bank == 0x71 ? SCMR_RAN : 0;
}

/* The GSU's view (fullsnes, "GSU Memory Map", the GSU-2's for both generations): $00-$3F the ROM as LoROM, its lower
 * halves the same; $40-$5F the ROM in 64 KiB banks; $70-$71 the RAM. 2 MiB of ROM at most. A bank outside them reads
 * $FF (decided in the plan). */
static uint8_t gsu_read(const snes_t *s, uint8_t bank, uint16_t a) {
    if (bank < 0x40) return s->rom[(bank << 15 | (a & 0x7FFF)) & s->rom_mask];
    if (bank < 0x60) return s->rom[((bank & 0x1Fu) << 16 | a) & s->rom_mask];
    if ((bank == 0x70 || bank == 0x71) && s->sram) return s->sram[((bank & 1u) << 16 | a) & s->sram_mask];
    return 0xFF;
}

/* The RAM as the GSU addresses it: bank RAMBR, folded into the RAM's size; without RAM reads give $FF. */
static inline uint8_t ram_read(const snes_t *s, uint16_t a) {
    return s->sram ? s->sram[((uint32_t)s->gsu.r.rambr << 16 | a) & s->sram_mask] : 0xFF;
}

static inline void ram_write(snes_t *s, uint16_t a, uint8_t v) {
    if (!s->sram) return;
    s->sram[((uint32_t)s->gsu.r.rambr << 16 | a) & s->sram_mask] = v;
    s->save_dirty = true;
}

/* A word has its low byte at the address and its high byte at the address ^ 1 (fullsnes: an odd address reaches the
 * same two bytes the other way round). */
static inline uint16_t ram_read16(const snes_t *s, uint16_t a) {
    return (uint16_t)(ram_read(s, a) | ram_read(s, a ^ 1) << 8);
}

static inline void ram_write16(snes_t *s, uint16_t a, uint16_t v) {
    ram_write(s, a, (uint8_t)v);
    ram_write(s, a ^ 1, (uint8_t)(v >> 8));
}

static inline void set_sz(snes_gsu_t *g, uint16_t v) {
    g->r.sfr = (uint16_t)((g->r.sfr & ~(F_S | F_Z)) | (v & 0x8000 ? F_S : 0) | (v ? 0 : F_Z));
}

/* The bus an opcode's data is on, by its byte and the ALT bits: the RAM for loads, stores, SBK, PLOT and RPIX, the
 * ROM for GETB / GETC (the ROM buffer). */
static uint8_t data_bus(uint8_t op, unsigned alt) {
    unsigned n = op & 15;
    switch (op >> 4) {
    case 0x3: return n < 12 ? SCMR_RAN : 0;
    case 0x4: return n <= 12 ? SCMR_RAN : 0;
    case 0x9: return n == 0 ? SCMR_RAN : 0;
    case 0xA:
    case 0xF: return alt ? SCMR_RAN : 0;
    case 0xD: return n == 15 && alt < 2 ? SCMR_RON : 0;
    case 0xE: return n == 15 ? SCMR_RON : 0;
    default: return 0;
    }
}

/* COLOR and GETC (fullsnes, "GSU-n Bitmap I/O", POR): bit 2 puts the value's high nibble into its low one, bit 3
 * keeps the colour register's high nibble. */
static void set_colour(snes_gsu_t *g, uint8_t v) {
    if (g->r.por & 0x04) v = (uint8_t)((v & 0xF0) | v >> 4);
    g->r.colr = g->r.por & 0x08 ? (uint8_t)((g->r.colr & 0xF0) | (v & 0x0F)) : v;
}

/* One instruction, a prefix byte included: its GSU cycles. The byte behind it is already in the pipeline, so the byte
 * after a jump runs before the jump's target, and R15 is the address of the byte after the opcode (fullsnes, "GSU
 * CPU JMP and Prefix Opcodes"). An ALT prefix an opcode has no form for is ignored, ALT3 falling back to ALT1.
 * Every byte fetched is a cycle here; Task 4 makes the counts exact. */
static unsigned step(snes_t *s) {
    snes_gsu_t *g = &s->gsu;
    uint16_t *r = g->r.r, target = 0;
    uint8_t op = g->pipe, pbr = g->r.pbr, n = op & 15;
    unsigned cycles = 1, f = g->r.sfr, alt = f >> 8 & 3;
    uint16_t sv = r[g->sreg];
    bool jump = false, prefix = false, r14 = false;
#define OPERAND() (cycles++, gsu_read(s, pbr, r[15]++))
#define SET(reg, v) \
    ((reg) == 15 ? (void)(jump = true, target = (v)) : (void)(r[reg] = (v), r14 |= (reg) == 14))
#define DST(v) SET(g->dreg, (uint16_t)(v))
#define FLAGS(mask, bits) (g->r.sfr = (uint16_t)((g->r.sfr & ~(mask)) | (bits)))
    switch (op >> 4) {
    case 0x0:
        if (op == 0x00) { /* STOP: the IRQ flag is set even when CFGR masks the line */
            g->r.sfr = (uint16_t)((g->r.sfr & ~F_GO) | F_IRQ);
            g->irq_at = g->clock;
        } else if (op == 0x02) { /* CACHE: the cache moves to the next opcode's line */
            g->r.cbr = r[15] & 0xFFF0;
        } else if (op == 0x03) { /* LSR: S is cleared */
            DST(sv >> 1);
            FLAGS(F_S | F_CY | F_Z, (sv & 1 ? F_CY : 0) | (sv >> 1 ? 0 : F_Z));
        } else if (op == 0x04) { /* ROL through the carry */
            uint16_t v = (uint16_t)(sv << 1 | (f & F_CY ? 1 : 0));
            DST(v);
            FLAGS(F_CY, sv & 0x8000 ? F_CY : 0);
            set_sz(g, v);
        } else if (op >= 0x05) { /* BRA BGE BLT BNE BEQ BPL BMI BCC BCS BVC BVS: the prefixes stay */
            /* Each pair tests one bit, the even opcode for 0 and the odd one for 1: S ^ OV, Z, S, CY, OV. */
            static const uint8_t flag[8] = {0, 0, 0, 0, F_Z, F_S, F_CY, F_OV};
            int8_t e = (int8_t)OPERAND();
            unsigned bit = op < 0x08 ? (f >> 3 ^ f >> 4) & 1 : !!(f & flag[op >> 1]);
            if (op == 0x05 || bit == (op & 1u)) jump = true, target = (uint16_t)(r[15] + e);
            prefix = true;
        }
        break; /* $01 NOP */
    case 0x1: /* TO Rn; after WITH: MOVE Rn,Sreg */
        if (f & F_B) SET(n, sv);
        else g->dreg = n, prefix = true;
        break;
    case 0x2: g->sreg = g->dreg = n, g->r.sfr |= F_B, prefix = true; break; /* WITH Rn */
    case 0x3:
        if (n < 12) { /* STW (Rn); ALT1: STB (Rn) */
            g->ram_addr = r[n];
            if (alt & 1) ram_write(s, r[n], (uint8_t)sv);
            else ram_write16(s, r[n], sv);
        } else if (n == 12) { /* LOOP: R12 counts down, R13 is the loop's start */
            set_sz(g, --r[12]);
            if (r[12]) jump = true, target = r[13];
        } else {
            g->r.sfr |= (uint16_t)((op - 0x3C) << 8), prefix = true; /* ALT1, ALT2, ALT3 = both */
        }
        break;
    case 0x4:
        if (n < 12) { /* LDW (Rn); ALT1: LDB (Rn) */
            g->ram_addr = r[n];
            DST(alt & 1 ? ram_read(s, r[n]) : ram_read16(s, r[n]));
        } else if (n == 13) { /* SWAP */
            uint16_t v = (uint16_t)(sv << 8 | sv >> 8);
            DST(v);
            set_sz(g, v);
        } else if (n == 14) { /* COLOR; ALT1: CMODE */
            if (alt & 1) g->r.por = sv & 0x1F;
            else set_colour(g, (uint8_t)sv);
        } else if (n == 15) { /* NOT */
            DST(~sv);
            set_sz(g, (uint16_t)~sv);
        } /* $4C PLOT / RPIX: Task 5 */
        break;
    case 0x5:   /* ADD Rn; ALT1 ADC Rn; ALT2 ADD #n; ALT3 ADC #n */
    case 0x6: { /* SUB Rn; ALT1 SBC Rn; ALT2 SUB #n; ALT3 CMP Rn */
        bool sub = op & 0x20, cmp = sub && alt == 3;
        uint16_t v = (alt & 2) && !cmp ? n : r[n];
        unsigned c = (alt & 1) && !cmp ? !!(f & F_CY) : sub;
        /* A - B - (1 - C) is A + ~B + C: the carry out is "no borrow". */
        uint32_t sum = (uint32_t)sv + (sub ? (uint16_t)~v : v) + c;
        unsigned ov = (sub ? sv ^ v : ~(sv ^ v)) & (sv ^ sum) & 0x8000;
        if (!cmp) DST(sum);
        FLAGS(F_OV | F_CY, (ov ? F_OV : 0) | (sum > 0xFFFF ? F_CY : 0));
        set_sz(g, (uint16_t)sum);
        break;
    }
    case 0x7:
        if (n == 0) { /* MERGE: R7's high byte over R8's; Z is set when its bits are not 0 (fullsnes) */
            uint16_t v = (uint16_t)((r[7] & 0xFF00) | r[8] >> 8);
            DST(v);
            FLAGS(F_S | F_OV | F_CY | F_Z, (v & 0x8080 ? F_S : 0) | (v & 0xC0C0 ? F_OV : 0) | (v & 0xE0E0 ? F_CY : 0) |
                                               (v & 0xF0F0 ? F_Z : 0));
            break;
        } /* fallthrough: AND Rn; ALT1 BIC Rn; ALT2 AND #n; ALT3 BIC #n */
    case 0xC: { /* OR Rn; ALT1 XOR Rn; ALT2 OR #n; ALT3 XOR #n */
        uint16_t v = alt & 2 ? n : r[n];
        if (op == 0xC0) v = sv >> 8; /* HIB: S from bit 7 */
        else if (op < 0x80) v = sv & (alt & 1 ? (uint16_t)~v : v);
        else v = alt & 1 ? sv ^ v : sv | v;
        DST(v);
        set_sz(g, op == 0xC0 ? (uint16_t)(v << 8) : v);
        break;
    }
    case 0x8: { /* MULT Rn; ALT1 UMULT Rn; ALT2 MULT #n; ALT3 UMULT #n: 8 x 8 bits */
        uint16_t v = alt & 2 ? n : r[n];
        v = alt & 1 ? (uint16_t)((sv & 0xFF) * (v & 0xFF)) : (uint16_t)((int8_t)sv * (int8_t)v);
        DST(v);
        set_sz(g, v);
        break;
    }
    case 0x9:
        if (n == 0) { /* SBK: the source to the last RAM address used */
            ram_write16(s, g->ram_addr, sv);
        } else if (n <= 4) { /* LINK #n */
            r[11] = (uint16_t)(r[15] + n);
        } else if (n == 5 || n == 14) { /* SEX; LOB: S from bit 7 */
            uint16_t v = n == 5 ? (uint16_t)(int8_t)sv : sv & 0xFF;
            DST(v);
            set_sz(g, (uint16_t)(int8_t)sv);
        } else if (n == 6) { /* ASR; ALT1: DIV2, where -1 gives 0 */
            uint16_t v = (alt & 1) && sv == 0xFFFF ? 0 : (uint16_t)(sv >> 1 | (sv & 0x8000));
            DST(v);
            FLAGS(F_CY, sv & 1 ? F_CY : 0);
            set_sz(g, v);
        } else if (n == 7) { /* ROR through the carry */
            uint16_t v = (uint16_t)(sv >> 1 | (f & F_CY ? 0x8000 : 0));
            DST(v);
            FLAGS(F_CY, sv & 1 ? F_CY : 0);
            set_sz(g, v);
        } else if (n <= 13) { /* JMP Rn; ALT1: LJMP Rn, the bank from Rn and the address from the source */
            jump = true, target = r[n];
            if (alt & 1) g->r.pbr = (uint8_t)r[n], target = sv, g->r.cbr = sv & 0xFFF0;
        } else { /* FMULT; ALT1: LMULT, the low word into R4 (16 x 16 bits signed, R6 the multiplier) */
            uint32_t p = (uint32_t)((int16_t)sv * (int16_t)r[6]);
            if (alt & 1) r[4] = (uint16_t)p;
            DST(p >> 16); /* into R4 too: LMULT's low word is lost then */
            FLAGS(F_CY, p & 0x8000 ? F_CY : 0);
            set_sz(g, (uint16_t)(p >> 16));
        }
        break;
    case 0xA: /* IBT Rn,#pp; ALT1: LMS Rn,(yy); ALT2: SMS (yy),Rn — yy = the byte x 2 */
        if (alt) {
            g->ram_addr = (uint16_t)(OPERAND() << 1);
            if (alt & 1) SET(n, ram_read16(s, g->ram_addr));
            else ram_write16(s, g->ram_addr, r[n]);
        } else {
            SET(n, (uint16_t)(int8_t)OPERAND());
        }
        break;
    case 0xB: /* FROM Rn; after WITH: MOVES Dreg,Rn with Z, S and OV = bit 7 */
        if (f & F_B) {
            DST(r[n]);
            FLAGS(F_OV, r[n] & 0x80 ? F_OV : 0);
            set_sz(g, r[n]);
        } else {
            g->sreg = n, prefix = true;
        }
        break;
    case 0xD:
        if (n < 15) { /* INC Rn */
            r14 |= n == 14;
            set_sz(g, ++r[n]);
        } else if (alt == 2) { /* RAMB */
            g->r.rambr = sv & 1;
        } else if (alt == 3) { /* ROMB: the ROM buffer keeps the old bank's byte */
            g->r.rombr = (uint8_t)sv;
        } else { /* GETC */
            set_colour(g, g->rom_buf);
        }
        break;
    case 0xE:
        if (n < 15) { /* DEC Rn */
            r14 |= n == 14;
            set_sz(g, --r[n]);
        } else { /* GETB; ALT1 GETBH; ALT2 GETBL; ALT3 GETBS */
            uint8_t b = g->rom_buf;
            DST(alt == 0 ? b : alt == 1 ? (sv & 0x00FF) | b << 8 : alt == 2 ? (sv & 0xFF00) | b : (uint16_t)(int8_t)b);
        }
        break;
    case 0xF: { /* IWT Rn,#yyxx; ALT1: LM Rn,(yyxx); ALT2: SM (yyxx),Rn */
        uint8_t lo = OPERAND();
        uint16_t v = (uint16_t)(lo | OPERAND() << 8);
        if (alt) g->ram_addr = v;
        if (alt & 1) v = ram_read16(s, v);
        if (alt == 2) ram_write16(s, v, r[n]);
        else SET(n, v);
        break;
    }
    default: break;
    }
#undef OPERAND
#undef SET
#undef DST
#undef FLAGS
    if (!prefix) g->r.sfr &= ~F_PREFIX, g->sreg = g->dreg = 0; /* every opcode but a prefix or a branch */
    if (r14) g->rom_buf = gsu_read(s, g->r.rombr, r[14]);     /* a new R14: the ROM buffer reads ahead */
    g->pipe = gsu_read(s, pbr, r[15]);
    r[15] = jump ? target : (uint16_t)(r[15] + 1);
    return cycles;
}

/* GO, RON or RAN changed: the CPU's ROM and RAM pages change hands. */
static void owner_changed(snes_t *s, uint8_t before) {
    if (snes_gsu_owns(s) != before) snes_bus_map(s);
}

/* Whole instructions while GO is set and its clock is behind `until`; a GSU cycle is 2 master clocks at 10.74 MHz,
 * 1 at 21.48 MHz (CLSR). Stopped, or waiting for a bus the CPU holds, its clock follows the CPU's. */
void snes_gsu_run(snes_t *s, uint64_t until) {
    snes_gsu_t *g = &s->gsu;
    uint8_t before = snes_gsu_owns(s);
    while ((g->r.sfr & F_GO) && g->clock < until) {
        uint8_t bus = bank_bus(g->r.pbr) | data_bus(g->pipe, g->r.sfr >> 8 & 3);
        if (bus & ~g->r.scmr) break;
        unsigned n = step(s);
        g->cycles += n;
        g->clock += g->r.clsr ? n : n * 2;
    }
    if (g->clock < until) g->clock = until;
    owner_changed(s, before);
}

uint8_t snes_gsu_vector_byte(uint32_t a) {
    /* fullsnes, "GSU Memory Map": with GO and RON set the CPU reads $0100 at every even address, but $0104 at $xxx4,
     * $0108 at $xxxA and $010C at $xxxE (the COP, NMI and IRQ vectors). */
    static const uint8_t low[8] = {0x00, 0x00, 0x04, 0x00, 0x00, 0x08, 0x00, 0x0C};
    return a & 1 ? 0x01 : low[a >> 1 & 7];
}

/* $3000-$34FF onto $00-$3F (the GSU-2's mirrors, fullsnes "GSU I/O Map"): $3020-$302F repeat $3030-$303F, every
 * 64 bytes repeat $3000-$303F, the cache's window $3100-$32FF (Task 4) apart; -1 for the window. */
static int reg_index(uint16_t off) {
    if (off >= 0x3100 && off < 0x3300) return -1;
    int i = off & 0x3F;
    return i >= 0x20 ? i | 0x10 : i;
}

/* The caller has caught the GSU up to the CPU's clock. Unused and write-only registers read $00. */
uint8_t snes_gsu_reg_read(snes_t *s, uint16_t off) {
    snes_gsu_t *g = &s->gsu;
    int i = reg_index(off);
    if (i < 0) return 0x00;
    if (i < 0x20) return (uint8_t)(g->r.r[i >> 1] >> (i & 1) * 8);
    switch (i) {
    case 0x30: return (uint8_t)g->r.sfr;
    case 0x31: {
        uint8_t v = (uint8_t)(g->r.sfr >> 8);
        g->r.sfr &= ~F_IRQ; /* reading it takes the IRQ back */
        return v;
    }
    case 0x34: return g->r.pbr;
    case 0x36: return g->r.rombr;
    case 0x3B: return g->r.vcr;
    case 0x3C: return g->r.rambr;
    case 0x3E: return (uint8_t)g->r.cbr;
    case 0x3F: return (uint8_t)(g->r.cbr >> 8);
    default: return 0x00;
    }
}

void snes_gsu_reg_write(snes_t *s, uint16_t off, uint8_t v) {
    snes_gsu_t *g = &s->gsu;
    int i = reg_index(off);
    uint8_t before = snes_gsu_owns(s);
    bool was_go = g->r.sfr & F_GO;
    if (i < 0) return;
    if (i < 0x20) {
        /* An even address only latches the byte; an odd one writes the word. R15's high byte also sets GO. */
        if (!(i & 1)) {
            g->latch = v;
            return;
        }
        g->r.r[i >> 1] = (uint16_t)(v << 8 | g->latch);
        if (i == 0x1D) g->rom_buf = gsu_read(s, g->r.rombr, g->r.r[14]); /* R14: the ROM buffer reads ahead */
        if (i != 0x1F) return;
        /* The GSU goes on from R15 as after a jump with a NOP behind it: the NOP clears the prefixes. */
        g->pipe = 0x01;
        g->r.sfr |= F_GO;
    } else {
        switch (i) {
        case 0x30:
            /* Bits 1-5 can be written. GO = 0 stops the program and sets CBR = 0 (the cache emptied: Task 4). */
            g->r.sfr = (uint16_t)((g->r.sfr & ~0x3E) | (v & 0x3E));
            if (!(v & F_GO)) g->r.cbr = 0;
            break;
        case 0x34: g->r.pbr = v; break;
        case 0x37: g->r.cfgr = v & 0xA0; break; /* bit 7 masks the IRQ line, bit 5 MS0 */
        case 0x38: g->r.scbr = v; break;
        case 0x39: g->r.clsr = v & 1; break;
        case 0x3A: g->r.scmr = v & 0x3F; break;
        default: return; /* BRAMR ($3033) has nothing to switch on any board made; the rest is read-only */
        }
    }
    if (!was_go && (g->r.sfr & F_GO)) g->clock = s->clock; /* it starts at the CPU's clock */
    owner_changed(s, before);
}

/* The line to the CPU: SFR's IRQ flag unless CFGR bit 7 masks it; it rose at the STOP's clock. */
bool snes_gsu_irq(const snes_t *s, uint64_t *at) {
    *at = s->gsu.irq_at;
    return (s->gsu.r.sfr & F_IRQ) && !(s->gsu.r.cfgr & 0x80);
}
