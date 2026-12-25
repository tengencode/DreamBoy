#ifndef SNES_H
#define SNES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The SNES core (milestone 21). Shaped like sms.h and nes.h so it sits behind the same layer (machine/). */
typedef struct snes snes_t;

typedef enum {
    SNES_OK = 0,
    SNES_ERR_ROM,              /* empty, under 32 KiB or over 8 MiB (once a copier header is skipped) */
    SNES_ERR_UNSUPPORTED_CART, /* a cartridge chip this core does not have */
    SNES_ERR_NOMEM,
    SNES_ERR_STATE,
    SNES_ERR_CHEAT,
} snes_err_t;

enum { /* the GBA_KEY_* bits where they exist, so machine_set_keys passes them through; X and Y above the app's bits */
    SNES_KEY_A = 1 << 0,
    SNES_KEY_B = 1 << 1,
    SNES_KEY_SELECT = 1 << 2,
    SNES_KEY_START = 1 << 3,
    SNES_KEY_RIGHT = 1 << 4,
    SNES_KEY_LEFT = 1 << 5,
    SNES_KEY_UP = 1 << 6,
    SNES_KEY_DOWN = 1 << 7,
    SNES_KEY_R = 1 << 8,
    SNES_KEY_L = 1 << 9,
    SNES_KEY_X = 1 << 14,
    SNES_KEY_Y = 1 << 15,
};

typedef enum { SNES_NTSC = 0, SNES_PAL = 1 } snes_tv_t;

#define SNES_WIDTH 256
#define SNES_HEIGHT 224
#define SNES_AUDIO_RATE 32768
#define SNES_NTSC_MASTER_HZ 21477272
#define SNES_PAL_MASTER_HZ 21281370
#define SNES_MIN_ROM 0x8000u
#define SNES_MAX_ROM (8u << 20)

snes_t *snes_create(void); /* NULL: no memory */
void snes_destroy(snes_t *s);
void snes_set_tv(snes_t *s, snes_tv_t tv); /* for the next load / reset; NTSC until set */
snes_tv_t snes_tv(const snes_t *s);
double snes_fps(const snes_t *s); /* 21477272 / 357366 or 21281370 / 425568 */
/* Spec §5.11: the valid header's country byte (PAL: 0x02-0x0C and 0x11; NTSC: anything else); with no valid
 * header, the NES's European name tags (the same list and rules as nes_timing_auto's name part); else NTSC.
 * rom and name may be NULL. */
snes_tv_t snes_tv_auto(const uint8_t *rom, size_t size, const char *name);
/* The best-scored internal header has a right checksum pair and a map byte that fits its place (machine_detect). */
bool snes_header_valid(const uint8_t *rom, size_t size);
snes_err_t snes_load_rom(snes_t *s, const uint8_t *rom, size_t size); /* copies; powers on; unchanged on an error */
void snes_reset(snes_t *s); /* power off and on; nothing without a game */
/* Runs to the first instruction boundary at or after the start of VBlank (V = 225, or 240 with overscan), so a key
 * set before a call is seen by the automatic joypad reading that follows (spec §5.3). Whatever the game does, it
 * returns once a frame. */
void snes_run_frame(snes_t *s);
void snes_set_keys(snes_t *s, uint16_t pressed); /* player 1, SNES_KEY_*; port 2 is a pad with nothing pressed */
const uint16_t *snes_framebuffer(const snes_t *s); /* SNES_WIDTH x SNES_HEIGHT, BGR555 */
size_t snes_audio_read(snes_t *s, int16_t *out, size_t max_frames); /* stereo frames at SNES_AUDIO_RATE */
uint32_t snes_rom_crc32(const snes_t *s); /* of the whole file, a copier header included */
const char *snes_title(const snes_t *s);  /* the header's title, trailing spaces trimmed (the app uses the file name) */
const uint8_t *snes_wram(const snes_t *s); /* 128 KiB */

/* The save file: the cartridge RAM when it has a battery (else size 0). Reading it is forgiving: what fits, the rest
 * $FF. snes_save_dirty reports (and clears) whether the game wrote that RAM since the last call. */
size_t snes_save_size(const snes_t *s);
size_t snes_save_write(const snes_t *s, uint8_t *buf, size_t cap);
void snes_save_read(snes_t *s, const uint8_t *data, size_t size);
int snes_save_dirty(snes_t *s);

/* Cheats (cheats.c): the type numbers the app uses. A cheat is its codes as text, one per line or separated by '+' or
 * spaces (256 codes at most in all). snes_cheat_check gives the type of the first code (auto reads each as what it
 * is) and *bad_line 0, or the first line that is not a code (1-based). snes_cheats_set replaces the cheats on; on
 * SNES_ERR_CHEAT none are on. Loading another ROM drops them; states never hold them. */
typedef enum { SNES_CHEAT_AUTO = 0, SNES_CHEAT_PAR = 1, SNES_CHEAT_GAME_GENIE = 2, SNES_CHEAT_RAW = 3 } snes_cheat_type_t;
snes_cheat_type_t snes_cheat_check(const char *text, snes_cheat_type_t type, int *bad_line);
snes_err_t snes_cheats_set(snes_t *s, const char *const *texts, const snes_cheat_type_t *types, size_t count);

/* RetroAchievements' view of the memory (rcheevos' console 3): up to count bytes from address into buffer; returns
 * how many, stopping at the first address not served. Changes nothing. */
uint32_t snes_ra_peek(const snes_t *s, uint32_t address, uint8_t *buffer, uint32_t count);

/* Save states: refused (SNES_ERR_STATE, the machine unchanged) for another ROM, the other TV system or a damaged
 * file. Rewind keeps a snapshot every interval_frames frames within budget_bytes (0: off). */
size_t snes_state_size(const snes_t *s);
size_t snes_state_save(const snes_t *s, void *buf, size_t cap);
snes_err_t snes_state_load(snes_t *s, const void *buf, size_t len);
snes_err_t snes_rewind_configure(snes_t *s, size_t budget_bytes, int interval_frames);
int snes_rewind_step_back(snes_t *s); /* 1: stepped back one snapshot; 0: none left */

#ifdef __cplusplus
}
#endif

#endif
