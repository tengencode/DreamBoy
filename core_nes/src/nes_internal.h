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

/* The 64 colours x 8 emphasis combinations as BGR555 (index: $2001 bits 5-7 << 6 | the colour); palette.c, written
 * by tools/gen_nes_palette.py. */
extern const uint16_t nes_palette[512];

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
    bool nmi_seen;   /* the level the CPU saw at its last look (once a cycle, in nes_tick) */
    bool nmi_edge;   /* a rising edge seen and not yet handled */
    bool poll;       /* what the CPU would take if this cycle were an instruction's last (set by nes_tick) */
    bool take_int;   /* the poll of the last instruction's last cycle: an interrupt entry comes next */
    bool jammed;     /* a KIL opcode ran: only the reset button lets go */
} nes_cpu_t;

enum { EVAL_Y, EVAL_COPY, EVAL_FULL, EVAL_FULL_COPY, EVAL_DONE }; /* the sprite evaluation's steps (ppu.c) */

/* The picture chip (NESdev wiki: "PPU registers", "PPU scrolling", "PPU frame timing", "NMI"). */
typedef struct {
    uint16_t v, t;        /* the current and the temporary VRAM address (15 bits) */
    uint8_t x;            /* fine X scroll */
    bool w;               /* the $2005 / $2006 write toggle */
    uint8_t ctrl, mask, status, oam_addr;
    uint8_t buffer;       /* the $2007 read buffer */
    uint8_t buffer_old;   /* the buffer before the last $2007 read's refill, and that read's CPU cycle: a read */
    uint64_t read_at;     /* on the next cycle still gets it (the refill lands later) */
    uint8_t latch;        /* the registers' open bus; each bit decays to 0 when not driven for about 600 ms */
    uint64_t latch_at[8]; /* the CPU cycle each bit was last driven */
    uint16_t line, dot;   /* the next dot */
    bool odd;             /* odd frame: the pre-render line skips its last dot when rendering is on (NTSC) */
    bool skip;            /* the skip, decided at the pre-render line's dot 338 */
    bool no_vbl;          /* $2002 was read just before the VBlank flag's dot: it is not set this frame */
    bool frame_ready;     /* line 240 reached: nes_run_frame stops at the next instruction boundary */
    uint64_t frames;      /* pictures finished */
    uint8_t nt, at, pt_lo, pt_hi; /* the background tile being fetched: its name, palette (2 bits), pattern bytes */
    uint16_t bg_lo, bg_hi; /* the background's pattern shift registers: high byte this tile, low byte the next */
    uint16_t at_lo, at_hi; /* its palette bits, spread to 8 per tile, shifted alongside */
    uint16_t bus;         /* the address on the chip's bus (the cartridge sees it: MMC3 counts A12 rises) */
    uint8_t oam2[32];     /* secondary OAM: the sprites the evaluation found for the next line */
    uint8_t oam2_i;       /* the next byte of secondary OAM the evaluation writes */
    uint8_t eval, copy;   /* the evaluation's step (EVAL_*) and the sprite bytes it has left to copy */
    uint8_t oam_bus;      /* the last byte read from OAM or secondary OAM: $2004 reads it while the chip renders */
    bool spr0_next;       /* the evaluation's first sprite was on the line: slot 0 is sprite 0 */
    uint8_t spr_count;    /* sprites in secondary OAM at the line's dot 257 (0 on the pre-render line) */
    uint8_t spr_pt;       /* a sprite's low pattern byte, until its high byte comes */
    uint8_t spr_line[256]; /* the next line's sprite pixels: 0 none, else the palette index ($11-$1F) | SPR_* */
    uint8_t oam[256];
    uint8_t palette[32];
    uint8_t ciram[0x1000]; /* 2 KiB in the console, 4 KiB with a four-screen cartridge */
} nes_ppu_t;

/* One sound channel (NESdev wiki: "APU Pulse", "APU Triangle", "APU Noise", "APU Envelope", "APU Sweep",
 * "APU Length Counter"): the pulses use all of it but the linear counter and the shift register, the triangle its
 * timer, length and linear counter, the noise its timer, length, envelope and shift register. */
typedef struct {
    uint16_t period;      /* the timer's reload: pulse and triangle 11 bits, the noise's table index */
    uint16_t timer;       /* CPU cycles to the next sequencer step */
    uint8_t step;         /* pulse 0-7 (counts down), triangle 0-31 */
    uint8_t duty;
    uint8_t len, len_pre; /* the length counter; its value before this cycle's half-frame clock */
    uint8_t len_new;      /* a length written in this cycle (0: none); it lands in the next one */
    bool on;              /* enabled by $4015 */
    bool halt;            /* the length counter halt (= the envelope's loop / the triangle's control flag) */
    bool halt_new;        /* as written: it lands in the next cycle */
    bool env_const, env_start;
    uint8_t env_vol, env_div, env_decay;
    uint8_t sweep;        /* $4001 / $4005 as written */
    uint8_t sweep_div;
    bool sweep_reload;
    uint8_t lin, lin_load;
    bool lin_reload;
    uint16_t lfsr;        /* the noise's 15-bit shift register */
    bool noise_mode;      /* $400E bit 7: the short sequence */
} nes_apu_ch_t;

