#ifndef SNES_DEBUG_H
#define SNES_DEBUG_H

#include "snes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* For tests and tools only. */

typedef enum { SNES_MAP_LOROM, SNES_MAP_HIROM, SNES_MAP_EXLOROM, SNES_MAP_EXHIROM } snes_map_t;
typedef enum { SNES_CHIP_NONE, SNES_CHIP_DSP1, SNES_CHIP_SUPERFX, SNES_CHIP_SA1, SNES_CHIP_OTHER } snes_chip_t;
typedef struct {
    snes_map_t map;
    snes_chip_t chip;
    bool fastrom, battery, pair_ok; /* pair_ok: checksum ^ complement == 0xFFFF */
    uint32_t header_at;             /* in the file without its copier header */
    uint32_t ram_size;              /* bytes, 0..128 KiB (Super FX boards up to 512 KiB) */
    uint8_t country;
    char title[22];
} snes_cart_info_t;

/* Pure: what the internal header says. rom is without a copier header; false when size is not 32 KiB to 8 MiB. */
bool snes_cart_parse(const uint8_t *rom, size_t size, snes_cart_info_t *out);
const snes_cart_info_t *snes_debug_cart(const snes_t *s);

#ifdef __cplusplus
}
#endif

#endif
