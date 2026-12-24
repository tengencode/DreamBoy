#ifndef SNES_INTERNAL_H
#define SNES_INTERNAL_H

#include "snes.h"
#include "snes_debug.h"
#include "spc700_regs.h"

/* Every name seen outside its file starts with snes_: all the cores are linked into one program. */

/* One 8 KiB page of the CPU's 24-bit address space (bus.c): memory (p non-NULL: byte = p[addr & mask]), the
 * system area's registers, or nothing (open bus). */
/* SRAM: the cartridge's (the save); DSP1: the DSP-1's data and status registers; CHEAT: a page holding a cheat's
 * read patch (the page itself is in cheat_page); GSU: a Super FX ROM or RAM page the GSU owns now (the CPU reads the
 * fixed vector bytes or open bus); SA1: BW-RAM seen from the CPU (the SA-1 catches up first). Everything from RAM on
 * is plain memory; the numbers are internal (pages are built again after every load, never stored). */
enum { SNES_PG_OPEN, SNES_PG_IO, SNES_PG_DSP1, SNES_PG_CHEAT, SNES_PG_GSU, SNES_PG_SA1, SNES_PG_ROM, SNES_PG_RAM,
       SNES_PG_SRAM };

/* s->coproc: the cartridge's processor that runs beside the CPU (0: none, or the DSP-1, which runs on access). */
enum { SNES_COPROC_GSU = 1, SNES_COPROC_SA1 = 2 };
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
    uint64_t vblank_frame; /* the frames count when VBlank last began (a frame without one still ends at V = 0) */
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
    uint64_t dma_end;     /* the clock the last DMA ended at */
    uint64_t dma_cyc;     /* the CPU cycle of the $420B write that started it */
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

/* The picture chip's registers and memories (ppu.c). Cleared at power-on. */
typedef struct {
    uint8_t vram[0x10000]; /* 32 K words, low byte first */
    uint8_t cgram[512];    /* 256 colours, BGR555, low byte first */
    uint8_t oam[544];      /* 128 entries of 4 bytes, then the 32-byte high table */
    uint8_t inidisp, obsel, bgmode, mosaic, bgsc[4], bgnba[2], vmain, m7sel;
    uint8_t w12sel, w34sel, wobjsel, wh[4], wbglog, wobjlog, tm, ts, tmw, tsw, cgwsel, cgadsub, setini;
    uint8_t coldata[3];    /* the fixed colour: R, G, B (5 bits each) */
    uint16_t hofs[4], vofs[4]; /* as written: bits 0-9 count (bits 8-10 of hofs feed the next write) */
    uint8_t ofs_latch;     /* the scroll registers' shared byte */
    uint16_t m7[6];        /* M7A, M7B, M7C, M7D, M7X, M7Y as written */
    uint16_t m7hofs, m7vofs;
    uint8_t m7_latch;      /* mode 7's shared byte */
    uint16_t vaddr, vbuf;  /* VMADD; the VRAM read buffer */
    uint16_t oam_addr;     /* the byte address, 10 bits */
    uint16_t oam_reload;   /* OAMADD as a byte address */
    uint8_t oam_latch;
    bool oam_prio;         /* OAMADD bit 15: the first sprite rotates */
    uint8_t cg_addr, cg_latch;
    bool cg_high;          /* the next CGRAM byte is a word's high byte */
    int32_t mpy;           /* M7A x the high byte of M7B */
    bool hct_high, vct_high; /* $213C / $213D's byte flip-flops */
    bool range_over, time_over; /* STAT77's sprite flags (Task 11) */
    uint8_t mdr1, mdr2;    /* each chip's open bus: the last byte it put on the bus */
    int mos_start;         /* the line the mosaic's vertical count starts at (1, or the line after a MOSAIC write) */
    uint64_t tile_rows;    /* tile rows decoded (counted in the debug build: hidden layers must cost nothing) */
} snes_ppu_t;

/* One DMA / HDMA channel's registers, $43x0-$43xB (dma.c). */
typedef struct {
    uint8_t dmap, bbad, a1b, dasb, ntrl, unused;
    uint16_t a1t;     /* the A-bus address (DMA) or the table's start (HDMA) */
    uint16_t das;     /* DMA's byte count (0 = 65,536) or HDMA's indirect address */
    uint16_t a2a;     /* HDMA's table address now */
    bool do_transfer; /* HDMA: this line transfers */
    bool hdma_on;     /* HDMA: set up this frame and not ended */
} snes_dma_ch_t;

