/* The Super FX (GSU): its registers at $3000-$34FF, its view of the cartridge, start and STOP, and the interpreter the
 * CPU's clock pulls along, with every opcode, the ROM and RAM buffers, the code cache and the cycle counts (the 21b
 * plan's Tasks 2-4; PLOT and RPIX are in gsu_plot.c).
 * Sources: fullsnes, "SNES Cart GSU-n Memory Map", "... I/O Map", the "GSU-n CPU ... Opcodes" chapters, "GSU-n
 * Code-Cache" and "GSU-n Other Caches"; superfamicom.org's Super FX flag and cycle-time tables. Nothing here comes
 * from another emulator's code.
 * Timing (decided in the plan from fullsnes's figures): a code byte costs 1 GSU cycle from the cache and 3 (at
 * 10.74 MHz) or 5 (at 21.48 MHz) from ROM or RAM, and every byte fetched is counted once, when it enters the
 * pipeline; a RAM data byte costs the same 3 / 5, a word twice that; the ROM buffer is filled 3 / 5 cycles after the
 * instruction that changed R14; the multiplies add 0 / 1 (8 bits) and 3 / 7 (16 bits) cycles, fast / slow. */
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

/* The first generation's ROM window is 1 MiB (a larger ROM repeats in it); the second's is the plan's 2 MiB map. */
uint32_t snes_gsu_rom_mask(const snes_t *s) {
    return s->cart.gsu2 ? s->rom_mask : s->rom_mask & 0xFFFFF;
}

/* The GSU's view (fullsnes, "GSU Memory Map", the GSU-2's for both generations): $00-$3F the ROM as LoROM, its lower
 * halves the same; $40-$5F the ROM in 64 KiB banks; $70-$71 the RAM. 2 MiB of ROM at most. A bank outside them reads
 * $FF (decided in the plan). */
static uint8_t gsu_read(const snes_t *s, uint8_t bank, uint16_t a) {
    if (bank < 0x40) return s->rom[(bank << 15 | (a & 0x7FFF)) & snes_gsu_rom_mask(s)];
    if (bank < 0x60) return s->rom[((bank & 0x1Fu) << 16 | a) & snes_gsu_rom_mask(s)];
    if ((bank == 0x70 || bank == 0x71) && s->sram) return s->sram[((bank & 1u) << 16 | a) & s->sram_mask];
    return 0xFF;
}

/* The code cache (fullsnes, "GSU-n Code-Cache"): the 512 bytes from CBR on; a byte is loaded when the GSU first
 * fetches it there, or with its whole line when the CPU writes the line's last byte. */
static inline bool in_cache(const snes_gsu_t *g, uint16_t a) {
    return (uint16_t)(a - g->r.cbr) < 0x200 && (g->cache_valid[(a & 0x1FF) >> 4] >> (a & 15) & 1);
}

static inline void cache_flush(snes_gsu_t *g) {
    memset(g->cache_valid, 0, sizeof g->cache_valid);
}

/* One code byte into the pipeline, and its cycles: 1 from the cache, `mem` from the bank (the byte then stays in the
 * cache when it is one of its 512). */
static inline uint8_t fetch(snes_t *s, uint8_t pbr, uint16_t a, unsigned mem, unsigned *cycles) {
    snes_gsu_t *g = &s->gsu;
    if ((uint16_t)(a - g->r.cbr) >= 0x200) {
        *cycles += mem;
        return gsu_read(s, pbr, a);
    }
    unsigned i = a & 0x1FF;
    if (g->cache_valid[i >> 4] >> (i & 15) & 1) {
        *cycles += 1;
    } else {
        *cycles += mem;
        g->cache[i] = gsu_read(s, pbr, a);
        g->cache_valid[i >> 4] |= (uint16_t)(1u << (i & 15));
    }
    return g->cache[i];
}

/* The bus the next instruction's code bytes are on (its operands and the byte behind it): none when the cache has
 * them all. */
static uint8_t code_bus(const snes_t *s) {
    const snes_gsu_t *g = &s->gsu;
    uint8_t op = g->pipe;
    unsigned n = (op >= 0x05 && op <= 0x0F) || op >> 4 == 0xA ? 1 : op >> 4 == 0xF ? 2 : 0;
    for (unsigned i = 0; i <= n; i++)
        if (!in_cache(g, (uint16_t)(g->r.r[15] + i))) return bank_bus(g->r.pbr);
    return 0;
}

