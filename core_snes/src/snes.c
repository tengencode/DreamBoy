#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "rewind_ring.h"
#include "snes_internal.h"

snes_t *snes_create(void) {
    return calloc(1, sizeof(snes_t));
}

void snes_destroy(snes_t *s) {
    if (!s) return;
    rewind_ring_free(s->rewind);
    snes_cart_free(s);
    free(s);
}

snes_err_t snes_load_rom(snes_t *s, const uint8_t *rom, size_t size) {
    snes_err_t err = snes_cart_load(s, rom, size);
    if (err != SNES_OK) return err;
    s->save_dirty = false;
    s->ncheats = 0; /* another game: its cheats go */
    snes_reset(s);
    snes_rewind_configure(s, s->rewind_budget, s->rewind_interval); /* rewind set up before the first game */
    return SNES_OK;
}

void snes_reset(snes_t *s) {
    if (!s->rom) return;
    rewind_ring_clear(s->rewind);
    /* Power-on memory: a fixed pattern, the same every time (spec §5.2). WRAM is $55; sound RAM, VRAM, CGRAM and
     * OAM $00. */
    memset(s->wram, 0x55, sizeof s->wram);
    memset(s->fb, 0, sizeof s->fb);
    s->clock = 0;
    s->mdr = 0;
    s->memsel = false;
    s->wmadd = 0;
    s->cyc = 0;
    memset(&s->cpu, 0, sizeof s->cpu);
    s->cpu.s = 0x01FF;
    memset(&s->io, 0, sizeof s->io);
    memset(&s->dma, 0, sizeof s->dma);
    for (int i = 0; i < 8; i++) { /* every $43xx register powers on $FF (fullsnes) */
        snes_dma_ch_t *c = &s->dma.ch[i];
        c->dmap = c->bbad = c->a1b = c->dasb = c->ntrl = c->unused = 0xFF;
        c->a1t = c->das = c->a2a = 0xFFFF;
    }
    memset(&s->dsp1, 0, sizeof s->dsp1);
    s->io.wrio = s->io.wrmpya = 0xFF; /* power-on values (fullsnes) */
    s->io.wrdiv = 0xFFFF;
    s->io.htime = s->io.vtime = 0x1FF;
    snes_ppu_reset(s);
    snes_apu_reset(s);
    snes_timing_reset(s);
    if (s->coproc) snes_coproc_reset(s);
    snes_bus_map(s);
    snes_cpu_reset(s);
}

void snes_run_frame(snes_t *s) {
    if (!s->rom) return;
    s->io.frame_ready = false;
    while (!s->io.frame_ready) snes_cpu_run(s); /* each turn runs an instruction or skips to an event */
    snes_cheats_run(s);
    snes_apu_run(s);
    if (s->coproc) snes_coproc_run(s, s->clock);
    snes_rewind_after_frame(s);
}

/* The pad's bits in the order it sends them (fullsnes, "SNES Controllers"): B Y Select Start Up Down Left Right
 * A X L R, then four 0s. */
void snes_set_keys(snes_t *s, uint16_t pressed) {
    static const uint16_t order[12] = {SNES_KEY_B,  SNES_KEY_Y,    SNES_KEY_SELECT, SNES_KEY_START,
                                       SNES_KEY_UP, SNES_KEY_DOWN, SNES_KEY_LEFT,   SNES_KEY_RIGHT,
                                       SNES_KEY_A,  SNES_KEY_X,    SNES_KEY_L,      SNES_KEY_R};
    uint16_t v = 0;
    for (int i = 0; i < 12; i++)
        if (pressed & order[i]) v |= (uint16_t)(0x8000u >> i);
    s->pad = v;
}

const uint16_t *snes_framebuffer(const snes_t *s) {
    return s->fb;
}

const uint8_t *snes_wram(const snes_t *s) {
    return s->wram;
}

uint32_t snes_rom_crc32(const snes_t *s) {
    return s->crc32;
}

const char *snes_title(const snes_t *s) {
    return s->cart.title;
}

void snes_set_tv(snes_t *s, snes_tv_t tv) {
    s->tv = tv == SNES_PAL ? SNES_PAL : SNES_NTSC;
}

snes_tv_t snes_tv(const snes_t *s) {
    return s->tv;
}

/* SNESdev wiki, "Timing": 1,364 master clocks a line; NTSC 262 lines with one line 4 clocks short every other frame
 * (357,366 clocks a frame on average), PAL 312 lines. */
double snes_fps(const snes_t *s) {
    return s->tv == SNES_PAL ? (double)SNES_PAL_MASTER_HZ / (312 * 1364)
                             : (double)SNES_NTSC_MASTER_HZ / (262 * 1364 - 2);
}

/* Spec §5.11, the name: the NES's rule (nes_timing_auto). A European region tag inside (...) or [...] (groups split
 * on commas, any case) makes it PAL, unless any group also names a 60 Hz region. One-letter tags count only in
 * capitals: "[a]", "[f]" are dump flags (alternate, fixed), not Australia or France. */
static const char *const europe_tags[] = {
    "Europe", "E", "PAL", "Australia", "A", "Germany", "G", "France", "F", "Spain", "S", "Italy", "I", "Sweden",
    "Sw", "Netherlands", "Scandinavia", "UK", "Denmark", "Finland", "Norway", "Portugal", "Greece", "Austria",
    "Switzerland",
};
static const char *const ntsc_tags[] = {"USA", "U", "Japan", "J", "World", "Brazil", "Korea", "Canada"};

static bool tag_in(const char *tag, size_t len, const char *const *list, size_t count) {
    if (len == 1 && !(*tag >= 'A' && *tag <= 'Z')) return false;
    for (size_t i = 0; i < count; i++) {
        size_t k = 0;
        while (k < len && list[i][k] && tolower((unsigned char)tag[k]) == tolower((unsigned char)list[i][k])) k++;
        if (k == len && !list[i][k]) return true;
    }
    return false;
}

static snes_tv_t tv_from_name(const char *name) {
    bool europe = false, ntsc = false;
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
            if (tag_in(t, len, europe_tags, sizeof europe_tags / sizeof europe_tags[0])) europe = true;
            else if (tag_in(t, len, ntsc_tags, sizeof ntsc_tags / sizeof ntsc_tags[0])) ntsc = true;
            t = e + 1;
        }
        p = end;
    }
    return europe && !ntsc ? SNES_PAL : SNES_NTSC;
}

/* The header's country byte (SNESdev wiki, "ROM header"): $02-$0C are European countries, $11 Australia; the rest
 * (Japan, the USA, Korea, Canada, Brazil's 60 Hz consoles, ...) are NTSC. */
snes_tv_t snes_tv_auto(const uint8_t *rom, size_t size, const char *name) {
    snes_cart_info_t info;
    if (snes_cart_header(rom, size, &info))
        return (info.country >= 0x02 && info.country <= 0x0C) || info.country == 0x11 ? SNES_PAL : SNES_NTSC;
    return tv_from_name(name);
}
