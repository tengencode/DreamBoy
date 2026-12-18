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

/* The CPU's side of the console (timing.c, bus.c): lines and frames, the interrupt registers, the joypads,
 * multiply and divide. Cleared at power-on. */
typedef struct {
    /* lines and frames */
    uint64_t line_start;  /* the master clock of the line's dot 0 */
    uint64_t next_event;  /* the master clock of the next line event (snes_sync runs it) */
    uint64_t frames;      /* frames begun (V = 0) since power-on */
    uint16_t v, line_len; /* the line, its master clocks (1,360 / 1,364 / 1,368) */
    int16_t done;         /* the line's events at offsets <= done have run */
    bool field;           /* toggles at each V = 0 */
    bool frame_ready;     /* VBlank began: snes_run_frame stops at the next instruction boundary */
    bool interlace, overscan; /* SETINI's bits (Task 7 writes them) */
    /* interrupts */
    uint8_t nmitimen;
    uint16_t htime, vtime;
    bool rdnmi, timeup;   /* $4210 / $4211 bit 7 */
    bool nmi_pending;     /* an NMI edge at nmi_at not yet handed to the CPU */
    uint64_t nmi_at, irq_at;
    uint64_t last_access; /* the master clock at which the CPU's last cycle began */
    /* joypads */
    uint16_t joy[4];      /* $4218-$421F */
    uint16_t shift[2];    /* $4016 / $4017's shift registers */
    bool strobe;
    uint64_t joy_until;   /* HVBJOY bit 0 is set until this clock */
    /* multiply and divide, a step a CPU cycle (worked out when read) */
    uint8_t wrmpya, wrio;
    uint16_t wrdiv, rddiv, rdmpy;
    uint16_t m_operand;   /* the multiplicand (shifted as it goes) or the divisor */
    uint8_t m_left;       /* steps still to run */
    bool m_div;           /* a division (else a multiplication) */
    uint64_t m_cyc;       /* the CPU cycle of the write that started it */
    /* the counter latch ($2137, WRIO bit 7) */
    uint16_t lat_h, lat_v;
    bool latched;
} snes_io_t;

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
    uint64_t cyc;     /* CPU cycles (accesses and internal cycles) since power-on */
    uint16_t pad;     /* player 1's keys as the pad sends them (B first) */
    snes_io_t io;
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

/* timing.c */
void snes_timing_reset(snes_t *s);
void snes_sync(snes_t *s);           /* runs every line event up to s->clock */
void snes_timing_changed(snes_t *s); /* NMITIMEN, HTIME or VTIME written: plan the next event again */
void snes_latch_counters(snes_t *s); /* the H / V counter latch */
int snes_hdot(const snes_t *s);      /* the H counter now */
uint8_t snes_hvbjoy(snes_t *s);      /* $4212's bits 7, 6 and 0 */

/* cpu.c: the main CPU, the 65816 template's instance */
int snes_cpu_step(snes_t *s); /* the template's step: 0 while stopped or waiting */
void snes_cpu_run(snes_t *s);  /* one step, a stopped or waiting CPU's skip to the next event, and the catch-up */
void snes_cpu_reset(snes_t *s);

#endif
