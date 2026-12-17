#ifndef SMS_H
#define SMS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The Master System, Game Gear and SG-1000 core: one core for Sega's three 8-bit consoles. Shaped like nes.h so it
 * sits behind the same layer (machine/). */
typedef struct sms sms_t;

typedef enum { SMS_CONSOLE_SMS = 0, SMS_CONSOLE_GG = 1, SMS_CONSOLE_SG = 2 } sms_console_t;

typedef enum {
    SMS_OK = 0,
    SMS_ERR_ROM,   /* empty, under 8 KiB or over 4 MiB (once a copier header is skipped) */
    SMS_ERR_NOMEM,
    SMS_ERR_STATE, /* a save state of another console, game or TV system, or damaged */
    SMS_ERR_CHEAT,
} sms_err_t;

enum { /* the same bits as GB_KEY_* / NES_KEY_*: A -> 2, B -> 1, Start -> Start (Game Gear) or Pause */
    SMS_KEY_2 = 1 << 0,
    SMS_KEY_1 = 1 << 1,
    /* bit 2 (Select) does nothing */
    SMS_KEY_START = 1 << 3,
    SMS_KEY_RIGHT = 1 << 4,
    SMS_KEY_LEFT = 1 << 5,
    SMS_KEY_UP = 1 << 6,
    SMS_KEY_DOWN = 1 << 7,
};

typedef enum { SMS_NTSC = 0, SMS_PAL = 1 } sms_tv_t;
typedef enum { SMS_REGION_OVERSEAS = 0, SMS_REGION_JAPAN = 1 } sms_region_t;

#define SMS_AUDIO_RATE 32768
#define SMS_NTSC_CPU_HZ 3579545
#define SMS_PAL_CPU_HZ 3546893
#define SMS_RAM_SIZE 0x2000 /* the 8 KiB system RAM (SG-1000: 1 KiB, mirrored) */
#define SMS_MAX_ROM (4u << 20)
#define SMS_MIN_ROM 0x2000

sms_t *sms_create(sms_console_t console); /* NULL: no memory or an unknown console */
void sms_destroy(sms_t *s);
sms_console_t sms_console(const sms_t *s);
/* The TV system and the region for the next sms_load_rom / sms_reset (kept across both; NTSC / overseas until set).
 * The Game Gear and the SG-1000 stay NTSC whatever is set. */
void sms_set_tv(sms_t *s, sms_tv_t tv);
sms_tv_t sms_tv(const sms_t *s);
double sms_fps(const sms_t *s); /* 59.9227... or 49.7015... */
void sms_set_region(sms_t *s, sms_region_t r);
sms_region_t sms_region(const sms_t *s);
/* Spec §5.6, from the file name's bracketed tags (groups split on commas, any case; one-letter tags only in
 * capitals): PAL for a European tag with no group naming the US, Japan or the World; Japan for a Japanese tag with
 * no other region named. name may be NULL. */
sms_tv_t sms_tv_auto(const char *name);
sms_region_t sms_region_auto(const char *name);
/* Copies the ROM (a 512-byte copier header skipped) and powers the machine on; on an error the machine is unchanged. */
sms_err_t sms_load_rom(sms_t *s, const uint8_t *rom, size_t size);
void sms_reset(sms_t *s); /* power off and on; nothing without a game */
/* One frame: runs until the first instruction boundary at or after the picture chip reaches line 192 (the picture
 * finished; the frame interrupt comes in the next call, after the keys are set). A 224- or 240-line picture ends
 * after the middle 192 lines the app shows (line 208 / 216). 59,736 T-states a frame NTSC, 71,364 PAL - never more
 * than that in one call. */
void sms_run_frame(sms_t *s);
/* Player 1, SMS_KEY_*. Start is the Game Gear's Start; on the Master System and the SG-1000 the console's Pause
 * button: an NMI when it goes down, not while it is held. */
