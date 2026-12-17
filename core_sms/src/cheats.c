/* Cheats (spec §7.1), in the forms libretro's cheat folders for the three consoles use. A cheat is its codes as text,
 * one per line or separated by '+' or spaces:
 *
 * - Pro Action Replay, 00AA-AAVV (8 hex digits, a hyphen after the fourth, the first two 00): the value VV written to
 *   AAAA at the end of every frame - the system RAM at $C000-$FFFF (mirrored), or the cartridge RAM at $8000-$BFFF
 *   while it is mapped there.
 * - Game Genie, ABC-DEF or ABC-DEF-GHI (hex): the Game Boy Game Genie's encoding - value AB, address
 *   (F << 12 | C << 8 | D << 4 | E) ^ $F000, compare GI turned right by 2 bits then ^ $BA (H is not used). It changes
 *   what the CPU reads at an address in $0000-$BFFF; the 9-character form only while the byte there equals the
 *   compare (so a code can hit one bank).
 * - Raw, hex AAAA:VV or AAAA?CC:VV: below $C000 a read patch like a Game Genie code, from $C000 a RAM write each
 *   frame (the compare form only while the byte reads CC).
 *
 * Cheats are the frontend's: no save state or rewind snapshot holds them; loading another ROM drops them. */
#include <string.h>

#include "sms_internal.h"

static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Up to max hex digits from s (len characters) into *v; returns how many (0: none). */
static size_t hexes(const char *s, size_t len, size_t max, unsigned *v) {
    size_t i = 0;
    *v = 0;
    for (; i < len && i < max && hex(s[i]) >= 0; i++) *v = *v << 4 | (unsigned)hex(s[i]);
    return i;
}

/* Hex digits at the given places of s, the other places hyphens: "XXXX-XXXX" style shapes. */
static bool shaped(const char *s, size_t len, const char *shape) {
    if (strlen(shape) != len) return false;
    for (size_t i = 0; i < len; i++)
        if (shape[i] == '-' ? s[i] != '-' : hex(s[i]) < 0) return false;
    return true;
}

static bool decode_raw(const char *s, size_t len, sms_code_t *out) {
    unsigned addr, value, compare = 0;
    size_t i = hexes(s, len, 4, &addr), k;
    if (!i) return false;
    if (i < len && s[i] == '?') {
        if (!(k = hexes(s + i + 1, len - i - 1, 2, &compare))) return false;
        i += k + 1;
        out->has_compare = true;
    }
    if (i >= len || s[i] != ':') return false;
    if (!(k = hexes(s + i + 1, len - i - 1, 2, &value)) || i + 1 + k != len) return false;
    out->addr = (uint16_t)addr;
    out->value = (uint8_t)value;
    out->compare = (uint8_t)compare;
    out->write = addr >= 0xC000;
    return true;
}

/* One code (len characters, no spaces) into *out. false: not a code of this type. */
static bool decode(const char *s, size_t len, sms_cheat_type_t type, sms_code_t *out, sms_cheat_type_t *used) {
    memset(out, 0, sizeof *out);
    sms_cheat_type_t is;
    if (memchr(s, ':', len)) {
        if (!decode_raw(s, len, out)) return false;
        is = SMS_CHEAT_RAW;
    } else if (shaped(s, len, "xxxx-xxxx")) {
        unsigned hi, lo;
        hexes(s, 4, 4, &hi), hexes(s + 5, 4, 4, &lo);
        unsigned addr = (hi & 0xFF) << 8 | lo >> 8;
        if (hi >> 8 || addr < 0x8000 || addr >= 0x10000) return false; /* RAM only: $8000-$FFFF */
        out->addr = (uint16_t)addr;
        out->value = (uint8_t)lo;
        out->write = true;
        is = SMS_CHEAT_PAR;
    } else if (shaped(s, len, "xxx-xxx") || shaped(s, len, "xxx-xxx-xxx")) {
        int d[11];
        for (size_t i = 0; i < len; i++) d[i] = s[i] == '-' ? 0 : hex(s[i]);
        /* ABC-DEF-GHI at s[0..2], s[4..6], s[8..10] */
        unsigned addr = ((unsigned)d[6] << 12 | (unsigned)d[2] << 8 | (unsigned)d[4] << 4 | (unsigned)d[5]) ^ 0xF000;
        if (addr >= 0xC000) return false; /* a read patch: ROM and cartridge RAM space */
        out->addr = (uint16_t)addr;
        out->value = (uint8_t)(d[0] << 4 | d[1]);
        if (len == 11) {
            unsigned gi = (unsigned)(d[8] << 4 | d[10]);
            out->compare = (uint8_t)(((gi >> 2 | gi << 6) & 0xFF) ^ 0xBA);
            out->has_compare = true;
        }
        is = SMS_CHEAT_GAME_GENIE;
    } else {
        return false;
    }
    if (type != SMS_CHEAT_AUTO && type != is) return false;
    *used = is;
    return true;
}