/* GSU cycles until a buffer is free or filled; never more than its own longest time (a state from elsewhere). */
static inline unsigned buffer_wait(uint64_t ready, uint64_t now, unsigned mc) {
    if (ready <= now) return 0;
    uint64_t w = (ready - now + mc - 1) / mc;
    return w > 10 ? 10 : (unsigned)w;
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
 * The opcode byte's own fetch was counted when it entered the pipeline. */
static unsigned step(snes_t *s) {
    snes_gsu_t *g = &s->gsu;
    uint16_t *r = g->r.r, target = 0;
    uint8_t op = g->pipe, pbr = g->r.pbr, n = op & 15;
    unsigned cycles = 0, f = g->r.sfr, alt = f >> 8 & 3;
    unsigned mem = g->r.clsr ? 5 : 3, mc = g->r.clsr ? 1 : 2; /* an uncached byte's cycles; a cycle's master clocks */
    /* The fast multiplier: CFGR's MS0 on the second generation, and only at 10.74 MHz. */
    bool fast = (g->r.cfgr & 0x20) && s->cart.gsu2 && !g->r.clsr;
    uint16_t sv = r[g->sreg];
    bool jump = false, prefix = false, r14 = false, far = false;
#define OPERAND() fetch(s, pbr, r[15]++, mem, &cycles)
#define NOW (g->clock + (uint64_t)cycles * mc)
/* A RAM read waits for the store buffer, then takes its bytes' time; a store waits, then fills the buffer. */
#define RAM_LOAD(bytes) (cycles += buffer_wait(g->ram_ready, NOW, mc) + (bytes) * mem)
#define RAM_STORE(bytes) \
    (cycles += buffer_wait(g->ram_ready, NOW, mc), g->ram_ready = NOW + (uint64_t)(bytes) * mem * mc)
#define SET(reg, v) \
    ((reg) == 15 ? (void)(jump = true, target = (v)) : (void)(r[reg] = (v), r14 |= (reg) == 14))
#define DST(v) SET(g->dreg, (uint16_t)(v))
#define FLAGS(mask, bits) (g->r.sfr = (uint16_t)((g->r.sfr & ~(mask)) | (bits)))
    switch (op >> 4) {
    case 0x0:
        if (op == 0x00) { /* STOP: the IRQ flag is set even when CFGR masks the line */
            g->r.sfr = (uint16_t)((g->r.sfr & ~F_GO) | F_IRQ);
            g->irq_at = g->clock;
        } else if (op == 0x02) { /* CACHE: the cache moves to the next opcode's line, empty, unless it is there */
            if (g->r.cbr != (r[15] & 0xFFF0)) g->r.cbr = r[15] & 0xFFF0, cache_flush(g);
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
            RAM_STORE(alt & 1 ? 1 : 2);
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
            RAM_LOAD(alt & 1 ? 1 : 2);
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
        } else { /* PLOT; ALT1: RPIX. Each RAM byte they move takes a RAM byte's time. */
            unsigned bytes;
            if (alt & 1) {
                uint16_t v;
                bytes = snes_gsu_rpix(s, &v);
                DST(v);
                set_sz(g, v);
            } else {
                bytes = snes_gsu_plot(s);
            }
            if (bytes) RAM_LOAD(bytes);
        }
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
        cycles += fast ? 0 : 1;
        DST(v);
        set_sz(g, v);
        break;
    }
    case 0x9:
        if (n == 0) { /* SBK: the source to the last RAM address used */
            RAM_STORE(2);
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
            if (alt & 1) g->r.pbr = (uint8_t)r[n], target = sv, g->r.cbr = sv & 0xFFF0, cache_flush(g), far = true;
        } else { /* FMULT; ALT1: LMULT, the low word into R4 (16 x 16 bits signed, R6 the multiplier) */
            uint32_t p = (uint32_t)((int16_t)sv * (int16_t)r[6]);
            cycles += fast ? 3 : 7;
            if (alt & 1) r[4] = (uint16_t)p;
            DST(p >> 16); /* into R4 too: LMULT's low word is lost then */
            FLAGS(F_CY, p & 0x8000 ? F_CY : 0);
            set_sz(g, (uint16_t)(p >> 16));
        }
        break;
    case 0xA: /* IBT Rn,#pp; ALT1: LMS Rn,(yy); ALT2: SMS (yy),Rn — yy = the byte x 2 */
        if (alt) {
            g->ram_addr = (uint16_t)(OPERAND() << 1);
            if (alt & 1) {
                RAM_LOAD(2);
                SET(n, ram_read16(s, g->ram_addr));
            } else {
                RAM_STORE(2);
                ram_write16(s, g->ram_addr, r[n]);
            }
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
            cycles += buffer_wait(g->rom_ready, NOW, mc);
            set_colour(g, g->rom_buf);
        }
        break;
    case 0xE:
        if (n < 15) { /* DEC Rn */
            r14 |= n == 14;
            set_sz(g, --r[n]);
        } else { /* GETB; ALT1 GETBH; ALT2 GETBL; ALT3 GETBS */
            uint8_t b = g->rom_buf;
            cycles += buffer_wait(g->rom_ready, NOW, mc);
            DST(alt == 0 ? b : alt == 1 ? (sv & 0x00FF) | b << 8 : alt == 2 ? (sv & 0xFF00) | b : (uint16_t)(int8_t)b);
        }
        break;
    case 0xF: { /* IWT Rn,#yyxx; ALT1: LM Rn,(yyxx); ALT2: SM (yyxx),Rn */
        uint8_t lo = OPERAND();
        uint16_t v = (uint16_t)(lo | OPERAND() << 8);
        if (alt) g->ram_addr = v;
        if (alt & 1) {
            RAM_LOAD(2);
            v = ram_read16(s, v);
        }
        if (alt == 2) {
            RAM_STORE(2);
            ram_write16(s, v, r[n]);
        } else {
            SET(n, v);
        }
        break;
    }
    default: break;
    }
#undef SET
#undef DST
#undef FLAGS
#undef RAM_LOAD
#undef RAM_STORE
    if (!prefix) g->r.sfr &= ~F_PREFIX, g->sreg = g->dreg = 0; /* every opcode but a prefix or a branch */
    /* The byte behind an LJMP is the old bank's: it must not go into the new bank's cache. */
    g->pipe = far ? (cycles += mem, gsu_read(s, pbr, r[15]++)) : OPERAND();
    r[15] = jump ? target : r[15];
    if (r14) { /* a new R14: the ROM buffer reads ahead */
        g->rom_buf = gsu_read(s, g->r.rombr, r[14]);
        g->rom_ready = NOW + (uint64_t)mem * mc;
    }
#undef OPERAND
#undef NOW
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
        uint8_t bus = code_bus(s) | data_bus(g->pipe, g->r.sfr >> 8 & 3);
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
 * 64 bytes repeat $3000-$303F, the cache's window $3100-$32FF apart; -1 for the window. */
static int reg_index(uint16_t off) {
    if (off >= 0x3100 && off < 0x3300) return -1;
    int i = off & 0x3F;
    return i >= 0x20 ? i | 0x10 : i;
}

/* The caller has caught the GSU up to the CPU's clock. Unused and write-only registers read $00. */
uint8_t snes_gsu_reg_read(snes_t *s, uint16_t off) {
    snes_gsu_t *g = &s->gsu;
    int i = reg_index(off);
    if (i < 0) return g->cache[off - 0x3100];
    if (i < 0x20) return (uint8_t)(g->r.r[i >> 1] >> (i & 1) * 8);
    switch (i) {
    case 0x30: return (uint8_t)(g->r.sfr | (g->rom_ready > g->clock ? 0x40 : 0)); /* R: the ROM buffer is filling */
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
    if (i < 0) { /* the cache: a line's last byte marks the line loaded */
        g->cache[off - 0x3100] = v;
        if ((off & 15) == 15) g->cache_valid[(off - 0x3100) >> 4] = 0xFFFF;
        return;
    }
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
            /* Bits 1-5 can be written. GO = 0 stops the program, sets CBR = 0 and empties the cache. */
            g->r.sfr = (uint16_t)((g->r.sfr & ~0x3E) | (v & 0x3E));
            if (!(v & F_GO)) g->r.cbr = 0, cache_flush(g);
            break;
        case 0x34: g->r.pbr = v; break;
        case 0x37: g->r.cfgr = v & 0xA0; break; /* bit 7 masks the IRQ line, bit 5 MS0 */
        case 0x38: g->r.scbr = v; break;
        case 0x39: g->r.clsr = v & 1; break;
        case 0x3A:
            if ((g->r.scmr ^ v) & 0x27) snes_gsu_pixel_flush(s); /* a new depth or height: the row goes out first */
            g->r.scmr = v & 0x3F;
            break;
        default: return; /* BRAMR ($3033) has nothing to switch on any board made; the rest is read-only */
        }
    }
    if (!was_go && (g->r.sfr & F_GO)) g->clock = s->clock; /* it starts at the CPU's clock */
    owner_changed(s, before);
}

