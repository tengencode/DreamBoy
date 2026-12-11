#include "nestestutil.h"

#include <stdlib.h>
#include <string.h>

uint8_t *nestu_rom(size_t prg_kib, size_t chr_kib, int mapper, uint8_t flags6, size_t *size) {
    size_t trainer = (flags6 & 0x04) ? 512 : 0;
    size_t prg = prg_kib * 1024, chr = chr_kib * 1024;
    *size = 16 + trainer + prg + chr;
    uint8_t *rom = calloc(1, *size);
    memcpy(rom, "NES\x1A", 4);
    rom[4] = (uint8_t)(prg_kib / 16);
    rom[5] = (uint8_t)(chr_kib / 8);
    rom[6] = (uint8_t)(flags6 | (mapper & 0x0F) << 4);
    rom[7] = (uint8_t)(mapper & 0xF0);
    uint8_t *p = rom + 16 + trainer;
    for (size_t i = 0; i < prg / 0x2000; i++) p[i * 0x2000] = (uint8_t)i;
    p[prg - 4] = 0x00; /* reset vector ($FFFC / $FFFD) = $8000 */
    p[prg - 3] = 0x80;
    for (size_t i = 0; i < chr / 0x400; i++) p[prg + i * 0x400] = (uint8_t)i;
    return rom;
}

nes_t *nestu_boot(const uint8_t *code, size_t n) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    uint8_t *prg = rom + 16;
    memcpy(prg, code, n);
    prg[0x1000] = prg[0x1100] = 0x40;       /* RTI at $9000 and $9100 */
    prg[0x7FFA] = 0x00, prg[0x7FFB] = 0x90; /* NMI */
    prg[0x7FFE] = 0x00, prg[0x7FFF] = 0x91; /* IRQ / BRK */
    nes_t *m = nes_create();
    nes_load_rom(m, rom, size);
    free(rom);
    return m;
}

uint64_t nestu_step(nes_t *n) {
    uint64_t before = nes_debug_cycles(n);
    nes_debug_step(n);
    return nes_debug_cycles(n) - before;
}

uint64_t nestu_exec(nes_t *n, const uint8_t *code, size_t len) {
    memcpy(&n->ram[0x700], code, len);
    nes_debug_set_reg(n, NES_REG_PC, 0x700);
    return nestu_step(n);
}

nestu_access_t nestu_log[32];
int nestu_logged;

static void log_access(nes_t *n, uint16_t addr, uint8_t v, bool write) {
    if (nestu_logged < 32) nestu_log[nestu_logged] = (nestu_access_t){addr, v, write};
    nestu_logged++;
}

void nestu_log_on(nes_t *n) {
    nestu_logged = 0;
    n->debug_hook = log_access;
}

uint16_t nestu_px(const nes_t *n, int x, int y) {
    return nes_framebuffer(n)[y * NES_WIDTH + x];
}

void nestu_tile(nes_t *n, int table, int index, const char *rows[8]) {
    uint16_t base = (uint16_t)(table << 12 | index << 4);
    for (int r = 0; r < 8; r++) {
        uint8_t lo = 0, hi = 0;
        for (int c = 0; c < 8; c++) {
            int v = rows[r][c] - '0';
            lo = (uint8_t)(lo << 1 | (v & 1));
            hi = (uint8_t)(hi << 1 | v >> 1);
        }
        nes_cart_chr_write(n, (uint16_t)(base + r), lo);
        nes_cart_chr_write(n, (uint16_t)(base + r + 8), hi);
    }
}