/* Reads a cheat's text, appending to codes (NULL: only checking) while *count < cap. Returns 0, or the first bad line
 * (1-based, blank lines counted; a text with no code at all: line 1); -1 = more codes than fit. */
static int read_text(const char *text, sms_cheat_type_t type, sms_code_t *codes, size_t *count, size_t cap,
                     sms_cheat_type_t *used) {
    int line = 1;
    bool any = false;
    sms_cheat_type_t first = type;
    const char *p = text;
    while (*p) {
        size_t len = strcspn(p, "\n+ \t\r");
        if (len) { /* (nothing between two separators is no code and no mistake) */
            sms_code_t c;
            sms_cheat_type_t got;
            if (!decode(p, len, type, &c, &got)) return line;
            if (!any) first = got; /* (auto reads each code as what it is; the cheat is named after its first) */
            any = true;
            if (codes) {
                if (*count >= cap) return -1;
                codes[(*count)++] = c;
            }
        }
        p += len;
        if (*p == '\n') line++;
        if (*p) p++;
    }
    if (!any) return 1;
    *used = first;
    return 0;
}

sms_cheat_type_t sms_cheat_check(const char *text, sms_cheat_type_t type, int *bad_line) {
    sms_cheat_type_t used = type;
    size_t count = 0;
    *bad_line = read_text(text, type, NULL, &count, 0, &used);
    return used;
}

sms_err_t sms_cheats_set(sms_t *s, const char *const *texts, const sms_cheat_type_t *types, size_t count) {
    size_t got = 0;
    s->ncheats = s->npatches = 0;
    for (size_t i = 0; i < count; i++) {
        sms_cheat_type_t used;
        if (read_text(texts[i], types[i], s->cheats, &got, SMS_MAX_CHEATS, &used) != 0) return SMS_ERR_CHEAT;
    }
    s->ncheats = got;
    for (size_t i = 0; i < got; i++) s->npatches += !s->cheats[i].write;
    return SMS_OK;
}

uint8_t sms_cheat_read(const sms_t *s, uint16_t addr, uint8_t v) {
    for (size_t i = 0; i < s->ncheats; i++) {
        const sms_code_t *c = &s->cheats[i];
        if (!c->write && c->addr == addr && (!c->has_compare || c->compare == v)) return c->value;
    }
    return v;
}

void sms_cheats_run(sms_t *s) {
    for (size_t i = 0; i < s->ncheats; i++) {
        const sms_code_t *c = &s->cheats[i];
        if (!c->write) continue;
        uint8_t *p;
        if (c->addr >= 0xC000) p = &s->ram[c->addr & (s->console == SMS_CONSOLE_SG ? 0x3FF : SMS_RAM_SIZE - 1)];
        else if (s->page_ram >> (c->addr >> 13) & 1) p = &s->page[c->addr >> 13][c->addr & 0x1FFF];
        else continue; /* the cartridge RAM is not mapped now */
        if ((c->has_compare && *p != c->compare) || *p == c->value) continue;
        *p = c->value;
        if (c->addr < 0xC000 && s->mapper.type != SMS_MAPPER_NONE) s->save_dirty = true;
    }
}