#define NES_AUDIO_FRAMES 2048 /* stereo samples kept for nes_audio_read: about 3.75 frames */

typedef struct {
    nes_apu_ch_t ch[4];   /* pulse 1, pulse 2, triangle, noise */
    uint8_t dmc[4];       /* $4010-$4013 as written */
    uint16_t dmc_timer;   /* CPU cycles to the output unit's next clock */
    uint8_t dmc_level;    /* the 7-bit output */
    uint8_t dmc_shift, dmc_bits; /* the output unit's shift register and the bits left in it (8 per byte) */
    bool dmc_silent;      /* this byte's 8 clocks leave the level alone (the buffer was empty when it began) */
    uint8_t dmc_buf;      /* the sample buffer */
    bool dmc_full;
    uint16_t dmc_addr, dmc_left; /* the memory reader: the next address and the bytes left */
    bool dmc_dma;         /* a fetch is waiting for the bus: the CPU halts at its first read from dmc_halt_at on */
    uint64_t dmc_halt_at; /* a CPU cycle number (n->cycles once that cycle has ticked) */
    uint8_t fc_value;     /* the last $4017 write */
    uint8_t fc_delay;     /* CPU cycles until that write resets the frame counter (0: none waiting) */
    uint16_t fc;          /* CPU cycles since the frame counter was last reset */
    bool half_now;        /* a half-frame clock happened in this cycle (a length reload then is lost) */
    float hp90_in, hp90, hp440_in, hp440, lp; /* the output filters' state */
    float k90, k440, k14k; /* their coefficients at the CPU rate */
    float box;            /* the filtered output added up since the last sample */
    uint32_t box_n, box_acc; /* cycles in it; 32,768 added per cycle, a sample when it reaches the CPU clock */
    int16_t buf[NES_AUDIO_FRAMES * 2];
    uint32_t read, count;
} nes_apu_t;

/* The cartridge chip's registers as written (mappers.c); nes_mapper_update rebuilds the banks from them. */
typedef struct {
    uint8_t reg[4]; /* MMC1: control, CHR 0, CHR 1, PRG; NINA-001: $7FFD-$7FFF; 71: PRG, mirroring;
                     * MMC3: $8000, $A000, $A001; others: reg[0] */
    uint8_t shift, shift_n; /* MMC1's serial port: the bits so far (bit 0 first) and how many */
    uint64_t last_write;  /* MMC1: the CPU cycle of the last write to $8000-$FFFF */
    uint8_t bank[8];      /* MMC3: R0-R7 */
    uint8_t latch, counter; /* MMC3's line counter: $C000 and the count */
    bool reload, irq_on;  /* $C001 asked for a reload at the next clock; $E001 / $E000 */
    bool a12;             /* PPU A12 as last seen */
    uint64_t a12_low_at;  /* the CPU cycle A12 last went low */
} nes_mapper_t;

#define NES_MAX_CHEATS 256

/* One cheat code (cheats.c): at $8000-$FFFF a read patch, below a byte written at the end of every frame. */
typedef struct {
    uint16_t addr;
    uint8_t value, compare;
    bool has_compare;
} nes_code_t;

