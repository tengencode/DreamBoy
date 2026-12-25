#include "machine.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "gb.h"
#include "gba.h"
#include "nes.h"
#include "sms.h"
#include "snes.h"

struct machine {
    gba_t *gba; /* exactly one of the five is set */
    gb_t *gb;
    nes_t *nes;
    sms_t *sms;
    snes_t *snes;
};

static bool gba_header(const uint8_t *rom, size_t size) {
    if (size < 0xC0 || rom[0xB2] != 0x96) return false;
    uint8_t sum = 0;
    for (int i = 0xA0; i <= 0xBC; i++) sum = (uint8_t)(sum - rom[i]);
    return (uint8_t)(sum - 0x19) == rom[0xBD];
}

static bool gb_header(const uint8_t *rom, size_t size) {
    if (size < 0x150 || rom[0x148] > 8 || (size_t)0x8000 << rom[0x148] != size) return false;
    uint8_t sum = 0;
    for (int i = 0x134; i <= 0x14C; i++) sum = (uint8_t)(sum - rom[i] - 1);
    return sum == rom[0x14D];
}

static bool ends_with(const char *name, const char *ending) {
    size_t n = strlen(name), e = strlen(ending);
    if (n < e) return false;
    for (size_t i = 0; i < e; i++)
        if (tolower((unsigned char)name[n - e + i]) != ending[i]) return false;
    return true;
}

/* The first bytes of the logo every real GBA / Game Boy ROM carries (at 0x04 / 0x104). */
static bool has_logo(const uint8_t *rom, size_t size, size_t at, const uint8_t logo[8]) {
    return size >= at + 8 && !memcmp(rom + at, logo, 8);
}

/* A Master System / Game Gear "TMR SEGA" header: its region nibble (the high nibble of the header's last byte). */
static machine_kind_t sega_header(const uint8_t *rom, size_t size) {
    static const size_t at[3] = {0x7FF0, 0x3FF0, 0x1FF0};
    for (int i = 0; i < 3; i++) {
        if (size < at[i] + 16 || memcmp(rom + at[i], "TMR SEGA", 8)) continue;
        unsigned region = rom[at[i] + 15] >> 4;
        return region == 3 || region == 4 ? MACHINE_SMS : region >= 5 && region <= 7 ? MACHINE_GG : MACHINE_NONE;
    }
    return MACHINE_NONE;
}

machine_kind_t machine_detect(const uint8_t *rom, size_t size, const char *name) {
    if (!rom) return MACHINE_NONE;
    static const uint8_t gba_logo[8] = {0x24, 0xFF, 0xAE, 0x51, 0x69, 0x9A, 0xA2, 0x21};
    static const uint8_t gb_logo[8] = {0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B};
    /* A Master System family or SNES file has no magic, and about one in 256 passes the Game Boy header test by chance:
     * under its own name it needs the logo too. */
    bool needs_logo = name && (ends_with(name, ".sms") || ends_with(name, ".gg") || ends_with(name, ".sg") ||
                               ends_with(name, ".sfc") || ends_with(name, ".smc"));
    /* (an NES file never has a Game Boy ROM's size; a Game Boy ROM's first code bytes may spell the magic) */
    if (size >= 4 && !memcmp(rom, "NES\x1A", 4) && !gb_header(rom, size)) return MACHINE_NES;
    if (gba_header(rom, size) && (!needs_logo || has_logo(rom, size, 0x04, gba_logo))) return MACHINE_GBA;
    bool color = size > 0x143 && (rom[0x143] & 0x80);
    if (gb_header(rom, size) && (!needs_logo || has_logo(rom, size, 0x104, gb_logo))) return color ? MACHINE_GBC : MACHINE_GB;
    if (name) {
        if (ends_with(name, ".gba")) return MACHINE_GBA;
        if (ends_with(name, ".gb") || ends_with(name, ".gbc")) return color ? MACHINE_GBC : MACHINE_GB;
        if (ends_with(name, ".nes")) return MACHINE_NES;
        if (ends_with(name, ".sms")) return MACHINE_SMS;
        if (ends_with(name, ".gg")) return MACHINE_GG;
        if (ends_with(name, ".sg")) return MACHINE_SG;
        if (ends_with(name, ".sfc") || ends_with(name, ".smc")) return MACHINE_SNES;
    }
    machine_kind_t kind = sega_header(rom, size);
    return kind != MACHINE_NONE ? kind : snes_header_valid(rom, size) ? MACHINE_SNES : MACHINE_NONE;
}

