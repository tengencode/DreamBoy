#ifndef MACHINE_H
#define MACHINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One set of calls over the five cores (core/ = Game Boy Advance, core_gb/ = Game Boy and Game Boy Color, core_nes/ =
 * NES, core_sms/ = Master System, Game Gear and SG-1000, core_snes/ = SNES), so the tools and the app need to know in one place only that there are several consoles. Every core makes
 * BGR555 pictures and 32,768 Hz stereo sound; the picture's size and the frame rate (machine_fps) differ. */

typedef enum { MACHINE_NONE = 0, MACHINE_GBA, MACHINE_GB, MACHINE_GBC, MACHINE_NES, MACHINE_SMS, MACHINE_GG,
               MACHINE_SG, MACHINE_SNES } machine_kind_t; /* new ones last */
typedef struct machine machine_t;
struct gba;
struct gb;
struct nes;
struct sms;
struct snes;

enum { MACHINE_OK = 0, MACHINE_ERR_ROM, MACHINE_ERR_UNSUPPORTED, MACHINE_ERR_NOMEM, MACHINE_ERR_STATE,
       MACHINE_ERR_SAVE, MACHINE_ERR_CHEAT };

/* Which console a ROM file is for. By content first: the NES file's "NES\x1A" at its start, else a Game Boy Advance
 * header (its fixed byte and checksum), else a Game Boy header (its checksum, and a size byte that fits the file;
 * bit 7 of byte 0x143 = Game Boy Color) - for a file named .sms / .gg / .sg / .sfc / .smc only with the header's logo
 * too. Then by the file name's ending (.gba / .gb / .gbc / .nes / .sms / .gg / .sg / .sfc / .smc, any case; name may
 * be NULL). Then a "TMR SEGA" header at $7FF0, $3FF0 or $1FF0: region 3 or 4 a Master System game, 5-7 a Game Gear
 * one. Then an SNES internal header with a right checksum pair and map byte (snes_header_valid). An NES machine's
 * TV system, a Master System family machine's TV system and region, and an SNES machine's TV system are the caller's
 * to set before the load (machine_nes, machine_sms, machine_snes). */
machine_kind_t machine_detect(const uint8_t *rom, size_t size, const char *name);

machine_t *machine_create(machine_kind_t kind); /* NULL: MACHINE_NONE or no memory */
void machine_destroy(machine_t *m);
/* MACHINE_GBA, MACHINE_NES, MACHINE_SMS / GG / SG, or for the Game Boy core what the loaded ROM runs as (MACHINE_GB
 * before a load). */
machine_kind_t machine_kind(const machine_t *m);
int machine_load_rom(machine_t *m, const uint8_t *rom, size_t size); /* MACHINE_OK or MACHINE_ERR_* */
void machine_reset(machine_t *m);

void machine_run_frame(machine_t *m);
int machine_width(const machine_t *m);  /* 240, 160 or 256 (NES, Master System, SG-1000, SNES; Game Gear 160) */
int machine_height(const machine_t *m); /* 160, 144 or 224 (NES, SNES; Master System, SG-1000 192; Game Gear 144) */
/* 59.7275 (GBA, Game Boy); NES and SNES 60.0988 or 50.0070, Master System 59.9227 or 49.7015 (their TV system); Game
 * Gear and SG-1000 59.9227 */
double machine_fps(const machine_t *m);
const uint16_t *machine_framebuffer(const machine_t *m);
#define MACHINE_AUDIO_RATE 32768
size_t machine_audio_read(machine_t *m, int16_t *out, size_t max_frames);
/* GBA_KEY_* bits (0-9) and the SNES's X and Y (bits 14-15, SNES_KEY_X / SNES_KEY_Y); bits 10-13 are the app's own and
 * reach no console. A Game Boy, an NES and the Sega consoles take the low 8 bits. */
void machine_set_keys(machine_t *m, uint16_t pressed);

const char *machine_title(const machine_t *m);
uint32_t machine_crc32(const machine_t *m);

/* The save file as it is kept on disk. */
size_t machine_save_size(const machine_t *m); /* 0: nothing to save (yet) */
size_t machine_save_write(const machine_t *m, uint8_t *buf, size_t cap); /* bytes written; 0 if cap is too small */
/* MACHINE_ERR_SAVE: a Game Boy Advance save of the wrong size (nothing changes). A Game Boy takes any length. */
int machine_save_read(machine_t *m, const uint8_t *data, size_t size);
int machine_save_dirty(machine_t *m);
void machine_set_rtc(machine_t *m, int64_t unix_seconds, int32_t utc_offset_s);

/* Cheats. The type numbers are each console's own (gba_cheat_type_t, gb_cheat_type_t, nes_cheat_type_t,
 * sms_cheat_type_t; 0 = auto in all).
 * machine_cheat_check reads a cheat without a machine: the type it is read as, *bad_line = 0 or the first bad line.
 * machine_cheats_set: the switched-on cheats, replacing the previous ones; MACHINE_OK or MACHINE_ERR_CHEAT (none on). */
int machine_cheat_check(machine_kind_t kind, const char *text, int type, int *bad_line);
int machine_cheats_set(machine_t *m, const char *const *texts, const int *types, size_t count);

/* A rumble cartridge: whether the loaded game has a motor, and whether it is running now. */
int machine_has_rumble(const machine_t *m);
int machine_rumble_active(const machine_t *m);

/* A tilt cartridge (either console): whether the loaded game has the sensor, and the tilt it feels — ±32767 = 1 g
 * along that edge, 0 = level; x > 0: the right edge down, y > 0: the bottom edge down. Nothing without the sensor. */
int machine_has_tilt(const machine_t *m);
void machine_set_tilt(machine_t *m, int16_t x, int16_t y);

/* A grey Game Boy game's colours (gb.h: GB_LOOK_AUTO, 0 = grey, …); nothing for the other consoles' games. */
void machine_set_look(machine_t *m, int look);

size_t machine_state_size(const machine_t *m);
size_t machine_state_save(const machine_t *m, void *buf, size_t cap);
int machine_state_load(machine_t *m, const void *buf, size_t len); /* MACHINE_OK or MACHINE_ERR_STATE */
int machine_rewind_configure(machine_t *m, size_t budget_bytes, int interval_frames); /* MACHINE_OK / _NOMEM */
int machine_rewind_step_back(machine_t *m);                                           /* 1, or 0: no snapshot */

/* The core itself, for what only one console has (BIOS, cheats, sensors, RAM views, debug calls, the NES's TV
 * system); NULL when the machine is another kind. */
struct gba *machine_gba(machine_t *m);
struct gb *machine_gb(machine_t *m);
struct nes *machine_nes(machine_t *m);
struct sms *machine_sms(machine_t *m); /* a Master System, Game Gear or SG-1000 machine */
struct snes *machine_snes(machine_t *m);

#ifdef __cplusplus
}
#endif

#endif
