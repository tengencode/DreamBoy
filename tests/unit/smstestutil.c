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