typedef struct {
    snes_dma_ch_t ch[8];
    uint8_t hdmaen;   /* $420C */
    uint8_t active;   /* the DMA channels still to run, lowest first */
    bool begun;       /* the DMA's start-up time has been taken */
    bool ch_begun;    /* the current channel's overhead has been taken */
    uint32_t pos;     /* bytes the current channel has moved (its place in the B-bus pattern) */
    uint64_t start_cyc; /* the CPU cycle of the $420B write */
} snes_dma_t;

/* The sound processor's CPU side (apu.c): the SMP, its RAM, timers and ports. Cleared at power-on. */
typedef struct {
    uint8_t aram[0x10000];  /* sound RAM */
    spc700_regs_t r;
    uint8_t in[4], out[4];  /* in: the CPU's writes to $2140-$2143 (the SMP reads $F4-$F7); out: the SMP's */
    uint8_t control, test, dsp_addr; /* $F1, $F0, $F2 */
    uint8_t target[3], stage[3], counter[3]; /* $FA-$FC; each timer's stage; $FD-$FF (4 bits) */
    uint64_t cycles;        /* SMP cycles since power-on: the timers' dividers count them */
    uint64_t last;          /* the master clock the SMP has been caught up to */
    int64_t acc;            /* master clocks x 1,024,000 not yet run, less SMP cycles x the master rate (< 0: debt) */
} snes_apu_t;

/* One S-DSP voice (dsp.c). */
typedef struct {
    uint16_t brr;       /* the BRR block being decoded */
    uint16_t cnt;       /* the pitch counter's fraction of a sample (12 bits; bits 4-11 index the interpolation) */
    uint16_t env;       /* the envelope, 0-7FFh */
    uint8_t nib, hdr;   /* the block's next nibble (0-16) and its header */
    uint8_t mode;       /* attack, decay, sustain, release */
    uint8_t kon_delay;  /* the empty samples left after a key-on */
    int16_t hist[4];    /* the last decoded samples, 15 bits, oldest first */
    int16_t out;        /* the last output (OUTX x 128; pitch modulation's source) */
} snes_voice_t;

/* The S-DSP (dsp.c) and the converter to 32,768 Hz (resample.c). Cleared at power-on. */
typedef struct {
    uint8_t reg[128];
    snes_voice_t v[8];
    uint8_t kon_new;    /* KON bits written since the last poll */
    uint8_t echo_slot;  /* the newest of echo_hist */
    uint16_t counter;   /* the envelope / noise rate counter, $77FF down to 0 */
    uint16_t noise;     /* the 15-bit noise level */
    uint16_t echo_pos, echo_len; /* the echo buffer's offset and its length (latched at offset 0) */
    int16_t echo_hist[8][2];     /* the echo buffer's last 8 stereo samples, for the FIR filter */
    uint32_t sample;    /* samples made since power-on (KON / KOFF are polled on the even ones) */
    uint64_t done;      /* the SMP cycle the DSP has been run to (a sample every 32) */
    int16_t rs_hist[4][2]; /* the converter's last four input samples, oldest first */
    uint8_t rs_phase;   /* the converter's next output, in 128ths of an input sample */
} snes_dsp_t;

/* The DSP-1 (dsp1.c): the command being taken or answered, the attitudes, and the view 02h set. Cleared at power-on.
 * No bools: a state's chunk is checked by snes_dsp1_state_ok. */
typedef struct {
    uint8_t cmd, phase;        /* the command; waiting for a command, taking its inputs, or giving its outputs */
    uint8_t in_n, reserved;    /* input bytes taken */
    uint16_t out_pos, out_len; /* output bytes read; their count (1Fh: 2,048 zeros, not in out[]) */
    uint8_t in[14], out[8];
    int16_t raster_vs;         /* 0Ah: the line the outputs are for */
    int16_t mat[3][9];         /* attitudes A, B, C */
    int16_t sa, ca, sz, cz;    /* 02h: sin / cos of the azimuth and of the zenith as given */
    int16_t szc, czc;          /* the zenith held at the limit: its sine, and its cosine as the raster uses it */
    int16_t n[3], e[3], g[3];  /* the view's normal (towards the eye), the eye, the screen's centre */
    int16_t les;               /* the screen's distance from the eye */
} snes_dsp1_t;