struct nes {
    cart_info_t info;
    nes_timing_t timing;
    uint8_t ram[NES_RAM_SIZE];
    uint8_t *prg_ram;      /* at $6000-$7FFF; NULL when the cartridge has none */
    uint32_t prg_ram_len;  /* 0, or a power of two of at least 8 KiB */
    uint8_t *chr_ram;      /* info.chr_ram_size bytes */
    uint32_t prg_map[4];   /* where the 8 KiB windows at $8000, $A000, $C000, $E000 start in info.prg */
    uint32_t chr_map[8];   /* where the 1 KiB windows of the picture chip's $0000-$1FFF start in CHR-ROM / RAM */
    mirror_t mirroring;    /* the nametables' mirroring now (a cartridge chip may change it) */
    uint32_t ram_map;      /* where the 8 KiB window at $6000 starts in prg_ram */
    bool ram_on;           /* PRG-RAM answers at $6000-$7FFF (MMC1 can switch it off: open bus) */
    bool ram_ro;           /* PRG-RAM write-protected (MMC3's $A001 bit 6) */
    nes_mapper_t mapper;
    nes_timing_t run_timing; /* the TV system the machine was powered on with (nes_timing applies at the next reset) */
    nes_cpu_t cpu;
    nes_ppu_t ppu;
    nes_apu_t apu;
    float mix_pulse[31], mix_tnd[203]; /* the non-linear mixer's tables, built by nes_create */
    uint64_t cycles;      /* CPU cycles since power-on */
    bool dma_pending;      /* $4014 was written: the sprite DMA runs after this instruction */
    uint8_t dma_page;
    uint8_t open_bus;      /* the last value on the CPU's data bus */
    uint8_t keys;          /* player 1's buttons in the order the controller sends them: A B Select Start Up Down Left Right */
    uint8_t pad_shift;     /* the controller's shift register (bit 0 next; 1s shift in) */
    bool pad_strobe;       /* bit 0 of the last $4016 write: the controller reloads while it is set */
    uint16_t frame[NES_WIDTH * NES_HEIGHT]; /* the picture: NES lines 8-231, BGR555 */
    /* In no save state: */
    bool save_dirty;            /* the game wrote its PRG-RAM since nes_save_dirty last asked */
    struct rewind_ring *rewind; /* rewind history (core_common), NULL while off */
    size_t rewind_budget;       /* as last configured: a new ROM changes the state's size */
    int rewind_interval;
    float apu_mix;              /* nes_apu_mix() as last worked out (apu.c: the mixer only looks again when */
    bool apu_dirty;             /* something it reads may have changed, or a written length or halt flag lands) */
    uint16_t apu_fc_next;       /* the frame counter's next step after apu.fc (0: work it out again) */
    uint32_t apu_quiet;         /* cycles ahead in which only the counters count (no step, timer or change due) */
    uint32_t apu_lag;           /* quiet cycles not yet taken off the counters (nes_apu_sync) */
    uint8_t apu_inert;          /* channels (bits 0-3) left out of apu_quiet: their output cannot change in it, so
                                 * nes_apu_sync advances their timers in closed form */
    /* The lazy chips (nes.c): a CPU cycle only counts; the picture and sound chips catch up before the CPU touches
     * their registers or a cartridge register, at the end of a frame, and at sync_at, the first cycle in which
     * something the CPU sees without a register access may change (nes_tick_slow runs it as one whole cycle). */
    uint64_t sync_at;           /* 0: the next cycle */
    uint64_t ppu_at, apu_at;    /* the CPU cycles the picture and the sound chip have run through */
    uint64_t ppu_clock;         /* the picture dot last run, counted from power-on (its cycle: nes_cycle_of_dot) */
    bool lockstep;              /* tests: run both chips every cycle (what the lazy machine must equal) */
    uint16_t ppu_rgb[32];       /* each palette entry as drawn now (greyscale, emphasis): ppu.c's whole tiles */
    bool ppu_rgb_stale;         /* the palette or $2001 changed since ppu_rgb was made */
    nes_code_t cheats[NES_MAX_CHEATS]; /* the switched-on codes (the frontend's: a new ROM drops them) */
    size_t ncheats;
    void (*debug_hook)(nes_t *n, uint16_t addr, uint8_t v, bool write); /* tests: sees every bus access */
};

void nes_tick(nes_t *n); /* one whole CPU cycle, everything caught up (tests; the CPU uses nes_tick_fast) */
uint8_t nes_bus_read(nes_t *n, uint16_t addr);           /* a CPU access with everything caught up (tests) */
void nes_bus_write(nes_t *n, uint16_t addr, uint8_t v);
uint8_t nes_cpu_read(nes_t *n, uint16_t addr);           /* the CPU's own accesses: the chips catch up lazily */
void nes_cpu_write(nes_t *n, uint16_t addr, uint8_t v);
void nes_tick_slow(nes_t *n);
void nes_sync(nes_t *n);       /* both chips caught up to n->cycles */
void nes_sync_enter(nes_t *n); /* a public call starts: everything is caught up, the next cycle finds sync_at */
uint64_t nes_dots_through(const nes_t *n, uint64_t cycle); /* picture dots in CPU cycles 1..cycle */
uint64_t nes_cycle_of_dot(const nes_t *n, uint64_t dot);   /* the CPU cycle whose dots include dot (1-based) */

/* One CPU cycle before its bus access. Until sync_at it only counts and does the CPU's look at the NMI line and its
 * interrupt poll: the line and the IRQ sources change only at register accesses or in sync_at's cycles. */
static inline void nes_tick_fast(nes_t *n) {
    nes_cpu_t *c = &n->cpu;
    if (++n->cycles >= n->sync_at) {
        nes_tick_slow(n);
        return;
    }
    if (c->nmi_line && !c->nmi_seen) c->nmi_edge = true;
    c->nmi_seen = c->nmi_line;
    c->poll = c->nmi_edge || (c->irq && !(c->p & NES_FLAG_I));
}
uint8_t nes_bus_peek(const nes_t *n, uint16_t addr); /* no time passes, no side effects */

