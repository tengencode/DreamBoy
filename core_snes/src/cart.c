/* The cartridge: sizes, the copier header, the CRC, mirroring, where the internal header is and what it says.
 * Sources: SNESdev wiki, "ROM header" and "Memory map"; fullsnes, "SNES Cartridge ROM Header". */
#include <stdlib.h>
#include <string.h>

#include "snes_internal.h"

static uint32_t crc32_of(const uint8_t *data, size_t size) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

/* The four places an internal header can be, in the order that wins a tie. Each is the file offset that bank $00's
 * $FFC0 reads in that layout. */
static const struct {
    uint32_t at;
    snes_map_t map;
} places[4] = {
    {0x7FC0, SNES_MAP_LOROM},
    {0xFFC0, SNES_MAP_HIROM},
    {0x40FFC0, SNES_MAP_EXHIROM},
    {0x407FC0, SNES_MAP_EXLOROM},
};

/* Offsets inside the 64-byte block at a place ($FFC0 = 0); the title is its first 21 bytes. */
enum { H_MAP = 0x15, H_CHIP = 0x16, H_ROM = 0x17, H_RAM = 0x18, H_COUNTRY = 0x19, H_DEV = 0x1A, H_COMPLEMENT = 0x1C,
       H_CHECKSUM = 0x1E, H_RESET = 0x3C, H_EXP_RAM = -3 /* $FFBD, in the extended header when H_DEV is $33 */ };

static unsigned rd16(const uint8_t *p) {
    return p[0] | p[1] << 8;
}

static bool map_fits(snes_map_t map, uint8_t byte) {
    switch (byte & 0x0F) {
    case 0:
    case 2: return map == SNES_MAP_LOROM || map == SNES_MAP_EXLOROM;
    case 3: return map == SNES_MAP_LOROM; /* SA-1 boards keep their header at the LoROM place */
    case 1: return map == SNES_MAP_HIROM;
    case 5: return map == SNES_MAP_EXHIROM;
    default: return false;
    }
}

static bool pair_ok(const uint8_t *h) {
    return (rd16(h + H_COMPLEMENT) ^ rd16(h + H_CHECKSUM)) == 0xFFFF;
}

/* How much the block at place i looks like a real header. Careless homebrew leaves the checksum pair 0, so no one
 * test decides. */
static int score(const uint8_t *rom, size_t size, int i) {
    static const uint8_t first_ops[] = {0x78, 0x18, 0x5C, 0xC2, 0xE2, 0x4C, 0x9C, 0xA9, 0x20, 0x22, 0x4B, 0x8B};
    const uint8_t *h = rom + places[i].at;
    int sc = 0;
    if (pair_ok(h)) sc += 4;
    if (map_fits(places[i].map, h[H_MAP])) sc += 2;
    if (h[H_ROM] >= 8 && h[H_ROM] <= 13 && (size_t)0x400 << h[H_ROM] >= size) sc += 1;
    unsigned reset = rd16(h + H_RESET);
    if (reset >= 0x8000) {
        sc += 2;
        size_t target = (places[i].at & ~0x7FFFu) + reset - 0x8000; /* bank $00's $8000 in this layout */
        if (target < size && memchr(first_ops, rom[target], sizeof first_ops)) sc += 1;
    }
    bool text = true;
    for (int k = 0; k < 21; k++) text &= !h[k] || (h[k] >= 0x20 && h[k] <= 0x7E);
    return sc + text;
}

/* 1 KiB << byte, 0 for none, at most 1 << max_log2 bytes. */
static uint32_t ram_bytes(uint8_t byte, int max_log2) {
    return byte ? 1u << (byte > max_log2 - 10 ? max_log2 : byte + 10) : 0;
}

bool snes_cart_parse(const uint8_t *rom, size_t size, snes_cart_info_t *out) {
    memset(out, 0, sizeof *out);
    if (!rom || size < SNES_MIN_ROM || size > SNES_MAX_ROM) return false;
    int best = 0, best_score = -1;
    for (int i = 0; i < 4; i++) {
        if (places[i].at + 0x40 > size) continue;
        int sc = score(rom, size, i);
        if (sc > best_score) best = i, best_score = sc;
    }
    const uint8_t *h = rom + places[best].at;
    uint8_t map = h[H_MAP], chip = h[H_CHIP], lo = chip & 0x0F;
    out->map = places[best].map;
    out->header_at = places[best].at;
    out->fastrom = map & 0x10;
    out->pair_ok = pair_ok(h);
    out->country = h[H_COUNTRY];
    /* The chip byte: low nibble 0-2 ROM / RAM / RAM + battery, 3 and up a coprocessor that the high nibble names;
     * $x5, $x6 and $1A (Super FX 2) have a battery (fullsnes, "Chipset"). */
    out->battery = lo == 2 || lo == 5 || lo == 6 || chip == 0x1A;
    if (lo < 3) out->chip = SNES_CHIP_NONE;
    else if (chip >> 4 == 0) out->chip = SNES_CHIP_DSP1;
    else if (chip >> 4 == 1) out->chip = SNES_CHIP_SUPERFX;
    else if (chip >> 4 == 3 && (map & 0x0F) == 3) out->chip = SNES_CHIP_SA1;
    else out->chip = SNES_CHIP_OTHER;
    /* Super FX boards: the expansion-RAM byte, 32 KiB without one (spec §5.6), at most 128 KiB (banks $70-$71);
     * SA-1 boards up to 256 KiB (fullsnes, "SNES Cart GSU-n Memory Map"; VitorVilela7's SA-1 doc). */
    if (out->chip == SNES_CHIP_SUPERFX)
        out->ram_size = h[H_DEV] == 0x33 ? ram_bytes(h[H_EXP_RAM], 17) : 0x8000;
    else
        out->ram_size = ram_bytes(h[H_RAM], out->chip == SNES_CHIP_SA1 ? 18 : 17);
    out->gsu2 = out->chip == SNES_CHIP_SUPERFX && chip == 0x15; /* $13, $14 and $1A are the first generation */
    memcpy(out->title, h, 21);
    for (int k = 21; k > 0 && (out->title[k] == 0 || out->title[k] == ' '); k--) out->title[k] = 0;
    if (out->title[0] == ' ') out->title[0] = 0;
    return true;
}

