/* The cartridge chips (NESdev wiki: "MMC1", "UxROM", "CNROM", "AxROM", "Color Dreams", "UNROM 512", "BNROM",
 * "NINA-001", "GxROM", "Camerica"). The registers live in n->mapper; nes_mapper_update turns them into the banks:
 * byte offsets into the PRG / CHR copy, every bank number wrapped to the ROM's size. MMC3 is Task 10's.
 * Bus conflicts are not emulated (games and homebrew write the value the ROM holds there anyway). */
#include <string.h>

#include "nes_internal.h"

/* An 8 KiB PRG bank into window `slot` ($8000 + slot * $2000); a negative bank counts from the end. */
static void prg8(nes_t *n, int slot, int bank) {
    int banks = (int)(n->info.prg_size >> 13);
    n->prg_map[slot] = (uint32_t)((bank % banks + banks) % banks) << 13;
}

static void prg16(nes_t *n, int slot, int bank) {
    prg8(n, slot * 2, bank * 2);
    prg8(n, slot * 2 + 1, bank * 2 + 1);
}

static void prg32(nes_t *n, int bank) {
    prg16(n, 0, bank * 2);
    prg16(n, 1, bank * 2 + 1);
}

static void prg_last16(nes_t *n) { /* the last 16 KiB at $C000 */
    prg8(n, 2, -2);
    prg8(n, 3, -1);
}

/* 1 KiB CHR banks from `bank` on into windows slot .. slot + count - 1. */
static void chr(nes_t *n, int slot, int count, unsigned bank) {
    uint32_t banks = (n->info.chr_size ? n->info.chr_size : n->info.chr_ram_size) >> 10;
    for (int i = 0; i < count; i++) n->chr_map[slot + i] = (bank + (unsigned)i) % banks << 10;
}

static mirror_t one_screen(bool upper) {
    return upper ? MIRROR_SINGLE1 : MIRROR_SINGLE0;
}

static bool nina001(const nes_t *n) { /* mapper 34's other board: CHR-ROM over 8 KiB, or NES 2.0 says so */
    return n->info.chr_size > 0x2000 || n->info.submapper == 1;
}

static void mmc1(nes_t *n) {
    static const mirror_t mirror[4] = {MIRROR_SINGLE0, MIRROR_SINGLE1, MIRROR_V, MIRROR_H};
    const uint8_t *r = n->mapper.reg;
    uint8_t ctrl = r[0], chr0 = r[1], prg = r[3] & 0x0F;
    n->mirroring = mirror[ctrl & 3];
    if (ctrl & 0x10) {
        chr(n, 0, 4, chr0 * 4u);
        chr(n, 4, 4, r[2] * 4u);
    } else chr(n, 0, 8, (chr0 & 0x1E) * 4u);
    /* SUROM: CHR bit 4 is PRG A18, the 256 KiB half, for the fixed banks too (on smaller ROMs it wraps away).
     * shortcut: CHR register 0 decides in 4 KiB mode as well; games write both alike. */
    int outer = chr0 & 0x10;
    switch (ctrl >> 2 & 3) {
    case 0: case 1: prg32(n, ((prg & 0x0E) | outer) >> 1); break;
    case 2: prg16(n, 0, outer); prg16(n, 1, prg | outer); break;
    default: prg16(n, 0, prg | outer); prg16(n, 1, 0x0F | outer); break;
    }
    n->ram_on = !(r[3] & 0x10);
    /* SOROM / SXROM: CHR bit 3 is PRG-RAM A13, bit 2 A14. */
    uint32_t ram_banks = n->prg_ram_len >> 13;
    if (ram_banks) n->ram_map = (uint32_t)((chr0 >> 3 & 1) | (chr0 >> 1 & 2)) % ram_banks << 13;
}

void nes_mapper_update(nes_t *n) {
    const uint8_t *r = n->mapper.reg;
    n->mirroring = n->info.mirroring;
    n->ram_on = true;
    n->ram_map = 0;
    prg32(n, 0);
    chr(n, 0, 8, 0);
    switch (n->info.mapper) {
    case 1: mmc1(n); break;
    case 2: prg16(n, 0, r[0]); prg_last16(n); break;
    case 3: chr(n, 0, 8, r[0] * 8u); break;
    case 7:
        prg32(n, r[0] & 7);
        n->mirroring = one_screen(r[0] & 0x10);
        break;
    case 11: prg32(n, r[0] & 3); chr(n, 0, 8, (r[0] >> 4) * 8u); break;
    case 30:
        prg16(n, 0, r[0] & 0x1F);
        prg_last16(n);
        chr(n, 0, 8, (r[0] >> 5 & 3) * 8u);
        if (n->info.mirroring == MIRROR_SINGLE0) n->mirroring = one_screen(r[0] & 0x80); /* the header's "one screen" */
        break;
    case 34:
        prg32(n, r[0]);
        if (nina001(n)) {
            chr(n, 0, 4, r[1] * 4u);
            chr(n, 4, 4, r[2] * 4u);
        }
        break;
    case 66: prg32(n, r[0] >> 4 & 3); chr(n, 0, 8, (r[0] & 3) * 8u); break;
    case 71:
        prg16(n, 0, r[0]);
        prg_last16(n);
        if (n->info.submapper == 1) n->mirroring = one_screen(r[1] & 0x10);
        break;
    default: break; /* NROM: 32 KiB (16 KiB mirrored), 8 KiB CHR */
    }
}

void nes_mapper_reset(nes_t *n) {
    memset(&n->mapper, 0, sizeof n->mapper);
    if (n->info.mapper == 1) n->mapper.reg[0] = 0x0C; /* PRG mode 3: the last bank at $C000 */
    nes_mapper_update(n);
}

static void mmc1_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_mapper_t *m = &n->mapper;
    /* A write on the cycle right after another is ignored (a read-modify-write's second write). */
    bool ignored = n->cycles == m->last_write + 1;
    m->last_write = n->cycles;
    if (ignored) return;
    if (v & 0x80) {
        m->shift = m->shift_n = 0;
        m->reg[0] |= 0x0C;
    } else {
        m->shift |= (uint8_t)((v & 1) << m->shift_n);
        if (++m->shift_n < 5) return;
        m->reg[addr >> 13 & 3] = m->shift;
        m->shift = m->shift_n = 0;
    }
    nes_mapper_update(n);
}

void nes_mapper_write(nes_t *n, uint16_t addr, uint8_t v) {
    nes_mapper_t *m = &n->mapper;
    switch (n->info.mapper) {
    case 0: return;
    case 1:
        if (addr < 0x8000) return;
        mmc1_write(n, addr, v);
        return;
    case 30: /* with a battery, $8000-$BFFF talks to the flash chip (saves not kept: ignored) */
        if (addr < (n->info.battery ? 0xC000 : 0x8000)) return;
        m->reg[0] = v;
        break;
    case 34:
        if (nina001(n)) {
            if (addr < 0x7FFD || addr > 0x7FFF) return;
            m->reg[addr - 0x7FFD] = v;
        } else if (addr >= 0x8000) m->reg[0] = v;
        else return;
        break;
    case 71:
        if (addr >= 0xC000) m->reg[0] = v;
        else if (addr >= 0x8000 && addr < 0xA000) m->reg[1] = v;
        else return;
        break;
    default:
        if (addr < 0x8000) return;
        m->reg[0] = v;
        break;
    }
    nes_mapper_update(n);
}