machine_t *machine_create(machine_kind_t kind) {
    if (kind == MACHINE_NONE) return NULL;
    machine_t *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    if (kind == MACHINE_GBA) m->gba = gba_create(NULL);
    else if (kind == MACHINE_NES) m->nes = nes_create();
    else if (kind >= MACHINE_SMS && kind <= MACHINE_SG) m->sms = sms_create((sms_console_t)(kind - MACHINE_SMS));
    else if (kind == MACHINE_SNES) m->snes = snes_create();
    else m->gb = gb_create();
    if (!m->gba && !m->gb && !m->nes && !m->sms && !m->snes) {
        free(m);
        return NULL;
    }
    return m;
}

void machine_destroy(machine_t *m) {
    if (!m) return;
    gba_destroy(m->gba);
    gb_destroy(m->gb);
    nes_destroy(m->nes);
    sms_destroy(m->sms);
    snes_destroy(m->snes);
    free(m);
}

machine_kind_t machine_kind(const machine_t *m) {
    if (m->snes) return MACHINE_SNES;
    if (m->sms) return (machine_kind_t)(MACHINE_SMS + sms_console(m->sms));
    return m->gba ? MACHINE_GBA : m->nes ? MACHINE_NES : gb_is_color(m->gb) ? MACHINE_GBC : MACHINE_GB;
}

int machine_load_rom(machine_t *m, const uint8_t *rom, size_t size) {
    if (m->snes) {
        switch (snes_load_rom(m->snes, rom, size)) {
        case SNES_OK: return MACHINE_OK;
        case SNES_ERR_UNSUPPORTED_CART: return MACHINE_ERR_UNSUPPORTED;
        case SNES_ERR_NOMEM: return MACHINE_ERR_NOMEM;
        default: return MACHINE_ERR_ROM;
        }
    }
    if (m->gba) {
        gba_err_t err = gba_load_rom(m->gba, rom, size);
        return err == GBA_OK ? MACHINE_OK : err == GBA_ERR_NOMEM ? MACHINE_ERR_NOMEM : MACHINE_ERR_ROM;
    }
    if (m->sms) {
        sms_err_t err = sms_load_rom(m->sms, rom, size);
        return err == SMS_OK ? MACHINE_OK : err == SMS_ERR_NOMEM ? MACHINE_ERR_NOMEM : MACHINE_ERR_ROM;
    }
    if (m->nes) {
        switch (nes_load_rom(m->nes, rom, size)) {
        case NES_OK: return MACHINE_OK;
        case NES_ERR_UNSUPPORTED_CART: return MACHINE_ERR_UNSUPPORTED;
        case NES_ERR_NOMEM: return MACHINE_ERR_NOMEM;
        default: return MACHINE_ERR_ROM;
        }
    }
    switch (gb_load_rom(m->gb, rom, size)) {
    case GB_OK: return MACHINE_OK;
    case GB_ERR_UNSUPPORTED_CART: return MACHINE_ERR_UNSUPPORTED;
    case GB_ERR_NOMEM: return MACHINE_ERR_NOMEM;
    default: return MACHINE_ERR_ROM;
    }
}

void machine_reset(machine_t *m) {
    if (m->gba) gba_reset(m->gba);
    else if (m->nes) nes_reset(m->nes);
    else if (m->sms) sms_reset(m->sms);
    else if (m->snes) snes_reset(m->snes);
    else gb_reset(m->gb);
}

void machine_run_frame(machine_t *m) {
    if (m->gba) gba_run_frame(m->gba);
    else if (m->nes) nes_run_frame(m->nes);
    else if (m->sms) sms_run_frame(m->sms);
    else if (m->snes) snes_run_frame(m->snes);
    else gb_run_frame(m->gb);
}

int machine_width(const machine_t *m) {
    return m->gba ? 240 : m->nes ? NES_WIDTH : m->sms ? sms_width(m->sms) : m->snes ? SNES_WIDTH : GB_WIDTH;
}

int machine_height(const machine_t *m) {
    return m->gba ? 160 : m->nes ? NES_HEIGHT : m->sms ? sms_height(m->sms) : m->snes ? SNES_HEIGHT : GB_HEIGHT;
}

double machine_fps(const machine_t *m) {
    if (m->sms) return sms_fps(m->sms);
    if (m->snes) return snes_fps(m->snes);
    return m->nes ? nes_fps(m->nes) : 16777216.0 / 280896; /* the GBA's and Game Boy's frame: 280,896 cycles */
}

const uint16_t *machine_framebuffer(const machine_t *m) {
    if (m->sms) return sms_framebuffer(m->sms);
    if (m->snes) return snes_framebuffer(m->snes);
    return m->gba ? gba_framebuffer(m->gba) : m->nes ? nes_framebuffer(m->nes) : gb_framebuffer(m->gb);
}

