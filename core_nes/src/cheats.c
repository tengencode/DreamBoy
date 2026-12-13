/* Cheats (spec §7.1). A cheat is its codes as text, one per line or separated by '+' or spaces:
 *
 * - Game Genie, 6 or 8 letters: the letter table and bit map of the NES Game Genie code format document the NESdev
 *   wiki's "Game Genie" page links (Benzene's nesgg.txt). The adapter sits on the CPU's bus and answers reads of
 *   one address in $8000-$FFFF with its value - the 8-letter form only while the cartridge's byte there equals the
 *   compare (so a code can hit one bank). The third letter's top bit only tells the adapter the code's length.
 * - Raw, hex AAAA:VV or AAAA?CC:VV (libretro's NES .cht form): at $0000-$1FFF and $6000-$7FFF the value is written
 *   at the end of every frame, straight into the memory (with a compare: only while the byte there is CC); at
 *   $8000-$FFFF a read patch like a Game Genie code.
 *
 * Cheats are the frontend's: no save state or rewind snapshot holds them. */
#include <string.h>

#include "nes_internal.h"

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

static int letter(char c) {
    static const char LETTERS[] = "APZLGITYEOXUKSVN";
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    const char *p = c ? strchr(LETTERS, c) : NULL;
    return p ? (int)(p - LETTERS) : -1;
}

/* One code (len characters, no spaces) into *out. false: not a code of this type. */
static bool decode(const char *s, size_t len, nes_cheat_type_t type, nes_code_t *out, nes_cheat_type_t *used) {
    bool raw = memchr(s, ':', len) != NULL;
    if (type != NES_CHEAT_AUTO && (type == NES_CHEAT_RAW) != raw) return false;
    memset(out, 0, sizeof *out);
    if (raw) {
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
        if (addr >= 0x2000 && addr < 0x6000) return false; /* registers: not memory a frame-end write may hit */
        out->addr = (uint16_t)addr;
        out->value = (uint8_t)value;
        out->compare = (uint8_t)compare;
    } else {
        int d[8];
        if (len != 6 && len != 8) return false;
        for (size_t i = 0; i < len; i++)
            if ((d[i] = letter(s[i])) < 0) return false;
        out->addr = (uint16_t)(0x8000 | (d[3] & 7) << 12 | (d[4] & 8) << 8 | (d[5] & 7) << 8 | (d[1] & 8) << 4 |
                               (d[2] & 7) << 4 | (d[3] & 8) | (d[4] & 7));
        out->value = (uint8_t)((d[0] & 8) << 4 | (d[1] & 7) << 4 | (d[0] & 7) | (d[len - 1] & 8));
        if (len == 8) {
            out->has_compare = true;
            out->compare = (uint8_t)((d[6] & 8) << 4 | (d[7] & 7) << 4 | (d[6] & 7) | (d[5] & 8));
        }
    }
    *used = raw ? NES_CHEAT_RAW : NES_CHEAT_GAME_GENIE;
    return true;
}

/* Reads a cheat's text, appending to codes (NULL: only checking) while *count < cap. Returns 0, or the first bad
 * line (1-based, blank lines counted; a text with no code at all: line 1); -1 = more codes than fit. */
static int read_text(const char *text, nes_cheat_type_t type, nes_code_t *codes, size_t *count, size_t cap,
                     nes_cheat_type_t *used) {
    int line = 1;
    bool any = false;
    nes_cheat_type_t first = type;
    const char *p = text;
    while (*p) {
        size_t len = strcspn(p, "\n+ \t\r");
        if (len) { /* (nothing between two separators is no code and no mistake) */
            nes_code_t c;
            nes_cheat_type_t got;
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

nes_cheat_type_t nes_cheat_check(const char *text, nes_cheat_type_t type, int *bad_line) {
    nes_cheat_type_t used = type;
    size_t count = 0;
    *bad_line = read_text(text, type, NULL, &count, 0, &used);
    return used;
}

nes_err_t nes_cheats_set(nes_t *n, const char *const *texts, const nes_cheat_type_t *types, size_t count) {
    size_t got = 0;
    n->ncheats = 0;
    for (size_t i = 0; i < count; i++) {
        nes_cheat_type_t used;
        if (read_text(texts[i], types[i], n->cheats, &got, NES_MAX_CHEATS, &used) != 0) return NES_ERR_CHEAT;
    }
    n->ncheats = got;
    return NES_OK;
}

uint8_t nes_cheat_read(const nes_t *n, uint16_t addr, uint8_t v) {
    for (size_t i = 0; i < n->ncheats; i++) {
        const nes_code_t *c = &n->cheats[i];
        if (c->addr == addr && (!c->has_compare || c->compare == v)) return c->value;
    }
    return v;
}

void nes_cheats_run(nes_t *n) {
    for (size_t i = 0; i < n->ncheats; i++) {
        const nes_code_t *c = &n->cheats[i];
        uint8_t *p;
        if (c->addr < 0x2000) p = &n->ram[c->addr & 0x7FF];
        else if (c->addr < 0x8000 && n->prg_ram) /* the bank mapped now, whatever the RAM's enable bits say */
            p = &n->prg_ram[nes_mmc6(n) ? c->addr & 0x3FFu : n->ram_map + (c->addr & 0x1FFFu)];
        else continue;
        if ((c->has_compare && *p != c->compare) || *p == c->value) continue;
        *p = c->value;
        if (c->addr >= 0x6000) n->save_dirty = true;
    }
}
