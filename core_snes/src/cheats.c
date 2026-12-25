/* Cheats (spec §7.1), in the forms libretro's SNES cheat files use, plus raw codes. A cheat is its codes as text,
 * one per line or separated by '+' or spaces; 256 codes at most in all:
 *
 * - Pro Action Replay, AAAAAAVV (8 hex digits): in WRAM ($7E0000-$7FFFFF and its $00-$3F / $80-$BF:$0000-$1FFF
 *   mirror) the value VV is written there at the end of every frame; anywhere else it patches what is read there.
 * - Game Genie, XXXX-XXXX: the SNES Game Genie's letters DF4709156BC8A23E stand for the hex digits 0-F; the first two
 *   are the value, the other six an address whose bits come scrambled: the 24 bits ijklqrst opabcduv wxefghmn are
 *   the address abcdefgh ijklmnop qrstuvwx (fullsnes, "SNES Cheat Devices - Game Genie"). Always a read patch.
 * - Raw, hex AAAAAA:VV or AAAAAA?CC:VV: in WRAM a write each frame (the compare form only while the byte reads CC),
 *   anywhere else a read patch (the compare form only while the byte there is CC).
 *
 * A read patch changes the byte the address reads, through every address that reads that same byte (a ROM byte's
 * mirrors), for the CPU and for DMA. The pages holding a patched byte are marked (snes_cheats_map) so other reads
 * cost nothing. Codes with placeholders such as ?? are not codes. Cheats are the frontend's: no save state or rewind
 * snapshot holds them; loading another ROM drops them. */
#include <string.h>

#include "snes_internal.h"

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

/* The cartridge chip's RAM for a bus address, or NULL: a code there is a write each frame, as in WRAM, so the chip's
 * processor reads it too. Super FX: its RAM at $70-$71 / $F0-$F1 and the $6000-$7FFF window (the CPU's page may be the
 * GSU's at that moment). SA-1: BW-RAM at $40-$4F and the $6000-$7FFF window (the block BMAPS names when the frame
 * ends), I-RAM at $3000-$37FF of the system banks; the write protection is not asked. */
static uint8_t *chip_ram_at(snes_t *s, uint32_t a) {
    unsigned b = a >> 16, off = a & 0xFFFF;
    bool window = !(b & 0x40) && off >= 0x6000 && off < 0x8000;
    if (s->coproc == SNES_COPROC_SA1) {
        if (!(b & 0x40) && off >= 0x3000 && off < 0x3800) return &s->sa1.iram[off & 0x7FF];
        if (!s->sram) return NULL;
        if (b >= 0x40 && b < 0x50) return &s->sram[((b & 0xFu) << 16 | off) & s->sram_mask];
        return window ? &s->sram[((s->sa1.bmaps & 0x1Fu) << 13 | (off & 0x1FFF)) & s->sram_mask] : NULL;
    }
    if (s->coproc != SNES_COPROC_GSU || !s->sram) return NULL;
    if ((b & 0x7F) == 0x70 || (b & 0x7F) == 0x71) return &s->sram[((b & 1u) << 16 | off) & s->sram_mask];
    return window ? &s->sram[(off & 0x1FFF) & s->sram_mask] : NULL;
}

/* WRAM's place for a bus address, or -1 when it is not WRAM. */
static long wram_at(uint32_t a) {
    unsigned b = a >> 16, off = a & 0xFFFF;
    if (b == 0x7E || b == 0x7F) return (long)(a - 0x7E0000);
    if (!(b & 0x40) && off < 0x2000) return off;
    return -1;
}

static bool decode_raw(const char *s, size_t len, snes_code_t *out) {
    unsigned addr, value, compare = 0;
    size_t i = hexes(s, len, 6, &addr), k;
    if (i != 6) return false;
    if (i < len && s[i] == '?') {
        if ((k = hexes(s + i + 1, len - i - 1, 2, &compare)) != 2) return false;
        i += k + 1;
        out->has_compare = true;
    }
    if (i >= len || s[i] != ':') return false;
    if ((k = hexes(s + i + 1, len - i - 1, 2, &value)) != 2 || i + 1 + k != len) return false;
    out->addr = addr, out->value = (uint8_t)value, out->compare = (uint8_t)compare;
    return true;
}

static bool decode_genie(const char *s, size_t len, snes_code_t *out) {
    static const char letters[] = "DF4709156BC8A23E";
    /* for each address bit, most significant first: the scrambled bit it comes from (most significant first) */
    static const uint8_t from[24] = {10, 11, 12, 13, 18, 19, 20, 21, 0, 1, 2, 3, 22, 23, 8, 9, 4, 5, 6, 7, 14, 15, 16, 17};
    if (len != 9 || s[4] != '-') return false;
    uint32_t v = 0;
    for (size_t i = 0; i < 9; i++) {
        if (i == 4) continue;
        char c = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];
        const char *p = c ? strchr(letters, c) : NULL;
        if (!p) return false;
        v = v << 4 | (uint32_t)(p - letters);
    }
    uint32_t addr = 0;
    for (int i = 0; i < 24; i++) addr = addr << 1 | (v >> (23 - from[i]) & 1);
    out->addr = addr, out->value = (uint8_t)(v >> 24);
    return true;
}

