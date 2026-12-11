#ifndef NES_INTERNAL_H
#define NES_INTERNAL_H

#include <stdbool.h>

#include "nes.h"
#include "nes_debug.h"

/* Every name seen outside its file starts with nes_: all the cores are linked into one program. */

/* The two TV systems' numbers, one row each (nes_regions[nes_timing_t]); the parts of the machine read them. */
typedef struct {
    uint32_t cpu_hz;
    uint32_t cycles_per_frame_x2; /* 59,561 / 66,495: a frame is 29,780.5 / 33,247.5 CPU cycles */
    uint16_t lines;               /* picture lines a frame: 262 / 312 */
    uint8_t dots_per_cycle_x5;    /* picture dots per CPU cycle, times 5: 15 (3) / 16 (3.2) */
} nes_region_t;
extern const nes_region_t nes_regions[2];

typedef enum { MIRROR_H, MIRROR_V, MIRROR_SINGLE0, MIRROR_SINGLE1, MIRROR_FOUR } mirror_t;

/* What the loaded file is: set by nes_load_rom, never part of a save state. */
typedef struct {
    uint8_t *prg, *chr;     /* the ROMs as the file has them (not padded) */
    uint32_t prg_size;      /* a whole number of 8 KiB banks */
    uint32_t chr_size;      /* a whole number of 1 KiB banks; 0: the cartridge has CHR-RAM */
    uint32_t chr_ram_size;  /* 0, or a power of two of at least 8 KiB (the NES 2.0 size, else 8 KiB) */
    uint32_t prg_ram_size;  /* PRG-RAM the header names (iNES: 8 KiB without a battery) */
    uint32_t nvram_size;    /* battery-kept PRG-RAM the header names (iNES: 8 KiB with a battery) */
    uint32_t crc32;         /* of the whole file */
    uint16_t mapper;
    uint8_t submapper;
    uint8_t timing_field;   /* NES 2.0 byte 12 bits 0-1 (0 NTSC, 1 PAL, 2 multi-region, 3 Dendy); iNES 0 */
    mirror_t mirroring;
    bool battery, trainer, nes2;
} cart_info_t;

enum { NES_FLAG_C = 0x01, NES_FLAG_Z = 0x02, NES_FLAG_I = 0x04, NES_FLAG_D = 0x08, NES_FLAG_B = 0x10,
       NES_FLAG_U = 0x20, NES_FLAG_V = 0x40, NES_FLAG_N = 0x80 };
enum { NES_IRQ_FRAME = 1, NES_IRQ_DMC = 2, NES_IRQ_MAPPER = 4 }; /* the IRQ line's sources (nes_cpu_set_irq) */

typedef struct {
    uint16_t pc;
    uint8_t a, x, y, s;
    uint8_t p;       /* bit 5 always set; B never (it exists only in the pushed copy) */
    uint8_t irq;     /* the NES_IRQ_* sources holding the line */
    bool nmi_line;   /* the NMI line's level */
    bool nmi_edge;   /* a rising edge not yet handled */
    bool poll;       /* what the CPU would take if this cycle were an instruction's last (set by nes_tick) */
    bool take_int;   /* the poll of the last instruction's last cycle: an interrupt entry comes next */
    bool jammed;     /* a KIL opcode ran: only the reset button lets go */
} nes_cpu_t;

struct nes {
    cart_info_t info;
    nes_timing_t timing;
    uint8_t ram[NES_RAM_SIZE];
    uint8_t *prg_ram;      /* at $6000-$7FFF; NULL when the cartridge has none */
    uint32_t prg_ram_len;  /* 0, or a power of two of at least 8 KiB */
    uint8_t *chr_ram;      /* info.chr_ram_size bytes */
    uint32_t prg_map[4];   /* where the 8 KiB windows at $8000, $A000, $C000, $E000 start in info.prg */
    nes_cpu_t cpu;
    uint64_t cycles;       /* CPU cycles since power-on */
    uint64_t frame_end_x2; /* where the running frame ends, in half CPU cycles */
    uint8_t open_bus;      /* the last value on the CPU's data bus */
    uint8_t keys;          /* player 1's buttons in the order the controller sends them: A B Select Start Up Down Left Right */
    uint8_t pad_shift;     /* the controller's shift register (bit 0 next; 1s shift in) */
    bool pad_strobe;       /* bit 0 of the last $4016 write: the controller reloads while it is set */
    uint16_t frame[NES_WIDTH * NES_HEIGHT];
    void (*debug_hook)(nes_t *n, uint16_t addr, uint8_t v, bool write); /* tests: sees every bus access */
};

void nes_tick(nes_t *n); /* one CPU cycle: called before every bus access */
uint8_t nes_bus_read(nes_t *n, uint16_t addr);
void nes_bus_write(nes_t *n, uint16_t addr, uint8_t v);
uint8_t nes_bus_peek(const nes_t *n, uint16_t addr); /* no time passes, no side effects */

void nes_cpu_reset(nes_t *n); /* the reset sequence (power-on and the reset button): 7 cycles */
void nes_cpu_step(nes_t *n);
void nes_cpu_set_nmi(nes_t *n, int level);
void nes_cpu_set_irq(nes_t *n, int source_bit, int level); /* source_bit: one NES_IRQ_* */

nes_err_t nes_cart_load(nes_t *n, const uint8_t *rom, size_t size);
void nes_cart_free(nes_t *n);
void nes_cart_reset(nes_t *n);
uint8_t nes_cart_read(const nes_t *n, uint16_t addr, uint8_t open_bus); /* $4020-$FFFF; nothing there: open_bus */
void nes_cart_write(nes_t *n, uint16_t addr, uint8_t v);

#endif
