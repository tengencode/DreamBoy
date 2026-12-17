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

enum { SMS_FLAG_C = 0x01, SMS_FLAG_N = 0x02, SMS_FLAG_PV = 0x04, SMS_FLAG_X = 0x08, SMS_FLAG_H = 0x10,
       SMS_FLAG_Y = 0x20, SMS_FLAG_Z = 0x40, SMS_FLAG_S = 0x80 };

/* The Z80 ("The Undocumented Z80 Documented", Sean Young). WZ is the hidden MEMPTR register that BIT n,(HL) shows. */
typedef struct {
    uint16_t af, bc, de, hl, ix, iy, sp, pc, wz;
    uint16_t af2, bc2, de2, hl2;
    uint8_t i, r; /* R: bit 7 as last written, the low 7 bits count opcode fetches */
    uint8_t im;
    bool iff1, iff2;
    bool halted;
    bool ei_delay; /* the last instruction was EI: no maskable interrupt before the next one ends */
    bool prefixed; /* the last step was a DD / FD prefix followed by another: no interrupt before the next step */
    bool irq;      /* the /INT line's level (the VDP holds it) */
    bool nmi;      /* an NMI edge not yet taken */
} sms_z80_t;

/* The cartridge type and its registers (bus.c). */
typedef struct {
    int type;        /* SMS_MAPPER_*: Sega until a Codemasters header or a write says otherwise */
    bool decided;    /* the type can no longer change */
    uint8_t ctrl;    /* the Sega mapper's $FFFC */
    uint8_t bank[3]; /* the three 16 KiB slots' banks */
} sms_mapper_t;

#define SMS_CART_RAM 0x8000u

/* The sound chip (psg.c), the SN76489: run up to the CPU's cycle at `at` (in steps of 16 cycles, one chip clock). */
typedef struct {
    uint16_t period[3]; /* the tone channels' 10-bit periods */
    uint16_t count[4];  /* each channel's counter */
    uint16_t lfsr;      /* the noise shift register */
    uint8_t vol[4];     /* 0 loudest, 15 off */
    uint8_t out[4];     /* each channel's level, 0 or 1 */
    uint8_t noise;      /* the noise register: bit 2 white, bits 0-1 the rate */
    uint8_t latch;      /* the latched register: channel << 1 | volume */
    uint8_t toggle;     /* the noise counter's flip-flop: the register shifts as it goes 0 -> 1 */
    uint8_t reserved;
    uint32_t acc;       /* the 32,768 Hz sample clock against the CPU clock */
    int32_t sum_l, sum_r; /* the box average of the sample being made */
    uint32_t n;
    int32_t hp_x[2], hp_y[2]; /* the output's DC block, left and right: the last input, the output x 256 */
    uint64_t at;        /* the CPU cycle the chip has run to */
} sms_psg_t;

#define SMS_AUDIO_BUF 2048 /* stereo frames kept for sms_audio_read */
typedef struct {
    int16_t buf[SMS_AUDIO_BUF * 2]; /* the sound not yet read, oldest at head */
    uint32_t head, count;
} sms_audio_t;

/* One cheat code (cheats.c): a frame-end write (Pro Action Replay, raw at $C000 and up) or a read patch. */
typedef struct {
    uint16_t addr;
    uint8_t value, compare;
    bool has_compare;
    bool write;
} sms_code_t;
#define SMS_MAX_CHEATS 256