size_t machine_audio_read(machine_t *m, int16_t *out, size_t max_frames) {
    return m->gba ? gba_audio_read(m->gba, out, max_frames)
           : m->nes ? nes_audio_read(m->nes, out, max_frames)
           : m->sms ? sms_audio_read(m->sms, out, max_frames)
           : m->snes ? snes_audio_read(m->snes, out, max_frames)
                    : gb_audio_read(m->gb, out, max_frames);
}

void machine_set_keys(machine_t *m, uint16_t pressed) {
    if (m->gba) gba_set_keys(m->gba, pressed & 0x3FF);
    else if (m->snes) snes_set_keys(m->snes, pressed & 0xC3FF); /* X and Y at bits 14-15 */
    else if (m->nes) nes_set_keys(m->nes, (uint8_t)pressed); /* the low 8 bits are the same buttons */
    else if (m->sms) sms_set_keys(m->sms, (uint8_t)pressed);  /* A -> 2, B -> 1, Start -> Start / Pause */
    else gb_set_keys(m->gb, (uint8_t)pressed);
}

const char *machine_title(const machine_t *m) {
    return m->gba ? gba_rom_title(m->gba) : m->nes || m->sms || m->snes ? "" : gb_rom_title(m->gb); /* the app uses the file name */
}

uint32_t machine_crc32(const machine_t *m) {
    if (m->sms) return sms_rom_crc32(m->sms);
    if (m->snes) return snes_rom_crc32(m->snes);
    return m->gba ? gba_rom_crc32(m->gba) : m->nes ? nes_rom_crc32(m->nes) : gb_rom_crc32(m->gb);
}

size_t machine_save_size(const machine_t *m) {
    if (m->snes) return snes_save_size(m->snes);
    if (m->sms) return sms_save_size(m->sms);
    return m->gba ? gba_saveram_size(m->gba) : m->nes ? nes_save_size(m->nes) : gb_save_size(m->gb);
}

size_t machine_save_write(const machine_t *m, uint8_t *buf, size_t cap) {
    if (m->snes) return snes_save_write(m->snes, buf, cap);
    if (m->nes) return nes_save_write(m->nes, buf, cap);
    if (m->sms) return sms_save_write(m->sms, buf, cap);
    if (m->gb) return gb_save_write(m->gb, buf, cap);
    size_t size = gba_saveram_size(m->gba);
    if (!size || size > cap) return 0;
    memcpy(buf, gba_saveram(m->gba), size);
    return size;
}

int machine_save_read(machine_t *m, const uint8_t *data, size_t size) {
    if (m->gba) return gba_load_saveram(m->gba, data, size) == GBA_OK ? MACHINE_OK : MACHINE_ERR_SAVE;
    if (m->gb) gb_save_read(m->gb, data, size);
    else if (m->nes) nes_save_read(m->nes, data, size);
    else if (m->sms) sms_save_read(m->sms, data, size);
    else if (m->snes) snes_save_read(m->snes, data, size);
    return MACHINE_OK;
}

int machine_save_dirty(machine_t *m) {
    if (m->snes) return snes_save_dirty(m->snes);
    if (m->sms) return sms_save_dirty(m->sms);
    return m->gba ? gba_saveram_dirty(m->gba) : m->gb ? gb_save_dirty(m->gb) : nes_save_dirty(m->nes);
}

void machine_set_rtc(machine_t *m, int64_t unix_seconds, int32_t utc_offset_s) {
    if (m->gba) gba_set_rtc(m->gba, unix_seconds, utc_offset_s);
    else if (m->gb) gb_set_rtc(m->gb, unix_seconds);
}

int machine_cheat_check(machine_kind_t kind, const char *text, int type, int *bad_line) {
    if (kind == MACHINE_SNES) return (int)snes_cheat_check(text, (snes_cheat_type_t)type, bad_line);
    if (kind == MACHINE_GBA) return (int)gba_cheat_check(text, (gba_cheat_type_t)type, bad_line);
    if (kind == MACHINE_NES) return (int)nes_cheat_check(text, (nes_cheat_type_t)type, bad_line);
    if (kind >= MACHINE_SMS && kind <= MACHINE_SG) return (int)sms_cheat_check(text, (sms_cheat_type_t)type, bad_line);
    return (int)gb_cheat_check(text, (gb_cheat_type_t)type, bad_line);
}

