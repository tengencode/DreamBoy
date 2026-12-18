#ifndef SNES_INTERNAL_H
#define SNES_INTERNAL_H

#include "snes.h"
#include "snes_debug.h"

/* Every name seen outside its file starts with snes_: all the cores are linked into one program. */

/* One 8 KiB page of the CPU's 24-bit address space (bus.c): memory (p non-NULL: byte = p[addr & mask]), the
 * system area's registers, or nothing (open bus). */
enum { SNES_PG_OPEN, SNES_PG_IO, SNES_PG_ROM, SNES_PG_RAM };
typedef struct {
    uint8_t *p;
    uint16_t mask;
    uint8_t kind;
} snes_page_t;

struct snes {
    uint8_t *rom;       /* the file without a copier header, mirrored up to a power of two (rom_mask + 1 bytes) */
    uint32_t rom_size;  /* the file's bytes without a copier header */
    uint32_t rom_mask;
    uint8_t *sram;      /* cartridge RAM, sram_mask + 1 bytes; NULL when the cartridge has none */
    uint32_t sram_mask;
    uint32_t crc32;
    snes_cart_info_t cart;
    snes_tv_t tv;
    uint8_t wram[0x20000];

    w65816_regs_t cpu;
    uint64_t clock;   /* master clocks since power-on */
    uint8_t mdr;      /* the last byte on the CPU's bus: what an access nothing drives reads (open bus) */
    bool memsel;      /* $420D bit 0: banks $80-$FF's ROM at 6 clocks */
    uint32_t wmadd;   /* $2181-$2183, the WRAM port's 17-bit address */
    snes_page_t page[2048];
};

/* cart.c */
snes_err_t snes_cart_load(snes_t *s, const uint8_t *rom, size_t size);
void snes_cart_free(snes_t *s);
/* What the internal header of a whole file (a copier header skipped) says; true when that header is valid. */
bool snes_cart_header(const uint8_t *rom, size_t size, snes_cart_info_t *out);

/* bus.c */
void snes_bus_map(snes_t *s); /* builds page[] from the cartridge's layout */
uint8_t snes_bus_read(snes_t *s, uint32_t a);  /* one CPU access: adds its 6, 8 or 12 clocks first */
void snes_bus_write(snes_t *s, uint32_t a, uint8_t v);
uint8_t snes_bus_peek(const snes_t *s, uint32_t a);

/* cpu.c: the main CPU, the 65816 template's instance */
int snes_cpu_step(snes_t *s); /* the template's step: 0 while stopped or waiting */
void snes_cpu_reset(snes_t *s);

#endif