void sms_set_keys(sms_t *s, uint8_t pressed);
const uint8_t *sms_ram(const sms_t *s); /* the 8 KiB system RAM (SG-1000: its 1 KiB in the first bytes) */
int sms_width(const sms_t *s);  /* 256, or 160 (Game Gear) */
int sms_height(const sms_t *s); /* 192, or 144 (Game Gear) */
const uint16_t *sms_framebuffer(const sms_t *s); /* sms_width x sms_height BGR555 */
/* Up to max_frames stereo frames (left, right) at SMS_AUDIO_RATE into out; returns how many. The core keeps the last
 * 2,048 (older ones go when nobody reads). */
size_t sms_audio_read(sms_t *s, int16_t *out, size_t max_frames);

/* Cheats (the types are the app's numbers): Pro Action Replay 00AA-AAVV (a RAM write each frame), Game Genie
 * ABC-DEF[-GHI] (a read patch below $C000), raw AAAA:VV / AAAA?CC:VV. A cheat is its codes, one per line or separated
 * by '+' or spaces. sms_cheat_check: the type the text is read as (auto: its first code's), *bad_line 0 or the first
 * bad line (1-based). sms_cheats_set: the switched-on cheats, replacing the previous ones; SMS_ERR_CHEAT (a bad code
 * or more than 256 codes) leaves none on. Save states and rewind never contain cheats; loading another ROM drops
 * them. */
typedef enum { SMS_CHEAT_AUTO = 0, SMS_CHEAT_PAR = 1, SMS_CHEAT_GAME_GENIE = 2, SMS_CHEAT_RAW = 3 } sms_cheat_type_t;
sms_cheat_type_t sms_cheat_check(const char *text, sms_cheat_type_t type, int *bad_line);
sms_err_t sms_cheats_set(sms_t *s, const char *const *texts, const sms_cheat_type_t *types, size_t count);
/* RetroAchievements' view of the memory (consoles 11, 15, 33): count bytes from address into buffer; returns how
 * many were served (a read stops at the first address the machine does not have). No side effects. */
uint32_t sms_ra_peek(const sms_t *s, uint32_t address, uint8_t *buffer, uint32_t count);

/* Save states: the whole machine but the ROM; they load only into the same console of this core running the same ROM
 * on the same TV system and region. Loading a state, a reset or a new ROM forgets the rewind history. sms_state_size is 0 until
 * a ROM is loaded. */
size_t sms_state_size(const sms_t *s);
size_t sms_state_save(const sms_t *s, void *buf, size_t cap); /* bytes written; 0 if cap is too small */
sms_err_t sms_state_load(sms_t *s, const void *buf, size_t len); /* SMS_ERR_STATE: refused, the machine unchanged */
/* Rewind: a snapshot every interval_frames frames into budget_bytes of history (0: off). */
sms_err_t sms_rewind_configure(sms_t *s, size_t budget_bytes, int interval_frames);
int sms_rewind_step_back(sms_t *s); /* 1: stepped back one snapshot; 0: nothing to go back to */
uint32_t sms_rom_crc32(const sms_t *s); /* of the whole file, a copier header included */

/* The save file: the cartridge RAM a game has used (no header says a cartridge has a battery). 0 until the game
 * switched its RAM on and wrote it; then 8, 16 or 32 KiB, as far as its writes reached. The SG-1000: never. */
size_t sms_save_size(const sms_t *s);
size_t sms_save_write(const sms_t *s, uint8_t *buf, size_t cap); /* bytes written; 0 if cap is too small */
/* Puts a save file back (after sms_load_rom). Any length is taken: what fits is copied, the rest is 0. */
void sms_save_read(sms_t *s, const uint8_t *data, size_t size);
int sms_save_dirty(sms_t *s); /* 1 if the game wrote its cartridge RAM since the last call (then clears it) */

#ifdef __cplusplus
}
#endif

#endif