/* A copier header: 512 bytes more than a whole number of 8 KiB (rcheevos' rule, spec §5.6). */
static size_t copier_skip(size_t size) {
    return size % 0x2000 == 512 ? 512 : 0;
}

bool snes_cart_header(const uint8_t *rom, size_t size, snes_cart_info_t *out) {
    size_t skip = rom ? copier_skip(size) : 0;
    if (!snes_cart_parse(rom ? rom + skip : NULL, size - skip, out)) return false;
    return out->pair_ok && map_fits(out->map, rom[skip + out->header_at + H_MAP]);
}

bool snes_header_valid(const uint8_t *rom, size_t size) {
    snes_cart_info_t info;
    return snes_cart_header(rom, size, &info);
}

static size_t pow2_ceil(size_t n) {
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

/* A size that is not a power of two: the largest power of two, then the rest repeated up to the next power of two,
 * the rest itself mirrored the same way (SNESdev wiki, "ROM header"). buf holds pow2_ceil(len) bytes. */
static void mirror(uint8_t *buf, size_t len) {
    size_t cap = pow2_ceil(len);
    if (len == cap) return;
    size_t half = cap / 2, rest = pow2_ceil(len - half);
    mirror(buf + half, len - half);
    for (size_t at = half + rest; at < cap; at += rest) memcpy(buf + at, buf + half, rest);
}

/* DSP-2, DSP-3 and DSP-4 carts carry DSP-1's chip bytes: their CRC-32s without a copier header (numbers from the
 * No-Intro list), refused until a core has those chips. */
static const uint32_t other_dsp_crcs[] = {0x7A1BA194, 0xAA79FA33, 0x4DC3D903, 0xB9B9DF06, 0x493FDB13, 0xA20BE998};

/* The save file: the cartridge RAM when the header says it has a battery. */
size_t snes_save_size(const snes_t *s) {
    return s->sram && s->cart.battery ? s->sram_mask + 1u : 0;
}

size_t snes_save_write(const snes_t *s, uint8_t *buf, size_t cap) {
    size_t n = snes_save_size(s);
    if (!n || !buf || cap < n) return 0;
    memcpy(buf, s->sram, n);
    return n;
}

void snes_save_read(snes_t *s, const uint8_t *data, size_t size) {
    size_t n = snes_save_size(s);
    if (!n) return;
    size_t k = data && size < n ? size : data ? n : 0; /* forgiving: what fits, the rest $FF */
    if (k) memcpy(s->sram, data, k);
    memset(s->sram + k, 0xFF, n - k);
}

int snes_save_dirty(snes_t *s) {
    bool d = s->save_dirty;
    s->save_dirty = false;
    return d;
}

void snes_cart_free(snes_t *s) {
    free(s->rom);
    free(s->sram);
    s->rom = s->sram = NULL;
    s->rom_size = s->rom_mask = s->sram_mask = 0;
}

snes_err_t snes_cart_load(snes_t *s, const uint8_t *rom, size_t size) {
    if (!rom) return SNES_ERR_ROM;
    size_t skip = copier_skip(size), len = size - skip;
    snes_cart_info_t info;
    if (!snes_cart_parse(rom + skip, len, &info)) return SNES_ERR_ROM;
    if (info.chip != SNES_CHIP_NONE && info.chip != SNES_CHIP_DSP1 && info.chip != SNES_CHIP_SUPERFX)
        return SNES_ERR_UNSUPPORTED_CART; /* the SA-1 comes in the 21b plan's Task 7 */
    uint32_t crc = crc32_of(rom, size);
    if (info.chip == SNES_CHIP_DSP1) {
        uint32_t bare = skip ? crc32_of(rom + skip, len) : crc;
        for (size_t i = 0; i < sizeof other_dsp_crcs / sizeof other_dsp_crcs[0]; i++)
            if (bare == other_dsp_crcs[i]) return SNES_ERR_UNSUPPORTED_CART;
    }
    size_t cap = pow2_ceil(len);
    uint8_t *image = malloc(cap), *sram = info.ram_size ? malloc(info.ram_size) : NULL;
    if (!image || (info.ram_size && !sram)) {
        free(image);
        free(sram);
        return SNES_ERR_NOMEM;
    }
    memcpy(image, rom + skip, len);
    mirror(image, len);
    if (sram) memset(sram, 0xFF, info.ram_size);
    snes_cart_free(s);
    s->rom = image;
    s->rom_size = (uint32_t)len;
    s->rom_mask = (uint32_t)cap - 1;
    s->sram = sram;
    s->sram_mask = info.ram_size ? info.ram_size - 1 : 0;
    s->crc32 = crc;
    s->cart = info;
    s->coproc = info.chip == SNES_CHIP_SUPERFX ? SNES_COPROC_GSU : info.chip == SNES_CHIP_SA1 ? SNES_COPROC_SA1 : 0;
    return SNES_OK;
}
