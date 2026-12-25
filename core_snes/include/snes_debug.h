#ifndef SNES_DEBUG_H
#define SNES_DEBUG_H

#include "snes.h"
#include "spc700_regs.h"
#include "w65816_regs.h"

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
    bool gsu2;                      /* a Super FX of the second generation (chip byte $15) */
    uint32_t header_at;             /* in the file without its copier header */
    uint32_t ram_size;              /* bytes, 0..128 KiB (SA-1 boards up to 256 KiB) */
    uint8_t country;
    char title[22];
} snes_cart_info_t;

/* Pure: what the internal header says. rom is without a copier header; false when size is not 32 KiB to 8 MiB. */
bool snes_cart_parse(const uint8_t *rom, size_t size, snes_cart_info_t *out);
const snes_cart_info_t *snes_debug_cart(const snes_t *s);

const w65816_regs_t *snes_debug_cpu(const snes_t *s);
void snes_debug_set_cpu(snes_t *s, const w65816_regs_t *r);
uint8_t snes_debug_peek(const snes_t *s, uint32_t addr24);            /* the CPU's view, no side effects, no time */
void snes_debug_step(snes_t *s);                                      /* one CPU step (instruction or interrupt entry) */
uint64_t snes_debug_clock(const snes_t *s);                           /* master clocks since power-on */
uint8_t snes_debug_read(snes_t *s, uint32_t addr24);                  /* a CPU bus access now: its time and side effects */
void snes_debug_write(snes_t *s, uint32_t addr24, uint8_t v);
void snes_debug_pos(const snes_t *s, int *v, int *hclock);            /* the line and the master clock within it */
uint64_t snes_debug_frames(const snes_t *s);                          /* frames begun since power-on (V = 0) */
const uint8_t *snes_debug_vram(const snes_t *s);                      /* 64 KiB */
const uint8_t *snes_debug_cgram(const snes_t *s);                     /* 512 bytes */
const uint8_t *snes_debug_oam(const snes_t *s);                       /* 544 bytes */
unsigned snes_debug_bg_map(const snes_t *s, int bg);                  /* BGnSC's tile map: its VRAM word address */
const uint8_t *snes_debug_aram(const snes_t *s);                      /* the sound RAM, 64 KiB */
const spc700_regs_t *snes_debug_smp(const snes_t *s);                 /* the sound processor's registers */
const uint8_t *snes_debug_dsp_regs(const snes_t *s);                  /* the S-DSP's 128 registers */
/* The Super FX's registers as the CPU reads them at $3000-$303F (fullsnes, "SNES Cart GSU-n I/O Map"). */
typedef struct {
    uint16_t r[16]; /* R0-R15 */
    uint16_t sfr;   /* Z 1, CY 2, S 3, OV 4, GO 5, R 6, ALT1 8, ALT2 9, IL 10, IH 11, B 12, IRQ 15 */
    uint16_t cbr;
    uint8_t pbr, rombr, rambr, cfgr, scbr, clsr, scmr, por, colr, vcr;
} snes_gsu_regs_t;
const snes_gsu_regs_t *snes_debug_gsu(const snes_t *s);               /* NULL unless the cartridge has a Super FX */
uint64_t snes_debug_gsu_cycles(const snes_t *s);                      /* GSU cycles run since power-on */
const w65816_regs_t *snes_debug_sa1(const snes_t *s);                 /* NULL unless the cartridge has an SA-1 */
const uint8_t *snes_debug_iram(const snes_t *s);                      /* the SA-1's I-RAM, 2 KiB; NULL unless SA-1 */
void snes_debug_chip_sync(snes_t *s);                                 /* catch the cartridge's chip up to the CPU's clock */
uint64_t snes_debug_chip_entries(const snes_t *s);                    /* times the chip code was entered (debug build) */

#ifdef __cplusplus
}
#endif

#endif