/* The Super FX (gsu.c). Cleared at power-on. No bools: a state's chunk is checked by snes_gsu_state_ok. */
typedef struct {
    snes_gsu_regs_t r;
    uint64_t clock;      /* the master clock it has run to */
    uint64_t irq_at;     /* the clock of the last STOP: when its IRQ line rose */
    uint64_t cycles;     /* GSU cycles run since power-on */
    uint8_t pipe;        /* the pipeline: the opcode byte fetched behind the last instruction, at R15 - 1 */
    uint8_t latch;       /* the low byte of a register write */
    uint8_t sreg, dreg;  /* FROM / TO / WITH's registers */
    uint8_t rom_buf;     /* the ROM buffer: the byte at ROMBR:R14, read when R14 last changed */
    uint16_t ram_addr;   /* the last RAM address a load or store used (SBK writes there) */
    uint64_t rom_ready;  /* the clock the ROM buffer is filled at */
    uint64_t ram_ready;  /* the clock the RAM buffer's store is over at */
    uint16_t cache_valid[32]; /* the code cache's 32 lines: a bit for each of a line's 16 bytes that is loaded */
    uint8_t cache[512];  /* the code cache: the byte of GSU address A is at A & $1FF */
    uint8_t px[8];       /* the pixel cache: one row of 8 colours */
    uint8_t px_flags;    /* the ones plotted, bit 7 the left pixel */
    uint8_t px_x, px_y;  /* the row's place: X & $F8 and Y */
} snes_gsu_t;

/* The SA-1 (sa1.c, sa1_io.c). Cleared at power-on. No bools but the 65816's: a state's chunk is checked by
 * snes_sa1_state_ok. Register names are fullsnes's ("SNES Cart SA-1 I/O Map"). */
typedef struct {
    w65816_regs_t cpu;
    uint8_t mdr;         /* the last byte on its bus: what an address with nothing behind it reads */
    uint8_t ccnt;        /* $2200 as the CPU wrote it: bits 0-3 the message, 5 reset, 6 wait */
    uint8_t scnt;        /* $2209 as the SA-1 wrote it: bits 0-3 the message, 4 / 6 the CPU's NMI / IRQ vector */
    uint8_t cie;         /* $220A: the SA-1's interrupt enables (4 NMI, 5 DMA, 6 timer, 7 IRQ) */
    uint8_t cfr;         /* $2301 bits 4-7: the SA-1's interrupt flags */
    uint8_t nmi_line;    /* cfr AND cie bit 4 as it last was: an NMI is its rise */
    uint8_t mmc[4];      /* $2220-$2223 CXB DXB EXB FXB */
    uint8_t bmaps, bmap; /* $2224, $2225: the 8 KiB BW-RAM block at $6000 for the CPU and for the SA-1 */
    uint8_t sie, sfr;    /* $2201: the CPU's enables; $2300 bits 5 and 7: its flags (character conversion, IRQ) */
    uint8_t cpu_line;    /* sfr AND sie as it last was: the IRQ line to the CPU */
    uint8_t tmc;         /* $2210: bit 0 H, bit 1 V, bit 7 linear */
    uint8_t sbwe, cbwe, bwpa; /* $2226-$2228: BW-RAM write enables by side, and the protected area's size */
    uint8_t siwp, ciwp;  /* $2229, $222A: I-RAM write enables by side, a bit a 256-byte block */
    uint8_t bbf;         /* $223F: bit 7 the bitmap view's depth (0: 4 bits, 1: 2 bits a pixel) */
    uint8_t mcnt, of;    /* $2250: the maths mode (0 multiply, 1 divide, 2 and 3 sum); $230B bit 7: the sum overflowed */
    uint8_t vbd;         /* $2258: the bit reader's length (bits 0-3, 0 = 16) and bit 7, auto-increment */
    uint8_t dcnt, cdma;  /* $2230, $2231: the DMA's and the character conversion's control */
    uint8_t cc1;         /* 1 while conversion type 1 is on: the CPU reads BW-RAM as tiles */
    uint8_t cc2_row;     /* conversion type 2: the next row of the two-character buffer, 0-15 */
    uint8_t brf[16];     /* $2240-$224F: two rows of 8 pixels for conversion type 2 */
    uint16_t crv, cnv, civ; /* $2203-$2208: the SA-1's reset, NMI and IRQ vectors */
    uint16_t snv, siv;   /* $220C-$220F: the CPU's NMI and IRQ vectors when SCNT says so */
    uint16_t hcnt, vcnt; /* $2212-$2215: the timer's targets, 9 bits */
    uint16_t lat_h, lat_v; /* HCR / VCR as a read of $2302 latched them */
    uint16_t ma, mb;     /* $2251-$2254: the maths unit's operands */
    uint16_t dtc;        /* $2238-$2239: the DMA's byte count */
    uint32_t sda, dda;   /* $2232-$2237: the DMA's source and destination, 24 bits */
    uint32_t tm_period;  /* master clocks between two timer IRQs */
    uint32_t vda;        /* $2259-$225B as written */
    uint32_t vpos;       /* the bit reader's place: a bit number of the SA-1's address space (27 bits) */
    uint64_t mr;         /* $2306-$230A: the maths result, 40 bits */
    uint64_t clock;      /* the master clock it has run to */
    uint64_t irq_at;     /* the clock its IRQ line to the CPU rose */
    uint64_t tm_base;    /* the clock the timer counted 0 at (CTR) */
    uint64_t tm_next;    /* the clock of the timer's next IRQ, always after `clock` (UINT64_MAX: none) */
    uint8_t iram[0x800]; /* I-RAM */
} snes_sa1_t;

