#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "rewind_ring.h"
#include "sms_internal.h"

const sms_timing_t sms_timings[2] = {
    [SMS_NTSC] = {SMS_NTSC_CPU_HZ, 262, 228},
    [SMS_PAL] = {SMS_PAL_CPU_HZ, 313, 228},
};

sms_t *sms_create(sms_console_t console) {
    if ((unsigned)console > SMS_CONSOLE_SG) return NULL;
    sms_t *s = calloc(1, sizeof(sms_t));
    if (s) s->console = console;
    return s;
}

void sms_destroy(sms_t *s) {
    if (!s) return;
    rewind_ring_free(s->rewind);
    sms_cart_free(s);
    free(s);
}

sms_console_t sms_console(const sms_t *s) {
    return s->console;
}

sms_err_t sms_load_rom(sms_t *s, const uint8_t *rom, size_t size) {
    sms_err_t err = sms_cart_load(s, rom, size);
    if (err != SMS_OK) return err;
    memset(s->cart_ram, 0, sizeof s->cart_ram); /* the new game's RAM; sms_save_read may fill it */
    s->ncheats = s->npatches = 0;               /* another game's cheats go */
    s->save_used = 0;
    s->save_dirty = false;
    sms_reset(s);
    sms_rewind_configure(s, s->rewind_budget, s->rewind_interval); /* rewind set up before the first game */
    return SMS_OK;
}

void sms_reset(sms_t *s) {
    if (!s->rom) return;
    rewind_ring_clear(s->rewind);
    memset(s->ram, 0, sizeof s->ram); /* power-on memory: all zero, the same every time */
    s->cycles = 0;
    if (s->console == SMS_CONSOLE_SG) memset(s->cart_ram, 0, sizeof s->cart_ram); /* work RAM, not a save */
    s->run_tv = s->tv;
    s->run_region = s->region;
    s->io_ctrl = 0xFF; /* SMS Power!, "Peripheral ports": every line an input at power-on */
    s->gg_stereo = 0xFF;
    sms_mapper_reset(s);
    sms_vdp_reset(s);
    sms_psg_reset(s);
    sms_z80_reset(s);
}

void sms_run_frame(sms_t *s) {
    if (!s->rom) return;
    s->vdp.frame_ready = false;
    /* a game switching the picture's height at the right lines can step over the frame's end: a frame's cycles cap it */
    uint64_t limit = s->cycles + (uint64_t)sms_timings[s->run_tv].lines * sms_timings[s->run_tv].cycles_per_line;
    while (!s->vdp.frame_ready && s->cycles < limit) {
        sms_z80_step(s);
        if (s->cycles - s->vdp.line_start >= 228) sms_sync(s);
    }
    sms_psg_run(s); /* the frame's sound, to its last cycle */
    sms_cheats_run(s);
    sms_rewind_after_frame(s);
}

void sms_set_keys(sms_t *s, uint8_t pressed) {
    bool start = (pressed & SMS_KEY_START) != 0;
    if (start && !s->start && s->console != SMS_CONSOLE_GG) sms_z80_nmi(s); /* Pause */
    s->start = start;
    s->pad = (uint8_t)((pressed & SMS_KEY_UP ? 0x01 : 0) | (pressed & SMS_KEY_DOWN ? 0x02 : 0) |
                       (pressed & SMS_KEY_LEFT ? 0x04 : 0) | (pressed & SMS_KEY_RIGHT ? 0x08 : 0) |
                       (pressed & SMS_KEY_1 ? 0x10 : 0) | (pressed & SMS_KEY_2 ? 0x20 : 0));
}

const uint8_t *sms_ram(const sms_t *s) {
    return s->ram;
}

void sms_set_tv(sms_t *s, sms_tv_t tv) {
    s->tv = s->console == SMS_CONSOLE_SMS && tv == SMS_PAL ? SMS_PAL : SMS_NTSC;
}

sms_tv_t sms_tv(const sms_t *s) {
    return s->tv;
}

double sms_fps(const sms_t *s) {
    const sms_timing_t *t = &sms_timings[s->tv];
    return (double)t->cpu_hz / ((double)t->lines * t->cycles_per_line);
}

void sms_set_region(sms_t *s, sms_region_t r) {
    s->region = r == SMS_REGION_JAPAN ? SMS_REGION_JAPAN : SMS_REGION_OVERSEAS;
}

sms_region_t sms_region(const sms_t *s) {
    return s->region;
}