void nes_cpu_reset(nes_t *n); /* the reset sequence (power-on and the reset button): 7 cycles */
void nes_cpu_step(nes_t *n);
void nes_cpu_set_nmi(nes_t *n, int level);
void nes_cpu_set_irq(nes_t *n, int source_bit, int level); /* source_bit: one NES_IRQ_* */

void nes_ppu_reset(nes_t *n, bool power); /* power-on: all zero; the reset button: the registers the wiki lists */
void nes_ppu_dot(nes_t *n);                /* one dot (the next ppu_clock); nes_tick runs 3 a CPU cycle */
void nes_ppu_run_to(nes_t *n, uint64_t cycle); /* the picture chip caught up through that CPU cycle */
uint8_t nes_ppu_read(nes_t *n, uint16_t addr);  /* $2000-$3FFF, mirrored every 8 */
void nes_ppu_write(nes_t *n, uint16_t addr, uint8_t v);
uint8_t nes_ppu_peek(const nes_t *n, uint16_t addr); /* the picture chip's own space, no side effects */

void nes_apu_init(nes_t *n);              /* nes_create: the mixer's tables */
void nes_apu_reset(nes_t *n, bool power); /* power-on: all quiet; the reset button: silenced; both restart $4017 */
void nes_apu_cycle(nes_t *n);             /* one CPU cycle; nes_tick calls it */
void nes_apu_run_to(nes_t *n, uint64_t cycle); /* the sound chip caught up through that CPU cycle */
uint64_t nes_apu_horizon(const nes_t *n);      /* its next cycle the CPU could see (after apu_at) */
void nes_apu_settle(nes_t *n);                 /* the quiet cycles taken off the counters (a public call ends) */
uint8_t nes_apu_read(nes_t *n);           /* $4015 */
void nes_apu_write(nes_t *n, uint16_t addr, uint8_t v); /* $4000-$4013, $4015, $4017 */
void nes_apu_quarter(nes_t *n);           /* the frame counter's clocks: envelopes and the linear counter */
void nes_apu_half(nes_t *n);              /* length counters and sweeps */
uint8_t nes_apu_level(const nes_t *n, int ch); /* a channel's output now, 0-15 */
float nes_apu_mix(const nes_t *n);           /* the mixer's output now, 0-1 */
float nes_apu_filter(nes_apu_t *a, float x);   /* the output filters, one CPU cycle */
bool nes_apu_values_ok(const nes_t *n, const nes_apu_t *a); /* a save state's sound chip: safe to run */
void nes_apu_dmc_fill(nes_t *n, uint8_t v);    /* the DMA's fetch of the sample byte at apu.dmc_addr */
void nes_apu_changed(nes_t *n);                /* the sound chip was set from outside (a state load): look again */
void nes_apu_sync(const nes_t *n, nes_apu_t *a); /* a's counters (a: n's sound chip or a copy) as they are now */

nes_err_t nes_cart_load(nes_t *n, const uint8_t *rom, size_t size);
void nes_cart_free(nes_t *n);
uint8_t nes_cart_read(const nes_t *n, uint16_t addr, uint8_t open_bus); /* $4020-$FFFF; nothing there: open_bus */
void nes_cart_write(nes_t *n, uint16_t addr, uint8_t v);
uint8_t nes_cart_chr_read(const nes_t *n, uint16_t addr); /* the picture chip's $0000-$1FFF */
void nes_cart_chr_write(nes_t *n, uint16_t addr, uint8_t v); /* CHR-RAM only */

void nes_mapper_reset(nes_t *n);  /* power-on registers, then nes_mapper_update */
void nes_mapper_update(nes_t *n); /* banks, PRG-RAM window, mirroring from the registers (also after a state load) */
void nes_mapper_write(nes_t *n, uint16_t addr, uint8_t v); /* CPU writes to $4020-$FFFF */
void nes_mapper_ppu_addr(nes_t *n, uint16_t addr, uint64_t cycle); /* an address on the picture chip's bus in that
                                                                     * CPU cycle (MMC3 watches A12) */
bool nes_mmc6(const nes_t *n);                      /* mapper 4, NES 2.0 submapper 1: the MMC6's own RAM */
uint8_t nes_mmc6_read(const nes_t *n, uint16_t addr, uint8_t open_bus); /* $6000-$7FFF */
void nes_mmc6_write(nes_t *n, uint16_t addr, uint8_t v);

void nes_rewind_after_frame(nes_t *n); /* state.c: after every frame, a snapshot when one is due */

uint8_t nes_cheat_read(const nes_t *n, uint16_t addr, uint8_t v); /* a CPU read of $8000-$FFFF that got v */
void nes_cheats_run(nes_t *n); /* the end of a frame: the raw codes' RAM writes */

#endif
