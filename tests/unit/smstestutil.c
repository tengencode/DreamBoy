#include "smstestutil.h"

#include <stdlib.h>
#include <string.h>

uint8_t *smstu_rom(size_t kib, size_t *size) {
    *size = kib * 1024;
    uint8_t *rom = calloc(1, *size);
    for (size_t bank = 0; bank * 0x4000 + 0x2000 < *size; bank++) rom[bank * 0x4000 + 0x2000] = (uint8_t)bank;
    return rom;
}

sms_t *smstu_boot(sms_console_t c, const uint8_t *code, size_t n) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    rom[0] = 0xC3, rom[1] = 0x00, rom[2] = 0x01;     /* JP $0100 */
    rom[0x38] = 0xFB, rom[0x39] = 0xED, rom[0x3A] = 0x4D; /* EI; RETI */
    rom[0x66] = 0xED, rom[0x67] = 0x45;               /* RETN */
    memcpy(rom + 0x100, code, n);
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

uint64_t smstu_step(sms_t *s) {
    uint64_t before = sms_debug_cycles(s);
    sms_debug_step(s);
    return sms_debug_cycles(s) - before;
}

uint64_t smstu_exec(sms_t *s, const uint8_t *code, size_t len) {
    memcpy(&s->ram[0x1000], code, len);
    sms_debug_set_reg(s, SMS_REG_PC, 0xD000);
    s->z80.halted = false;
    return smstu_step(s);
}

uint16_t smstu_px(const sms_t *s, int x, int y) {
    return sms_framebuffer(s)[y * sms_width(s) + x];
}

void smstu_tile(sms_t *s, int index, const char *const rows[8]) {
    for (int r = 0; r < 8; r++) {
        uint8_t planes[4] = {0, 0, 0, 0};
        for (int c = 0; c < 8; c++) {
            char ch = rows[r][c];
            int v = ch >= 'a' ? ch - 'a' + 10 : ch - '0';
            for (int p = 0; p < 4; p++) planes[p] = (uint8_t)(planes[p] << 1 | (v >> p & 1));
        }
        for (int p = 0; p < 4; p++) s->vdp.vram[(index * 32 + r * 4 + p) & 0x3FFF] = planes[p];
    }
}

void smstu_name(sms_t *s, int col, int row, uint16_t entry) {
    unsigned at = ((s->vdp.reg[2] & 0x0E) << 10) + (unsigned)(row * 32 + col) * 2;
    s->vdp.vram[at & 0x3FFF] = (uint8_t)entry;
    s->vdp.vram[(at + 1) & 0x3FFF] = (uint8_t)(entry >> 8);
}