/* One code (len characters, no spaces) into *out. false: not a code of this type. */
static bool decode(const char *s, size_t len, snes_cheat_type_t type, snes_code_t *out, snes_cheat_type_t *used) {
    memset(out, 0, sizeof *out);
    snes_cheat_type_t is;
    unsigned v;
    if (memchr(s, ':', len)) {
        if (!decode_raw(s, len, out)) return false;
        is = SNES_CHEAT_RAW;
    } else if (len == 8 && hexes(s, len, 8, &v) == 8) {
        out->addr = v >> 8, out->value = (uint8_t)v;
        is = SNES_CHEAT_PAR;
    } else if (decode_genie(s, len, out)) {
        is = SNES_CHEAT_GAME_GENIE;
    } else {
        return false;
    }
    if (type != SNES_CHEAT_AUTO && type != is) return false;
    out->genie = is == SNES_CHEAT_GAME_GENIE;
    out->write = !out->genie && wram_at(out->addr) >= 0;
    *used = is;
    return true;
}

/* Reads a cheat's text, appending to codes (NULL: only checking) while *count < cap. Returns 0, or the first bad line
 * (1-based, blank lines counted; a text with no code at all: line 1); -1 = more codes than fit. */
static int read_text(const char *text, snes_cheat_type_t type, snes_code_t *codes, size_t *count, size_t cap,
                     snes_cheat_type_t *used) {
    int line = 1;
    bool any = false;
    snes_cheat_type_t first = type;
    const char *p = text;
    while (*p) {
        size_t len = strcspn(p, "\n+ \t\r");
        if (len) {
            snes_code_t c;
            snes_cheat_type_t got;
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

snes_cheat_type_t snes_cheat_check(const char *text, snes_cheat_type_t type, int *bad_line) {
    snes_cheat_type_t used = type;
    size_t count = 0;
    *bad_line = text ? read_text(text, type, NULL, &count, 0, &used) : 1;
    return used;
}

snes_err_t snes_cheats_set(snes_t *s, const char *const *texts, const snes_cheat_type_t *types, size_t count) {
    size_t got = 0;
    snes_err_t err = SNES_OK;
    for (size_t i = 0; i < count && err == SNES_OK; i++) {
        snes_cheat_type_t used;
        if (!texts[i] || read_text(texts[i], types[i], s->cheats, &got, SNES_MAX_CHEATS, &used) != 0) err = SNES_ERR_CHEAT;
    }
    s->ncheats = err == SNES_OK ? (uint16_t)got : 0;
    for (size_t i = 0; i < s->ncheats; i++) /* the cartridge decides: a chip's RAM is written, not patched */
        if (!s->cheats[i].genie && chip_ram_at(s, s->cheats[i].addr)) s->cheats[i].write = true;
    if (s->rom) snes_bus_map(s); /* the read patches' pages */
    return err;
}

/* Marks every page of a table that reads a patched byte (by the byte's place in memory; a patch on something that is
 * not memory, by its address, in the CPU's table only). */
static void mark(snes_t *s, snes_page_t *page, const snes_page_t *plain, bool by_address) {
    for (size_t i = 0; i < s->ncheats; i++) {
        const snes_code_t *c = &s->cheats[i];
        if (c->write) continue;
        for (unsigned n = 0; n < 2048; n++) {
            const snes_page_t *pg = &plain[n];
            bool here = c->ptr ? pg->p && c->ptr >= pg->p && c->ptr <= pg->p + pg->mask : by_address && n == c->addr >> 13;
            if (here) page[n] = (snes_page_t){NULL, 0, SNES_PG_CHEAT};
        }
    }
}

/* After the memory map is built: each read patch's byte, and every page that reads it, marked - in the CPU's map
 * and, on an SA-1 cartridge, in the SA-1's (so a ROM code changes what both processors read). */
void snes_cheats_map(snes_t *s) {
    memcpy(s->cheat_page, s->page, sizeof s->page);
    for (size_t i = 0; i < s->ncheats; i++) {
        snes_code_t *c = &s->cheats[i];
        const snes_page_t *own = &s->cheat_page[c->addr >> 13];
        if (!c->write) c->ptr = own->p ? own->p + (c->addr & own->mask) : NULL;
    }
    mark(s, s->page, s->cheat_page, true);
    if (s->coproc != SNES_COPROC_SA1) return;
    memcpy(s->sa1_cheat_page, s->sa1_page, sizeof s->sa1_page);
    mark(s, s->sa1_page, s->sa1_cheat_page, false);
}

uint8_t snes_cheat_patch(const snes_t *s, const uint8_t *at, uint32_t a, uint8_t v) {
    for (size_t i = 0; i < s->ncheats; i++) {
        const snes_code_t *c = &s->cheats[i];
        if (c->write || (c->ptr ? c->ptr != at : c->addr != a)) continue;
        if (!c->has_compare || c->compare == v) return c->value;
    }
    return v;
}

uint8_t snes_cheat_read(const snes_t *s, uint32_t a, uint8_t v) {
    const snes_page_t *pg = &s->cheat_page[a >> 13];
    return snes_cheat_patch(s, pg->p ? pg->p + (a & pg->mask) : NULL, a, v);
}

void snes_cheats_run(snes_t *s) {
    for (size_t i = 0; i < s->ncheats; i++) {
        const snes_code_t *c = &s->cheats[i];
        if (!c->write) continue;
        long at = wram_at(c->addr);
        uint8_t *p = at >= 0 ? &s->wram[at] : chip_ram_at(s, c->addr);
        if (!c->has_compare || *p == c->compare) *p = c->value;
    }
}