/* One cheat code (cheats.c). */
#define SNES_MAX_CHEATS 256
typedef struct {
    uint32_t addr;       /* the 24-bit bus address */
    uint8_t value, compare;
    bool has_compare;
    bool write;          /* a write each frame (WRAM, or the Super FX's RAM); else a read patch */
    bool genie;          /* a Game Genie code: always a read patch */
    const uint8_t *ptr;  /* a read patch's byte in memory (set when the map is built); NULL: not memory, by address */
} snes_code_t;

#define SNES_AUDIO_BUF 2048 /* stereo frames kept for snes_audio_read */
typedef struct {
    int16_t buf[SNES_AUDIO_BUF * 2]; /* the sound not yet read, oldest at head */
    uint32_t head, count;
} snes_audio_t;

struct snes {
    uint8_t *rom;       /* the file without a copier header, mirrored up to a power of two (rom_mask + 1 bytes) */
    uint32_t rom_size;  /* the file's bytes without a copier header */
    uint32_t rom_mask;
    uint8_t *sram;      /* cartridge RAM, sram_mask + 1 bytes; NULL when the cartridge has none */
    uint32_t sram_mask;
    uint32_t crc32;
    snes_cart_info_t cart;
    uint8_t coproc;     /* SNES_COPROC_GSU / _SA1, or 0: every chip hook is `if (s->coproc)` */
    uint64_t chip_entries; /* times the chip code was entered (counted in the debug build; never in a state) */
    snes_tv_t tv;
    uint8_t wram[0x20000];

