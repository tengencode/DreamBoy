/* The machine's memory as RetroAchievements addresses it (spec §7.2; rcheevos' consoleinfo.c). Master System (11) and
 * Game Gear (15): 0x0000-0x1FFF the system RAM at $C000, 0x2000-0x9FFF the cartridge RAM as one 32 KiB block - always
 * served (zeros until written): rcheevos checks every address once as a game loads and turns off for good the
 * achievements whose address is not served, and these cartridges do not say whether they have RAM. SG-1000 (33): 0x0000-0x03FF its 1 KiB of system RAM; 0x4000-0x5FFF
 * the 8 KiB of work RAM at $8000 that a cartridge of 32 KiB or less has; the boards with 8 KiB at $C000 or RAM at $2000
 * (0x0400-0x3FFF) are not modelled, so those addresses are not served. A read stops at the first address not served;
 * reading changes nothing (no cheat patches). */
#include "sms_internal.h"

uint32_t sms_ra_peek(const sms_t *s, uint32_t address, uint8_t *buffer, uint32_t count) {
    if (address >= 0x10000) return 0;
    bool sg = s->console == SMS_CONSOLE_SG;
    bool cart_ram = sg ? (s->page_ram & 0x30) != 0 : true;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t a = address + i;
        if (sg && a < 0x400) buffer[i] = s->ram[a];
        else if (sg && a >= 0x4000 && a < 0x6000 && cart_ram) buffer[i] = s->cart_ram[a - 0x4000];
        else if (!sg && a < 0x2000) buffer[i] = s->ram[a];
        else if (!sg && a >= 0x2000 && a < 0xA000 && cart_ram) buffer[i] = s->cart_ram[a - 0x2000];
        else return i;
    }
    return count;
}
