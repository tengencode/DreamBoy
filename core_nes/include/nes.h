#ifndef NES_H
#define NES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The NES core. Shaped like gb.h so it sits behind the same layer (machine/). */
typedef struct nes nes_t;

typedef enum {
    NES_OK = 0,
    NES_ERR_ROM,              /* not an iNES / NES 2.0 file, or its sizes do not fit the file (or over 16 MiB) */
    NES_ERR_UNSUPPORTED_CART, /* a cartridge chip (mapper) this core does not have */
    NES_ERR_NOMEM,
    NES_ERR_STATE,            /* a save state of another game, another TV system or version, or damaged */
    NES_ERR_CHEAT,            /* a cheat text that does not read, or too many codes */
} nes_err_t;

enum { /* the same bits as GB_KEY_* */
    NES_KEY_A = 1 << 0,
    NES_KEY_B = 1 << 1,
    NES_KEY_SELECT = 1 << 2,
    NES_KEY_START = 1 << 3,
    NES_KEY_RIGHT = 1 << 4,
    NES_KEY_LEFT = 1 << 5,
    NES_KEY_UP = 1 << 6,
    NES_KEY_DOWN = 1 << 7,
};

typedef enum { NES_NTSC = 0, NES_PAL = 1 } nes_timing_t;

#define NES_WIDTH 256  /* the NES's 256x240 with the top and bottom 8 lines cut */
#define NES_HEIGHT 224
#define NES_AUDIO_RATE 32768
#define NES_NTSC_CPU_HZ 1789773
#define NES_PAL_CPU_HZ 1662607
#define NES_RAM_SIZE 0x800

nes_t *nes_create(void);
void nes_destroy(nes_t *n);
/* The TV system for the next nes_load_rom / nes_reset (kept across both; NTSC until set; anything else: NTSC). */
void nes_set_timing(nes_t *n, nes_timing_t t);
nes_timing_t nes_timing(const nes_t *n);
double nes_fps(const nes_t *n); /* CPU clock / cycles a frame: 60.0988... or 50.0070... */
/* Spec §5.6: the NES 2.0 timing field (multi-region and Dendy → NTSC); else the name's bracketed region tags (a
 * European one, and no group naming the US, Japan or the World); else NTSC. name may be NULL; rom any bytes. */
nes_timing_t nes_timing_auto(const uint8_t *rom, size_t size, const char *name);
/* Copies the ROM (iNES or NES 2.0) and powers the machine on; on an error the machine is unchanged. */
nes_err_t nes_load_rom(nes_t *n, const uint8_t *rom, size_t size);
void nes_reset(nes_t *n);     /* power off and on (the app's Restart); nothing without a game */
/* One frame: runs until the first instruction boundary at or after the picture chip reaches line 240, dot 0 (the
 * picture finished; the NMI comes in the next call, after the keys are set). */
void nes_run_frame(nes_t *n);
void nes_set_keys(nes_t *n, uint8_t pressed); /* player 1, NES_KEY_*; port 2 has nothing plugged in */
const uint16_t *nes_framebuffer(const nes_t *n); /* 256x224 BGR555 */
size_t nes_audio_read(nes_t *n, int16_t *out, size_t max_frames); /* stereo frames read */
uint32_t nes_rom_crc32(const nes_t *n); /* of the whole file, header included (spec §5.5) */

/* The save file: all the PRG-RAM ($6000-$7FFF) of a cartridge with a battery. */
size_t nes_save_size(const nes_t *n); /* 0: no battery (or no PRG-RAM) */
size_t nes_save_write(const nes_t *n, uint8_t *buf, size_t cap); /* bytes written; 0 if cap is too small */
/* Puts a save file back (after nes_load_rom). Any length is taken: what fits is copied, the rest is 0. */
void nes_save_read(nes_t *n, const uint8_t *data, size_t size);
int nes_save_dirty(nes_t *n); /* 1 if the game wrote its saved RAM since the last call (then clears it) */

/* Cheats (spec §7.1). Game Genie codes, 6 or 8 letters of APZLGITYEOXUKSVN (either case): what the CPU reads at an
 * address in $8000-$FFFF is replaced (8 letters: only while the cartridge's byte there equals the compare). Raw
 * codes, hex: AAAA:VV and AAAA?CC:VV - at $0000-$1FFF (RAM and its mirrors) and $6000-$7FFF (PRG-RAM) the value is
 * written at the end of every frame (with a compare: only while the byte there reads CC); at $8000-$FFFF they patch
 * reads like a Game Genie code; other addresses are a bad line. A cheat is its codes as text, one per line or
 * separated by '+' or spaces; at most 256 codes in all. The type numbers are 19b's (Console.cheatTypes). */
typedef enum { NES_CHEAT_AUTO, NES_CHEAT_GAME_GENIE, NES_CHEAT_RAW } nes_cheat_type_t;
/* Reads a cheat without a machine: the type it is read as (auto: its first code's) with *bad_line = 0, or
 * *bad_line = the first line that is not a code of that type (1-based, blank lines counted; no code at all: 1). */
nes_cheat_type_t nes_cheat_check(const char *text, nes_cheat_type_t type, int *bad_line);
/* The switched-on cheats, replacing the previous ones. Call between frames. NES_ERR_CHEAT (a bad line or more than
 * 256 codes) leaves none on. Save states and rewind never contain cheats; loading another ROM drops them. */
nes_err_t nes_cheats_set(nes_t *n, const char *const *texts, const nes_cheat_type_t *types, size_t count);

/* RetroAchievements' view of the memory (spec §7.2): rcheevos' NES layout, the CPU's address space - the RAM and its
 * mirrors at $0000-$1FFF, the PRG-RAM at $6000-$7FFF, the ROM as mapped at $8000-$FFFF; nothing at $2000-$5FFF.
 * Reading changes nothing. Returns the bytes copied: it stops at the first address with nothing served. */
uint32_t nes_ra_peek(const nes_t *n, uint32_t address, uint8_t *buffer, uint32_t count);

/* Save states: the whole machine but the ROM; they load only into the same ROM on the same TV system. Loading a
 * state, a reset or a new ROM forgets the rewind history. */
size_t nes_state_size(const nes_t *n);
size_t nes_state_save(const nes_t *n, void *buf, size_t cap); /* bytes written; 0 if cap is too small */
nes_err_t nes_state_load(nes_t *n, const void *buf, size_t len); /* NES_ERR_STATE: refused, the machine unchanged */
/* Rewind: a snapshot every interval_frames frames, kept in budget_bytes (0: off). */
nes_err_t nes_rewind_configure(nes_t *n, size_t budget_bytes, int interval_frames);
int nes_rewind_step_back(nes_t *n); /* 1: stepped back one snapshot; 0: nothing to go back to */

#ifdef __cplusplus
}
#endif

#endif