int machine_cheats_set(machine_t *m, const char *const *texts, const int *types, size_t count) {
    /* (the type enums are ints here; the cores take them as their own) */
    _Static_assert(sizeof(gba_cheat_type_t) == sizeof(int) && sizeof(gb_cheat_type_t) == sizeof(int) &&
                       sizeof(nes_cheat_type_t) == sizeof(int) && sizeof(sms_cheat_type_t) == sizeof(int) &&
                       sizeof(snes_cheat_type_t) == sizeof(int),
                   "cheat types are ints");
    bool ok = m->snes ? snes_cheats_set(m->snes, texts, (const snes_cheat_type_t *)types, count) == SNES_OK
              : m->gba ? gba_cheats_set(m->gba, texts, (const gba_cheat_type_t *)types, count) == GBA_OK
              : m->nes ? nes_cheats_set(m->nes, texts, (const nes_cheat_type_t *)types, count) == NES_OK
              : m->sms ? sms_cheats_set(m->sms, texts, (const sms_cheat_type_t *)types, count) == SMS_OK
                       : gb_cheats_set(m->gb, texts, (const gb_cheat_type_t *)types, count) == GB_OK;
    return ok ? MACHINE_OK : MACHINE_ERR_CHEAT;
}

int machine_has_rumble(const machine_t *m) {
    return m->gba ? (gba_cart_hardware(m->gba) & GBA_HW_RUMBLE) != 0 : m->gb && gb_has_rumble(m->gb);
}

int machine_rumble_active(const machine_t *m) {
    return m->gba ? gba_rumble_active(m->gba) : m->gb && gb_rumble_active(m->gb);
}

int machine_has_tilt(const machine_t *m) {
    return m->gba ? (gba_cart_hardware(m->gba) & GBA_HW_TILT) != 0 : m->gb && gb_has_tilt(m->gb);
}

void machine_set_tilt(machine_t *m, int16_t x, int16_t y) {
    if (m->gba) gba_set_tilt(m->gba, x, y);
    else if (m->gb) gb_set_tilt(m->gb, x, y);
}

void machine_set_look(machine_t *m, int look) {
    if (m->gb) gb_set_look(m->gb, look);
}

size_t machine_state_size(const machine_t *m) {
    if (m->snes) return snes_state_size(m->snes);
    return m->gba ? gba_state_size(m->gba) : m->gb ? gb_state_size(m->gb) : m->nes ? nes_state_size(m->nes)
                                                                                  : sms_state_size(m->sms);
}

size_t machine_state_save(const machine_t *m, void *buf, size_t cap) {
    if (m->snes) return snes_state_save(m->snes, buf, cap);
    return m->gba  ? gba_state_save(m->gba, buf, cap)
           : m->gb  ? gb_state_save(m->gb, buf, cap)
           : m->nes ? nes_state_save(m->nes, buf, cap)
                    : sms_state_save(m->sms, buf, cap);
}

int machine_state_load(machine_t *m, const void *buf, size_t len) {
    if (m->snes) return snes_state_load(m->snes, buf, len) == SNES_OK ? MACHINE_OK : MACHINE_ERR_STATE;
    bool ok = m->gba  ? gba_state_load(m->gba, buf, len) == GBA_OK
              : m->gb  ? gb_state_load(m->gb, buf, len) == GB_OK
              : m->nes ? nes_state_load(m->nes, buf, len) == NES_OK
                       : sms_state_load(m->sms, buf, len) == SMS_OK;
    return ok ? MACHINE_OK : MACHINE_ERR_STATE;
}

int machine_rewind_configure(machine_t *m, size_t budget_bytes, int interval_frames) {
    if (m->snes) return snes_rewind_configure(m->snes, budget_bytes, interval_frames) == SNES_OK ? MACHINE_OK : MACHINE_ERR_NOMEM;
    bool ok = m->gba  ? gba_rewind_configure(m->gba, budget_bytes, interval_frames) == GBA_OK
              : m->gb  ? gb_rewind_configure(m->gb, budget_bytes, interval_frames) == GB_OK
              : m->nes ? nes_rewind_configure(m->nes, budget_bytes, interval_frames) == NES_OK
                       : sms_rewind_configure(m->sms, budget_bytes, interval_frames) == SMS_OK;
    return ok ? MACHINE_OK : MACHINE_ERR_NOMEM;
}

int machine_rewind_step_back(machine_t *m) {
    if (m->snes) return snes_rewind_step_back(m->snes);
    return m->gba  ? gba_rewind_step_back(m->gba)
           : m->gb  ? gb_rewind_step_back(m->gb)
           : m->nes ? nes_rewind_step_back(m->nes)
                    : sms_rewind_step_back(m->sms);
}

struct gba *machine_gba(machine_t *m) {
    return m->gba;
}

struct gb *machine_gb(machine_t *m) {
    return m->gb;
}

struct nes *machine_nes(machine_t *m) {
    return m->nes;
}

struct sms *machine_sms(machine_t *m) {
    return m->sms;
}

struct snes *machine_snes(machine_t *m) {
    return m->snes;
}
