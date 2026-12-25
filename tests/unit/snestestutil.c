#include "snestestutil.h"

#include <stdlib.h>
#include <string.h>

#include "test.h"

/* The checksum pair of the header at h: the pair's bytes add up to $1FE before and after. */
static void fix_sum(uint8_t *rom, size_t size, uint8_t *h) {
    h[0x1C] = h[0x1D] = 0xFF;
    h[0x1E] = h[0x1F] = 0x00;
    unsigned sum = 0;
    for (size_t i = 0; i < size; i++) sum += rom[i];
    h[0x1E] = (uint8_t)sum, h[0x1F] = (uint8_t)(sum >> 8);
    h[0x1C] = (uint8_t)~sum, h[0x1D] = (uint8_t)(~sum >> 8);
}

uint8_t *snestu_rom(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte, size_t *size) {
    static const uint32_t places[] = {[SNES_MAP_LOROM] = 0x7FC0, [SNES_MAP_HIROM] = 0xFFC0,
                                      [SNES_MAP_EXLOROM] = 0x407FC0, [SNES_MAP_EXHIROM] = 0x40FFC0};
    static const uint8_t map_bytes[] = {[SNES_MAP_LOROM] = 0x20, [SNES_MAP_HIROM] = 0x21, [SNES_MAP_EXLOROM] = 0x22,
                                        [SNES_MAP_EXHIROM] = 0x25};
    *size = kib * 1024;
    uint8_t *rom = calloc(1, *size);
    size_t bank = map == SNES_MAP_LOROM || map == SNES_MAP_EXLOROM ? 0x8000 : 0x10000;
    for (size_t b = 0; b * bank < *size; b++) rom[b * bank] = (uint8_t)b;
    uint32_t at = places[map];
    uint8_t *h = rom + at;
    memcpy(h, "SNESTU TEST ROM      ", 21);
    h[0x15] = map_bytes[map];
    h[0x16] = chip;
    uint8_t n = 0;
    while ((size_t)0x400 << n < *size) n++;
    h[0x17] = n;
    h[0x18] = ram_byte;
    h[0x19] = 0x01;
    h[0x3C] = 0x10, h[0x3D] = 0x80;          /* reset vector $8010 */
    rom[(at & ~0x7FFFu) + 0x10] = 0xDB;      /* STP */
    fix_sum(rom, *size, h);
    return rom;
}

uint8_t *snestu_fx_rom(size_t kib, uint8_t chip, int exp_ram, size_t *size) {
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, kib, chip, 0x00, size);
    if (exp_ram >= 0) rom[0x7FDA] = 0x33, rom[0x7FBD] = (uint8_t)exp_ram; /* the extended header's RAM byte */
    fix_sum(rom, *size, rom + 0x7FC0);
    return rom;
}

uint8_t *snestu_sa1_rom(size_t kib, uint8_t chip, uint8_t ram_byte, size_t *size) {
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, kib, chip, ram_byte, size);
    rom[0x7FD5] = 0x23; /* the SA-1's map byte */
    fix_sum(rom, *size, rom + 0x7FC0);
    return rom;
}