/* The picture chip (vdp.c). */
typedef struct {
    uint8_t vram[0x4000];
    uint8_t cram[64]; /* Master System 32 bytes of 6-bit colours; Game Gear 64 (32 12-bit colours, low byte first) */
    uint8_t reg[16];
    uint16_t addr;    /* 14 bits */
    uint8_t code;     /* the control port's top 2 bits: 0 VRAM read, 1 VRAM write, 2 register, 3 CRAM */
    uint8_t buffer;   /* the read buffer */
    uint8_t cram_latch;
    uint8_t status;   /* bit 7 frame, 6 sprite overflow / fifth sprite, 5 collision; TMS9918 bits 0-4 its number */
    uint8_t counter;  /* the line counter */
    uint8_t hcount;   /* the latched H counter */
    uint8_t vscroll;  /* register 9 as the frame's active picture began (it holds for the frame) */
    bool latch;       /* the first control byte came */
    bool line_pending;
    bool frame_ready; /* the frame's shown lines are done: sms_run_frame stops at the next instruction boundary */
    uint8_t prio[256]; /* the line last drawn: 1 where a priority tile's pixel is not colour 0 (sprites behind) */
    uint16_t line;    /* the line now, 0 to 261 / 312 */
    uint64_t line_start; /* the CPU cycle the line began at */
    uint64_t frames;
} sms_vdp_t;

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
    uint8_t cart_ram[SMS_CART_RAM]; /* the cartridge's RAM (saved); the SG-1000's 8 KiB of work RAM at $8000 */
    uint32_t save_used;             /* one past the highest cartridge RAM byte written since the game loaded */
    bool save_dirty;
    sms_mapper_t mapper;
    uint8_t *page[6];  /* $0000-$BFFF in 8 KiB pages */
    uint8_t page_ram;  /* bit n: page n is cartridge RAM (writes land) */
    uint8_t pad;       /* player 1 as $DC's bits: up, down, left, right, 1, 2 (1 = pressed) */
    bool start;        /* Start / Pause held */
    uint8_t io_ctrl;   /* $3F: the TR / TH lines' directions and levels */
    uint8_t gg_stereo; /* the Game Gear's $06 */
    sms_region_t run_region;
    uint16_t frame[256 * 192]; /* the shown picture, sms_width x sms_height (drawn from 20a Task 7 on) */
    sms_z80_t z80;
    sms_vdp_t vdp;
    sms_psg_t psg;
    sms_audio_t audio; /* the sound not yet read (part of a state, as in the other cores: a rewind reads it next) */
    uint64_t cycles;    /* T-states since power-on; during a port access, the access's own T-state */
    sms_tv_t run_tv;    /* the TV system the machine was powered on with */
    struct rewind_ring *rewind; /* NULL: rewind off */
    size_t rewind_budget;       /* as configured: the ring is made again when a game loads */
    int rewind_interval;
    sms_code_t cheats[SMS_MAX_CHEATS]; /* the frontend's: never in a state */
    size_t ncheats, npatches;          /* npatches: the read patches among them */
};

sms_err_t sms_cart_load(sms_t *s, const uint8_t *rom, size_t size);
void sms_cart_free(sms_t *s);

/* z80.c */
void sms_z80_reset(sms_t *s);
int sms_z80_step(sms_t *s);              /* one instruction or interrupt entry; returns its T-states */
void sms_z80_irq(sms_t *s, int level);   /* the /INT line, level-triggered */
void sms_z80_nmi(sms_t *s);              /* an NMI edge */

/* vdp.c. sms_sync catches the picture chip up to s->cycles (before every port access and at each line's end). */
void sms_vdp_reset(sms_t *s);
void sms_sync(sms_t *s);
void sms_vdp_line_end(sms_t *s);
int sms_vdp_height(const sms_t *s);
uint8_t sms_vdp_in(sms_t *s, uint8_t port);         /* $40-$BF: the counters, data, status */
void sms_vdp_out(sms_t *s, uint8_t port, uint8_t v); /* $80-$BF: data, control */
void sms_vdp_latch_h(sms_t *s);                      /* a TH line went 0 -> 1: the H counter is latched */
void sms_vdp_draw_line(sms_t *s, int line);          /* vdp_draw.c: one line into the shown picture */

/* palette.c (written by tools/gen_sms_palette.py): the legacy modes' colours, BGR555 - the SG-1000's TMS9918 and a
 * Master System's. */
extern const uint16_t sms_tms_palette[16];
extern const uint16_t sms_legacy_palette[16];

/* cheats.c */
uint8_t sms_cheat_read(const sms_t *s, uint16_t addr, uint8_t v); /* a read below $C000 through the patches */
void sms_cheats_run(sms_t *s);                                      /* the frame-end writes */

/* state.c */
void sms_rewind_after_frame(sms_t *s);

/* psg.c */
extern const int16_t sms_psg_volume[16]; /* each volume step's level: 2 dB a step, 15 off */
void sms_psg_reset(sms_t *s);
void sms_psg_write(sms_t *s, uint8_t v); /* a byte to $40-$7F */
void sms_psg_run(sms_t *s);              /* catch the chip up to s->cycles */
void sms_psg_shift(sms_t *s);            /* one step of the noise shift register */

/* bus.c: the CPU's memory and ports, the cartridge types. A port access happens at s->cycles (the CPU sets it to the access's T-state). */
void sms_mapper_reset(sms_t *s);
void sms_map(sms_t *s);
uint8_t sms_mem_read(sms_t *s, uint16_t addr);
void sms_mem_write(sms_t *s, uint16_t addr, uint8_t v);
uint8_t sms_mem_peek(const sms_t *s, uint16_t addr);
uint8_t sms_port_in(sms_t *s, uint8_t port);
void sms_port_out(sms_t *s, uint8_t port, uint8_t v);

#endif