/* A state's chunk (state.c): the values that index a table are in range, the registers hold only bits they have, and
 * the chip's clocks sit where this core leaves them: its own at most a line ahead of the machine's (it runs whole
 * instructions, and to the line's next event beside a waiting CPU that its IRQ then wakes earlier) and never a frame
 * behind, the IRQ's and the buffers' not after it (the buffers by their own short times). PBR, ROMBR, R0-R15
 * and the caches' contents are safe whatever they hold. */
bool snes_gsu_state_ok(const snes_t *s, const uint8_t *chunk, uint64_t clock) {
    snes_gsu_t g;
    memcpy(&g, chunk, sizeof g);
    return g.sreg < 16 && g.dreg < 16 && g.r.rambr <= 1 && !(g.r.scmr & 0xC0) && !(g.r.por & 0xE0) && g.r.clsr <= 1 &&
           !(g.r.cfgr & 0x5F) && !(g.r.cbr & 0x000F) && !(g.r.sfr & ~(0x1E | F_GO | F_PREFIX | F_IRQ)) &&
           g.r.vcr == (s->cart.gsu2 ? 0x04 : 0x01) && !(g.px_x & 7) && g.clock <= clock + 4096 &&
           clock <= g.clock + 500000 && g.irq_at <= g.clock && g.rom_ready <= g.clock + 1024 &&
           g.ram_ready <= g.clock + 1024;
}

/* The line to the CPU: SFR's IRQ flag unless CFGR bit 7 masks it; it rose at the STOP's clock. */
bool snes_gsu_irq(const snes_t *s, uint64_t *at) {
    *at = s->gsu.irq_at;
    return (s->gsu.r.sfr & F_IRQ) && !(s->gsu.r.cfgr & 0x80);
}
