/* The machine's memory as RetroAchievements addresses it (spec §7.2; rcheevos' consoleinfo.c, console 3):
 * 0x000000-0x01FFFF WRAM, 0x020000-0x09FFFF the cartridge RAM as far as it goes (an SA-1's BW-RAM, a Super FX's RAM),
 * 0x0A0000-0x0A07FF the SA-1's I-RAM. A read stops at the first address not served; reading changes nothing (no cheat
 * patches). */
#include "snes_internal.h"

uint32_t snes_ra_peek(const snes_t *s, uint32_t address, uint8_t *buffer, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t a = address + i;
        if (a < address) return i; /* past 4 GiB */
        if (a < 0x20000) buffer[i] = s->wram[a];
        else if (s->sram && a - 0x20000 <= s->sram_mask && a < 0xA0000) buffer[i] = s->sram[a - 0x20000];
        else if (s->coproc == SNES_COPROC_SA1 && a >= 0xA0000 && a < 0xA0800) buffer[i] = s->sa1.iram[a - 0xA0000];
        else return i;
    }
    return count;
}