int sms_width(const sms_t *s) {
    return s->console == SMS_CONSOLE_GG ? 160 : 256;
}

int sms_height(const sms_t *s) {
    return s->console == SMS_CONSOLE_GG ? 144 : 192;
}

const uint16_t *sms_framebuffer(const sms_t *s) {
    return s->frame;
}

uint32_t sms_rom_crc32(const sms_t *s) {
    return s->crc32;
}

/* Spec §5.6, the name's region tags (the No-Intro and GoodTools forms). PAL: a European country; NTSC: a 60 Hz
 * region other than Japan; JAPAN: Japan (60 Hz too); OTHER: a region that decides nothing about the TV system
 * (Brazil's own consoles are 60 Hz PAL-M, so "(Europe, Brazil)" is a 50 Hz release and "(Brazil)" alone a 60 Hz
 * one). Language-only groups such as "(En,Fr)" match nothing. */
enum { TAG_PAL = 1, TAG_NTSC = 2, TAG_JAPAN = 4, TAG_OTHER = 8 };
static const struct {
    const char *tag;
    uint8_t kind;
} region_tags[] = {
    {"Europe", TAG_PAL}, {"E", TAG_PAL}, {"PAL", TAG_PAL}, {"Australia", TAG_PAL}, {"A", TAG_PAL},
    {"Germany", TAG_PAL}, {"G", TAG_PAL}, {"France", TAG_PAL}, {"F", TAG_PAL}, {"Spain", TAG_PAL}, {"S", TAG_PAL},
    {"Italy", TAG_PAL}, {"I", TAG_PAL}, {"Sweden", TAG_PAL}, {"Sw", TAG_PAL}, {"Netherlands", TAG_PAL},
    {"Scandinavia", TAG_PAL}, {"UK", TAG_PAL}, {"Denmark", TAG_PAL}, {"Finland", TAG_PAL}, {"Norway", TAG_PAL},
    {"Portugal", TAG_PAL}, {"Greece", TAG_PAL}, {"Austria", TAG_PAL}, {"Switzerland", TAG_PAL},
    {"USA", TAG_NTSC}, {"U", TAG_NTSC}, {"UE", TAG_NTSC | TAG_PAL}, {"World", TAG_NTSC}, {"Korea", TAG_NTSC},
    {"K", TAG_NTSC}, {"Canada", TAG_NTSC}, {"Japan", TAG_JAPAN}, {"J", TAG_JAPAN}, {"Jp", TAG_JAPAN},
    {"Brazil", TAG_OTHER}, {"B", TAG_OTHER},
};

/* One-letter tags count only in capitals: "[a]", "[f]" are dump flags (alternate, fixed), not Australia or France. */
static uint8_t tag_kind(const char *tag, size_t len) {
    if (len == 1 && !(*tag >= 'A' && *tag <= 'Z')) return 0;
    for (size_t i = 0; i < sizeof region_tags / sizeof region_tags[0]; i++) {
        const char *t = region_tags[i].tag;
        size_t k = 0;
        while (k < len && t[k] && tolower((unsigned char)tag[k]) == tolower((unsigned char)t[k])) k++;
        if (k == len && !t[k]) return region_tags[i].kind;
    }
    return 0;
}

/* Every region tag inside (...) or [...], groups split on commas, as TAG_* bits. */
static unsigned name_tags(const char *name) {
    unsigned kinds = 0;
    for (const char *p = name; p && *p; p++) {
        if (*p != '(' && *p != '[') continue;
        const char *end = strchr(p + 1, *p == '(' ? ')' : ']');
        if (!end) break;
        for (const char *t = p + 1; t < end;) {
            while (t < end && *t == ' ') t++;
            const char *e = t;
            while (e < end && *e != ',') e++;
            size_t len = (size_t)(e - t);
            while (len && t[len - 1] == ' ') len--;
            kinds |= tag_kind(t, len);
            t = e + 1;
        }
        p = end;
    }
    return kinds;
}

sms_tv_t sms_tv_auto(const char *name) {
    unsigned k = name_tags(name);
    return (k & TAG_PAL) && !(k & (TAG_NTSC | TAG_JAPAN)) ? SMS_PAL : SMS_NTSC;
}

sms_region_t sms_region_auto(const char *name) {
    unsigned k = name_tags(name);
    return (k & TAG_JAPAN) && !(k & (TAG_PAL | TAG_NTSC | TAG_OTHER)) ? SMS_REGION_JAPAN : SMS_REGION_OVERSEAS;
}
