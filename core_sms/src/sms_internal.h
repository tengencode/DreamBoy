#ifndef SMS_INTERNAL_H
#define SMS_INTERNAL_H

#include <stdbool.h>

#include "sms.h"
#include "sms_debug.h"

/* Every name seen outside its file starts with sms_: all the cores are linked into one program. */

/* The two TV systems' numbers, one row each (sms_timings[sms_tv_t]). SMS Power!, "Sega Master System VDP
 * documentation" (Charles MacDonald): 228 CPU cycles (342 pixels) a line, 262 lines NTSC, 313 PAL. */
typedef struct {
    uint32_t cpu_hz;
    uint16_t lines;
    uint16_t cycles_per_line;
} sms_timing_t;
extern const sms_timing_t sms_timings[2];

struct sms {
    sms_console_t console;
    sms_tv_t tv;         /* for the next load / reset */
    sms_region_t region; /* for the next load / reset */

    /* The cartridge (cart.c): the file without a copier header, padded to whole 16 KiB banks by repeating it, so a
     * bank number taken modulo rom_banks never reads outside the buffer. Never part of a save state. */
    uint8_t *rom;
    uint32_t rom_size;  /* the file's bytes, a copier header skipped */
    uint32_t rom_banks; /* 16 KiB banks in rom (at least 1) */
    uint32_t crc32;     /* of the whole file */

    uint8_t ram[SMS_RAM_SIZE];
};

sms_err_t sms_cart_load(sms_t *s, const uint8_t *rom, size_t size);
void sms_cart_free(sms_t *s);

#endif
