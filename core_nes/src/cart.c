/* The cartridge: the iNES / NES 2.0 header, the ROM and RAM buffers, the TV system from the header or the name,
 * and the CPU's view of the cartridge ($4020-$FFFF). */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "nes_internal.h"

#define MAX_FILE (16u * 1024 * 1024)

static uint32_t crc32_of(const uint8_t *data, size_t size) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

static bool supported(unsigned mapper) {
    switch (mapper) {
    case 0: case 1: case 2: case 3: case 4: case 7: case 11: case 30: case 34: case 66: case 71: return true;
    default: return false;
    }
}

static bool is_nes2(const uint8_t *h) {
    return (h[7] & 0x0C) == 0x08;
}

/* A NES 2.0 ROM size: bank count (byte 9's nibble as its high bits) times unit, or, nibble 0xF, the exponent form
 * 2^E * (MM * 2 + 1) from lsb = EEEEEEMM. Anything over the largest file comes back as UINT64_MAX. */
static uint64_t nes2_rom_size(uint8_t lsb, uint8_t nibble, uint32_t unit) {
    if (nibble != 0xF) return ((uint64_t)nibble << 8 | lsb) * unit;
    if ((lsb >> 2) > 24) return UINT64_MAX;
    return ((uint64_t)1 << (lsb >> 2)) * (uint64_t)((lsb & 3) * 2 + 1);
}

static uint32_t shift_size(unsigned count) { /* NES 2.0 RAM sizes: 64 << count, 0 = none */
    return count ? 64u << count : 0;
}

static uint32_t pow2_at_least(uint32_t v, uint32_t min) {
    uint32_t p = min;
    while (p < v) p <<= 1;
    return p;
}

void nes_cart_free(nes_t *n) {
    free(n->info.prg);
    free(n->info.chr);
    free(n->prg_ram);
    free(n->chr_ram);
    n->info.prg = n->info.chr = n->prg_ram = n->chr_ram = NULL;
}

nes_err_t nes_cart_load(nes_t *n, const uint8_t *rom, size_t size) {
    if (!rom || size < 16 || size > MAX_FILE || memcmp(rom, "NES\x1A", 4)) return NES_ERR_ROM;
    const uint8_t *h = rom;
    cart_info_t c = {0};
    c.nes2 = is_nes2(h);
    /* An old header with anything in byte 7's flag bits or bytes 12-15 was signed by a tool: its byte 7 is junk. */
    bool junk = !c.nes2 && ((h[7] & 0x0C) || h[12] || h[13] || h[14] || h[15]);
    c.mapper = (uint16_t)(h[6] >> 4 | (junk ? 0 : h[7] & 0xF0));
    c.battery = h[6] & 0x02;
    c.trainer = h[6] & 0x04;
    c.mirroring = (h[6] & 0x08) ? MIRROR_FOUR : (h[6] & 0x01) ? MIRROR_V : MIRROR_H;
    uint64_t prg, chr;
    if (c.nes2) {
        c.mapper |= (uint16_t)((h[8] & 0x0F) << 8);
        c.submapper = h[8] >> 4;
        prg = nes2_rom_size(h[4], h[9] & 0x0F, 0x4000);
        chr = nes2_rom_size(h[5], h[9] >> 4, 0x2000);
        c.prg_ram_size = shift_size(h[10] & 0x0F);
        c.nvram_size = shift_size(h[10] >> 4);
        c.chr_ram_size = shift_size(h[11] & 0x0F) + shift_size(h[11] >> 4);
        c.timing_field = h[12] & 3;
    } else {
        prg = h[4] * 0x4000u;
        chr = h[5] * 0x2000u;
        if (c.battery) c.nvram_size = 0x2000;
        else c.prg_ram_size = 0x2000;
    }
    size_t start = 16 + (c.trainer ? 512 : 0);
    if (size < start || prg == 0 || prg % 0x2000 || chr % 0x400 || prg > size || chr > size ||
        prg + chr > size - start)
        return NES_ERR_ROM;
    if (!supported(c.mapper)) return NES_ERR_UNSUPPORTED_CART;
    if (c.mapper == 30) { /* UNROM 512: flags 6 bit 3 without bit 0 is one screen, picked by the chip */
        if ((h[6] & 0x09) == 0x08) c.mirroring = MIRROR_SINGLE0;
        if (!c.nes2) c.chr_ram_size = 0x8000; /* iNES: 32 KiB CHR-RAM */
    }
    c.prg_size = (uint32_t)prg;
    c.chr_size = (uint32_t)chr;
    /* RAM the CPU or the picture chip sees through 8 KiB windows is at least 8 KiB, so no window reads past it. */
    c.chr_ram_size = chr ? 0 : pow2_at_least(c.chr_ram_size, 0x2000);
    uint32_t ram_len = (c.prg_ram_size + c.nvram_size || c.trainer)
                           ? pow2_at_least(c.prg_ram_size + c.nvram_size, 0x2000) : 0;
    c.prg = malloc(c.prg_size);
    c.chr = chr ? malloc(c.chr_size) : NULL;
    uint8_t *prg_ram = ram_len ? calloc(1, ram_len) : NULL;
    uint8_t *chr_ram = c.chr_ram_size ? calloc(1, c.chr_ram_size) : NULL;
    if (!c.prg || (chr && !c.chr) || (ram_len && !prg_ram) || (c.chr_ram_size && !chr_ram)) {
        free(c.prg);
        free(c.chr);
        free(prg_ram);
        free(chr_ram);
        return NES_ERR_NOMEM;
    }
    memcpy(c.prg, rom + start, c.prg_size);
    if (chr) memcpy(c.chr, rom + start + c.prg_size, c.chr_size);
    if (c.trainer) memcpy(prg_ram + 0x1000, rom + 16, 512); /* at $7000 */
    c.crc32 = crc32_of(rom, size);
    nes_cart_free(n);
    n->info = c;
    n->prg_ram = prg_ram;
    n->prg_ram_len = ram_len;
    n->chr_ram = chr_ram;
    return NES_OK;
}