uint32_t snestu_crc32(const uint8_t *p, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

snes_t *snestu_machine(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte) {
    size_t size;
    uint8_t *rom = snestu_rom(map, kib, chip, ram_byte, &size);
    snes_t *s = snes_create();
    if (s && snes_load_rom(s, rom, size) != SNES_OK) {
        snes_destroy(s);
        s = NULL;
    }
    free(rom);
    return s;
}

snes_t *snestu_fx_machine(size_t kib, uint8_t chip, int exp_ram) {
    size_t size;
    uint8_t *rom = snestu_fx_rom(kib, chip, exp_ram, &size);
    snes_t *s = snes_create();
    if (s && snes_load_rom(s, rom, size) != SNES_OK) {
        snes_destroy(s);
        s = NULL;
    }
    free(rom);
    if (s) snes_debug_step(s); /* the reset code's STP, before a test hands the ROM to the GSU */
    return s;
}

snes_t *snestu_sa1_machine(size_t kib, uint8_t chip, uint8_t ram_byte) {
    size_t size;
    uint8_t *rom = snestu_sa1_rom(kib, chip, ram_byte, &size);
    snes_t *s = snes_create();
    if (s && snes_load_rom(s, rom, size) != SNES_OK) {
        snes_destroy(s);
        s = NULL;
    }
    free(rom);
    if (s) snes_debug_step(s); /* the reset code's STP */
    return s;
}

void snestu_gsu_code(snes_t *s, uint16_t at, const uint8_t *code, size_t n) {
    memcpy(s->rom + (at & 0x7FFF), code, n);
}

void snestu_gsu_exec(snes_t *s, uint8_t pbr, uint16_t pc, int max_frames) {
    snes_debug_write(s, 0x303A, 0x18); /* SCMR: RON | RAN */
    snes_debug_write(s, 0x3034, pbr);
    snes_debug_write(s, 0x301E, (uint8_t)pc);
    snes_debug_write(s, 0x301F, (uint8_t)(pc >> 8));
    for (int f = 0; f < max_frames && (snes_debug_gsu(s)->sfr & 0x20); f++) snes_run_frame(s);
    if (snes_debug_gsu(s)->sfr & 0x20) {
        fprintf(stderr, "  snestu_gsu_exec: GO still set after %d frames\n", max_frames);
        test_fail();
    }
}

void snestu_code(snes_t *s, uint32_t addr24, const uint8_t *code, size_t n) {
    for (size_t i = 0; i < n; i++) s->wram[((addr24 & 0x1FFFF) + i) & 0x1FFFF] = code[i];
    w65816_regs_t r = *snes_debug_cpu(s);
    r.pbr = (uint8_t)(addr24 >> 16);
    r.pc = (uint16_t)addr24;
    snes_debug_set_cpu(s, &r);
}

/* Moves the clock forward to line v, offset off of the line (syncing on the way; the events at off itself are left
 * for the next access to see). */
void snestu_go(snes_t *s, int v, uint32_t off) {
    for (;;) {
        snes_sync(s);
        if (s->io.v == v && off < s->io.line_len) {
            uint64_t t = s->io.line_start + off;
            if (off > 538 && s->clock < s->io.line_start + 538) { /* the refresh pause first */
                s->clock = s->io.line_start + 538;
                snes_sync(s);
            }
            if (s->clock <= t) {
                s->clock = t;
                return;
            }
        }
        s->clock = s->io.next_event;
    }
}

uint16_t snestu_px(const snes_t *s, unsigned x, unsigned y) {
    return snes_framebuffer(s)[y * SNES_WIDTH + x];
}

static void vram_word(snes_t *s, unsigned a, uint16_t v) {
    a &= 0x7FFF;
    s->ppu.vram[a * 2] = (uint8_t)v, s->ppu.vram[a * 2 + 1] = (uint8_t)(v >> 8);
}

void snestu_tile(snes_t *s, int bpp, unsigned index, const uint8_t px[64]) {
    for (unsigned r = 0; r < 8; r++)
        for (int k = 0; k < bpp; k += 2) {
            uint16_t v = 0;
            for (unsigned i = 0; i < 8; i++)
                v |= (uint16_t)((px[r * 8 + i] >> k & 1) << (7 - i) | (px[r * 8 + i] >> (k + 1) & 1) << (15 - i));
            vram_word(s, index * (unsigned)bpp * 4 + r + (unsigned)k * 4, v);
        }
}

void snestu_map(snes_t *s, int bg, unsigned col, unsigned row, uint16_t entry) {
    uint8_t sc = s->ppu.bgsc[bg];
    unsigned a = (unsigned)(sc & 0xFC) << 8 | (row & 31) << 5 | (col & 31);
    if ((col & 32) && (sc & 1)) a += 0x400;
    if ((row & 32) && (sc & 2)) a += sc & 1 ? 0x800 : 0x400;
    vram_word(s, a, entry);
}

snes_t *snestu_own_rom(const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", OWN_ROMS_DIR, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc((size_t)n);
    snes_t *s = NULL;
    if (rom && fread(rom, 1, (size_t)n, f) == (size_t)n) {
        s = snes_create();
        if (snes_load_rom(s, rom, (size_t)n) != SNES_OK) snes_destroy(s), s = NULL;
    }
    free(rom);
    fclose(f);
    return s;
}