    w65816_regs_t cpu;
    uint64_t clock;   /* master clocks since power-on */
    uint8_t mdr;      /* the last byte on the CPU's bus: what an access nothing drives reads (open bus) */
    bool memsel;      /* $420D bit 0: banks $80-$FF's ROM at 6 clocks */
    uint32_t wmadd;   /* $2181-$2183, the WRAM port's 17-bit address */
    uint64_t cyc;     /* CPU cycles (accesses and internal cycles) since power-on */
    bool save_dirty;  /* the cartridge RAM was written since snes_save_dirty last asked */
    uint16_t pad;     /* player 1's keys as the pad sends them (B first) */
    snes_io_t io;
    snes_ppu_t ppu;
    snes_dma_t dma;
    snes_apu_t apu;
    snes_dsp_t dsp;
    snes_audio_t audio; /* the sound not yet read */
    snes_dsp1_t dsp1;
    snes_gsu_t gsu;
    snes_sa1_t sa1;
    snes_page_t sa1_page[2048]; /* the SA-1's own view of the cartridge (built by snes_sa1_map; never in a state) */
    snes_page_t sa1_cheat_page[2048]; /* that view without the cheats' marks */
    uint8_t sa1_cost[SNES_PG_SRAM + 1]; /* master clocks an SA-1 access takes now, by page kind (IO: I-RAM) */
    uint16_t fb[SNES_WIDTH * SNES_HEIGHT];
    snes_page_t page[2048];
    snes_code_t cheats[SNES_MAX_CHEATS]; /* the frontend's: never in a state */
    uint16_t ncheats;
    snes_page_t cheat_page[2048]; /* the memory map without the cheats' marks */
    struct rewind_ring *rewind; /* NULL: rewind off */
    size_t rewind_budget;       /* as configured: the ring is made again when a game loads */
    int rewind_interval;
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
uint8_t snes_reg_read(snes_t *s, uint32_t off);           /* a register at $2000-$5FFF, without the catch-up */
void snes_reg_write(snes_t *s, uint32_t off, uint8_t v);

/* dma.c */
void snes_dma_run(snes_t *s, uint64_t until); /* the running DMA, byte by byte, until it ends or the clock is there */
void snes_hdma_init(snes_t *s);               /* at the frame's start (V = 0) */
void snes_hdma_line(snes_t *s);               /* at a visible line's HDMA point */
uint8_t snes_dma_reg_read(snes_t *s, uint8_t reg);   /* $4300-$437F, reg = the low 7 bits */
void snes_dma_reg_write(snes_t *s, uint8_t reg, uint8_t v);

/* timing.c */
void snes_timing_reset(snes_t *s);
void snes_sync(snes_t *s);           /* runs every line event up to s->clock */
void snes_timing_changed(snes_t *s); /* NMITIMEN, HTIME or VTIME written: plan the next event again */
void snes_latch_counters(snes_t *s); /* the H / V counter latch */
int snes_hdot(const snes_t *s);      /* the H counter now */
uint8_t snes_hvbjoy(snes_t *s);      /* $4212's bits 7, 6 and 0 */

/* ppu.c: $2100-$213F (the caller syncs first) */
void snes_ppu_reset(snes_t *s);
uint8_t snes_ppu_read(snes_t *s, uint8_t reg);
void snes_ppu_write(snes_t *s, uint8_t reg, uint8_t v);
void snes_ppu_vblank(snes_t *s); /* at VBlank's start: the OAM address reload */

/* ppu_draw.c */
void snes_ppu_draw_line(snes_t *s, int line); /* a visible line into its picture row, at the line's draw point */
/* Bit i of win[x]: layer i's window (4: the sprites', 5: the colour window) covers x. All 0 when nothing uses one. */
void snes_window_line(const snes_ppu_t *p, uint8_t win[256]);

/* One layer's line: a colour and a place in the mode's order (0: transparent) per pixel. */
typedef struct {
    uint16_t col[256]; /* BGR555 */
    uint8_t rank[256];
} snes_layer_t;

static inline uint16_t snes_cgram(const snes_ppu_t *p, unsigned i) {
    return (uint16_t)((p->cgram[i * 2] | p->cgram[i * 2 + 1] << 8) & 0x7FFF);
}

/* 8 x 8 bits turned over their diagonal: bit j of byte i becomes bit i of byte j (bit planes to pixels and back). */
static inline uint64_t snes_turn_bits(uint64_t x) {
    uint64_t t = (x ^ x >> 7) & 0x00AA00AA00AA00AAu;
    x ^= t ^ t << 7;
    t = (x ^ x >> 14) & 0x0000CCCC0000CCCCu, x ^= t ^ t << 14;
    t = (x ^ x >> 28) & 0x00000000F0F0F0F0u, x ^= t ^ t << 28;
    return x;
}

/* Direct colour (CGWSEL bit 0, 8 bpp): the colour number is BBGGGRRR, the palette bits add one more bit each. */
static inline uint16_t snes_direct_colour(unsigned c, unsigned pal) {
    return (uint16_t)(((c & 7) << 2 | (pal & 1) << 1) | ((c >> 3 & 7) << 2 | (pal & 2)) << 5 |
                      ((c >> 6) << 3 | (pal & 4)) << 10);
}

/* ppu_mode7.c: layer bg (0, or 1 for EXTBG) of mode 7 on a visible line; ranks = its places by priority bit. */
void snes_mode7_line(const snes_ppu_t *p, int bg, int line, const uint8_t ranks[2], snes_layer_t *out);

/* apu.c, ipl.c: the sound processor */
extern const uint8_t snes_ipl[64]; /* our own start-up program, at $FFC0-$FFFF */
void snes_apu_reset(snes_t *s);
void snes_apu_run(snes_t *s);  /* catches the SMP up to the CPU's clock, in whole instructions */
int snes_apu_step(snes_t *s);  /* one SMP instruction: its cycles (0 after SLEEP / STOP) */
uint8_t snes_apu_port_read(snes_t *s, unsigned port);  /* $2140-$217F from the CPU's side, after the catch-up */
void snes_apu_port_write(snes_t *s, unsigned port, uint8_t v);
uint8_t snes_smp_read(snes_t *s, uint16_t addr);       /* one SMP access: a cycle, then the byte */
void snes_smp_write(snes_t *s, uint16_t addr, uint8_t v);

/* dsp.c, gauss.c, resample.c: the S-DSP and the sound at 32,768 Hz */
extern const int16_t snes_gauss[512]; /* the interpolation weights (tools/gen_snes_gauss.py) */
void snes_dsp_reset(snes_t *s);
void snes_dsp_run(snes_t *s); /* the samples due up to the SMP's cycle count */
uint8_t snes_dsp_read(snes_t *s, uint8_t addr);         /* $F3 with $F2 = addr, after the catch-up */
void snes_dsp_write(snes_t *s, uint8_t addr, uint8_t v);
int snes_brr_decode(int nibble, int shift, int filter, int old, int older); /* one BRR sample, 15 bits */
int snes_gauss_interp(const int16_t h[4], unsigned i);  /* oldest first; i = the counter's bits 4-11 */
void snes_resample_weights(unsigned phase, int w[4]);   /* Q14, phase in 128ths */
void snes_resample_push(snes_t *s, int16_t l, int16_t r); /* one 32 kHz sample in; 0-2 at 32,768 Hz out */

/* dsp1.c, dsp1_tables.c: the DSP-1 cartridge chip */
extern const int16_t snes_dsp1_sine[257]; /* tools/gen_snes_dsp1_tables.py */
extern const int16_t snes_dsp1_recip[128];
uint8_t snes_dsp1_read(snes_t *s, uint32_t a); /* its data or status register (by the address) */
void snes_dsp1_write(snes_t *s, uint32_t a, uint8_t v);
bool snes_dsp1_state_ok(const uint8_t *chunk); /* a state's DSP1 chunk is one the chip can be in */

/* cheats.c */
void snes_cheats_map(snes_t *s);  /* after page[] is built: marks the read patches' pages */
uint8_t snes_cheat_read(const snes_t *s, uint32_t a, uint8_t v); /* a read on a marked page: v, or a patch's value */
uint8_t snes_cheat_patch(const snes_t *s, const uint8_t *at, uint32_t a, uint8_t v); /* the same, by the byte read */
void snes_cheats_run(snes_t *s);  /* the RAM writes, as a frame ends */

/* state.c */
void snes_rewind_after_frame(snes_t *s);

/* coproc.c: the Super FX or SA-1, called only when s->coproc is set */
void snes_coproc_reset(snes_t *s);
void snes_coproc_run(snes_t *s, uint64_t until);      /* the chip up to `until` master clocks */
uint64_t snes_coproc_wait(snes_t *s, uint64_t until); /* the same, stopping at the clock it raises an IRQ for the
                                                         CPU; returns the clock reached */
bool snes_coproc_irq(const snes_t *s, uint64_t *at);  /* the chip's IRQ line to the CPU and when it rose */

/* gsu.c: the Super FX */
void snes_gsu_reset(snes_t *s);
void snes_gsu_run(snes_t *s, uint64_t until);          /* whole instructions up to `until` master clocks */
uint8_t snes_gsu_reg_read(snes_t *s, uint16_t off);    /* $3000-$34FF, the GSU already caught up */
void snes_gsu_reg_write(snes_t *s, uint16_t off, uint8_t v);
uint8_t snes_gsu_vector_byte(uint32_t a);              /* a CPU ROM read while the GSU owns ROM */
uint8_t snes_gsu_owns(const snes_t *s);                /* SCMR's RON ($10) and RAN ($08) while GO is set, else 0 */
bool snes_gsu_irq(const snes_t *s, uint64_t *at);      /* its IRQ line to the CPU and when it rose */
uint32_t snes_gsu_rom_mask(const snes_t *s);           /* the ROM both sides see: 1 MiB on the first generation */
/* A state's GSU chunk is one the chip can be in, beside a machine at `clock`. */
bool snes_gsu_state_ok(const snes_t *s, const uint8_t *chunk, uint64_t clock);

/* sa1.c: the SA-1's processor and memory */
void snes_sa1_reset(snes_t *s);
void snes_sa1_run(snes_t *s, uint64_t until);          /* whole instructions up to `until` master clocks */
void snes_sa1_start(snes_t *s);                        /* CCNT's reset bit let go: a 65816 reset, to CRV */
void snes_sa1_irq_update(snes_t *s);                   /* its interrupt flags or enables changed */
bool snes_sa1_irq(const snes_t *s, uint64_t *at);      /* its IRQ line to the CPU and when it rose */
void snes_sa1_map(snes_t *s);                          /* the SA-1's page table */
/* A state's SA1 chunk is one the chip can be in, beside a machine at `clock` (its 65816 is checked by state.c). */
bool snes_sa1_state_ok(const snes_t *s, const uint8_t *chunk, uint64_t clock);
void snes_sa1_state_loaded(snes_t *s);                 /* after a state load: what follows from the registers */
snes_page_t snes_sa1_page(snes_t *s, unsigned b, unsigned off, bool own); /* a cartridge page, by side */
uint8_t snes_sa1_cpu_read(snes_t *s, uint32_t a);      /* the CPU (or its DMA) on a SNES_PG_SA1 page: BW-RAM */
void snes_sa1_cpu_write(snes_t *s, uint32_t a, uint8_t v);
uint8_t snes_sa1_bus_read(snes_t *s, uint32_t a);      /* the SA-1's own bus, without its time */
void snes_sa1_bus_write(snes_t *s, uint32_t a, uint8_t v);

/* sa1_io.c: the SA-1's registers */
uint8_t snes_sa1_reg_read(snes_t *s, uint16_t off);    /* $2200-$23FF and I-RAM at $3000-$37FF from the CPU, the
                                                          SA-1 already caught up */
void snes_sa1_reg_write(snes_t *s, uint16_t off, uint8_t v);
uint8_t snes_sa1_io_read(snes_t *s, uint16_t off);     /* $2200-$23FF from the SA-1 */
void snes_sa1_io_write(snes_t *s, uint16_t off, uint8_t v);
void snes_sa1_timer_plan(snes_t *s);                   /* the timer's next IRQ, from its registers */
void snes_sa1_cpu_line(snes_t *s, uint64_t now);       /* the CPU's flags or enables changed at `now` */
uint8_t snes_sa1_peek(const snes_t *s, uint32_t a);    /* a byte of the SA-1's map: memory only, else 0 */

/* sa1_dma.c: the SA-1's DMA and character conversions */
void snes_sa1_dda_written(snes_t *s, bool high, uint64_t now); /* DDA's second (or third: high) byte: a start */
void snes_sa1_brf_write(snes_t *s, unsigned i, uint8_t v);     /* a pixel into BRF: conversion type 2 */
uint8_t snes_sa1_conv1(snes_t *s, uint32_t lin);       /* the CPU's read of BW-RAM offset lin during type 1 */

/* gsu_plot.c: each returns the RAM bytes it moved (gsu.c charges their time) */
unsigned snes_gsu_plot(snes_t *s);                     /* PLOT: COLR at (R1, R2) into the pixel cache, R1 + 1 */
unsigned snes_gsu_rpix(snes_t *s, uint16_t *out);      /* RPIX: the cache to the RAM, then the pixel at (R1, R2) */
unsigned snes_gsu_pixel_flush(snes_t *s);              /* the pixel cache to the RAM */

/* cpu.c: the main CPU, the 65816 template's instance */
int snes_cpu_step(snes_t *s); /* the template's step: 0 while stopped or waiting */
void snes_cpu_run(snes_t *s);  /* one step, a stopped or waiting CPU's skip to the next event, and the catch-up */
void snes_cpu_reset(snes_t *s);

#endif
