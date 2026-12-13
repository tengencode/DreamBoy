/* The machine's memory as RetroAchievements addresses it (spec §7.2). rcheevos' layout for the NES (console 7,
 * _rc_memory_regions_nes in its consoleinfo.c) is the CPU's address space: system RAM at $0000-$07FF with its
 * mirrors to $1FFF, the registers at $2000-$401F, cartridge space at $4020-$5FFF, cartridge RAM at $6000-$7FFF and
 * the ROM at $8000-$FFFF. Served here: the RAM and its mirrors, the PRG-RAM (the bank mapped now, whatever its
 * enable bits say; the MMC6's 1 KiB mirrored) and the ROM as mapped (no cheat patches). Not served: $2000-$5FFF,
 * whose reads have side effects (the picture chip, the controller) or differ by board. Reading changes nothing. */
#include "nes_internal.h"

uint32_t nes_ra_peek(const nes_t *n, uint32_t address, uint8_t *buffer, uint32_t count) {
    if (address >= 0x10000) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t a = address + i;
        if (a < 0x2000) buffer[i] = n->ram[a & 0x7FF];
        else if (a >= 0x6000 && a < 0x8000 && n->prg_ram)
            buffer[i] = n->prg_ram[nes_mmc6(n) ? a & 0x3FF : n->ram_map + (a & 0x1FFF)];
        else if (a >= 0x8000 && a < 0x10000 && n->info.prg) buffer[i] = nes_cart_read(n, (uint16_t)a, 0);
        else return i;
    }
    return count;
}