uint8_t nes_cart_read(const nes_t *n, uint16_t addr, uint8_t open_bus) {
    if (!n->info.prg) return open_bus; /* no game loaded */
    if (addr >= 0x8000) return n->info.prg[n->prg_map[addr >> 13 & 3] + (addr & 0x1FFF)];
    if (addr >= 0x6000 && nes_mmc6(n)) return nes_mmc6_read(n, addr, open_bus);
    if (addr >= 0x6000 && n->prg_ram && n->ram_on) return n->prg_ram[n->ram_map + (addr & 0x1FFF)];
    return open_bus;
}

void nes_cart_write(nes_t *n, uint16_t addr, uint8_t v) {
    if (addr >= 0x6000 && addr < 0x8000 && nes_mmc6(n)) {
        nes_mmc6_write(n, addr, v);
    } else if (addr >= 0x6000 && addr < 0x8000 && n->prg_ram && n->ram_on && !n->ram_ro) {
        n->prg_ram[n->ram_map + (addr & 0x1FFF)] = v;
        n->save_dirty = true;
    }
    nes_mapper_write(n, addr, v);
}

/* The save file: the whole PRG-RAM buffer of a battery cartridge (the MMC6's 1 KiB is its first KiB). */
size_t nes_save_size(const nes_t *n) {
    return n->info.battery && n->prg_ram ? n->prg_ram_len : 0;
}

size_t nes_save_write(const nes_t *n, uint8_t *buf, size_t cap) {
    size_t size = nes_save_size(n);
    if (!size || !buf || cap < size) return 0;
    memcpy(buf, n->prg_ram, size);
    return size;
}

void nes_save_read(nes_t *n, const uint8_t *data, size_t size) {
    size_t ram = nes_save_size(n);
    if (!ram) return;
    size_t fits = !data ? 0 : size < ram ? size : ram;
    if (fits) memcpy(n->prg_ram, data, fits);
    memset(n->prg_ram + fits, 0, ram - fits);
}

int nes_save_dirty(nes_t *n) {
    int dirty = n->save_dirty && nes_save_size(n);
    n->save_dirty = false;
    return dirty;
}

uint8_t nes_cart_chr_read(const nes_t *n, uint16_t addr) {
    const uint8_t *chr = n->info.chr_size ? n->info.chr : n->chr_ram;
    return chr ? chr[n->chr_map[addr >> 10 & 7] + (addr & 0x3FF)] : 0;
}

void nes_cart_chr_write(nes_t *n, uint16_t addr, uint8_t v) {
    if (!n->info.chr_size && n->chr_ram) n->chr_ram[n->chr_map[addr >> 10 & 7] + (addr & 0x3FF)] = v;
}

/* Spec §5.6, the name: a European region tag inside (...) or [...] (groups split on commas, any case) makes it PAL,
 * unless any group also names a 60 Hz region. Language-only groups such as "(Fr, De)" match neither list. One-letter
 * tags count only in capitals: "[a]", "[f]" are dump flags (alternate, fixed), not Australia or France. */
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

static nes_timing_t timing_from_name(const char *name) {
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
    return europe && !ntsc ? NES_PAL : NES_NTSC;
}

nes_timing_t nes_timing_auto(const uint8_t *rom, size_t size, const char *name) {
    if (rom && size >= 16 && !memcmp(rom, "NES\x1A", 4) && is_nes2(rom)) return (rom[12] & 3) == 1 ? NES_PAL : NES_NTSC;
    return timing_from_name(name);
}
