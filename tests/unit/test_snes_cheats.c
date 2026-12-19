#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 17: cheats. The Game Genie codes are made up: each was worked out by hand from the published rule (the
 * letters DF4709156BC8A23E for 0-F; value first; the address bits ijklqrst opabcduv wxefghmn -> abcdefgh ijklmnop
 * qrstuvwx), e.g. 9CBD-DDDD: 9 C -> 5 A, the value $5A; B D D D D D -> $900000, bits i and l set, so address bits 8
 * and 11 from the top: $009000. */

static snes_err_t set1(snes_t *s, const char *text, snes_cheat_type_t type) {
    return snes_cheats_set(s, &text, &type, 1);
}

static snes_t *halted(snes_map_t map, uint8_t ram) {
    return snestu_machine(map, 512, ram ? 0x02 : 0x00, ram); /* the CPU stops at once: frames change nothing else */
}

TEST(snes_par_decode) {
    int bad;
    CHECK_EQ(snes_cheat_check("7E0123FF", SNES_CHEAT_AUTO, &bad), SNES_CHEAT_PAR);
    CHECK_EQ(bad, 0);
    CHECK_EQ(snes_cheat_check("7e0123ff", SNES_CHEAT_PAR, &bad), SNES_CHEAT_PAR);
    CHECK_EQ(bad, 0);
    snes_cheat_check("7E0123F", SNES_CHEAT_AUTO, &bad); /* seven digits */
    CHECK_EQ(bad, 1);
    snes_cheat_check("7E0123FF", SNES_CHEAT_GAME_GENIE, &bad); /* the wrong type */
    CHECK_EQ(bad, 1);
    /* Outside WRAM a PAR code is a read patch: the ROM at $00:9000 (LoROM) reads $EA. */
    snes_t *s = halted(SNES_MAP_LOROM, 0);
    CHECK_EQ(snes_debug_read(s, 0x009000), 0x00);
    CHECK_EQ(set1(s, "009000EA", SNES_CHEAT_AUTO), SNES_OK);
    CHECK_EQ(snes_debug_read(s, 0x009000), 0xEA);
    snes_destroy(s);
}

TEST(snes_par_writes_wram) {
    snes_t *s = halted(SNES_MAP_LOROM, 0);
    const char *text = "7E0123FF+7F000112\n0004564A";
    CHECK_EQ(set1(s, text, SNES_CHEAT_AUTO), SNES_OK);
    CHECK_EQ(s->wram[0x0123], 0x55); /* written as a frame ends */
    snes_run_frame(s);
    CHECK_EQ(s->wram[0x0123], 0xFF);
    CHECK_EQ(s->wram[0x10001], 0x12);
    CHECK_EQ(s->wram[0x0456], 0x4A); /* $00:0456 is WRAM's mirror */
    s->wram[0x0123] = 0;
    snes_run_frame(s);
    CHECK_EQ(s->wram[0x0123], 0xFF);
    snes_destroy(s);
}

TEST(snes_genie_decode) {
    static const struct {
        const char *code;
        uint32_t addr;
        uint8_t value;
    } cases[] = {{"9CBD-DDDD", 0x009000, 0x5A}, {"C9F7-8FDD", 0xC01234, 0xA5}, {"04DD-9A76", 0x7E0100, 0x42},
                 {"DF6D-4DDD", 0x808000, 0x01}, {"c9f7-8fdd", 0xC01234, 0xA5}};
    int bad;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CHECK_EQ(snes_cheat_check(cases[i].code, SNES_CHEAT_AUTO, &bad), SNES_CHEAT_GAME_GENIE);
        CHECK_EQ(bad, 0);
        snes_t *s = halted(cases[i].addr >= 0xC00000 ? SNES_MAP_HIROM : SNES_MAP_LOROM, 0);
        CHECK_EQ(set1(s, cases[i].code, SNES_CHEAT_GAME_GENIE), SNES_OK);
        CHECK_EQ(s->ncheats, 1);
        CHECK_EQ(s->cheats[0].addr, cases[i].addr);
        CHECK_EQ(s->cheats[0].value, cases[i].value);
        CHECK(!s->cheats[0].write); /* always a read patch, WRAM too */
        snes_destroy(s);
    }
    snes_cheat_check("9CBD-DDDG", SNES_CHEAT_AUTO, &bad); /* G is not one of its letters (they are the 16 hex digits) */
    CHECK_EQ(bad, 1);
    snes_cheat_check("9CBDD-DDD", SNES_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
}

/* A read patch changes the byte everywhere it is read: its address, the layout's mirrors of it, and DMA. */
TEST(snes_genie_patches_reads) {
    snes_t *s = halted(SNES_MAP_LOROM, 0);
    CHECK_EQ(set1(s, "9CBD-DDDD", SNES_CHEAT_AUTO), SNES_OK); /* $00:9000 = $5A */
    CHECK_EQ(snes_debug_read(s, 0x009000), 0x5A);
    CHECK_EQ(snes_debug_read(s, 0x809000), 0x5A); /* the same ROM byte through bank $80 */
    CHECK_EQ(snes_debug_read(s, 0x401000), 0x5A); /* and through $40:1000 (LoROM's lower-half mirror) */
    CHECK_EQ(snes_debug_read(s, 0x009001), snes_debug_peek(s, 0x009001)); /* the next byte is untouched */
    /* DMA from the patched byte into WRAM through $2180 */
    snes_debug_write(s, 0x2181, 0x00), snes_debug_write(s, 0x2182, 0x02), snes_debug_write(s, 0x2183, 0x00);
    snes_debug_write(s, 0x4300, 0x00), snes_debug_write(s, 0x4301, 0x80);
    snes_debug_write(s, 0x4302, 0x00), snes_debug_write(s, 0x4303, 0x90), snes_debug_write(s, 0x4304, 0x00);
    snes_debug_write(s, 0x4305, 0x02), snes_debug_write(s, 0x4306, 0x00);
    snes_debug_write(s, 0x420B, 0x01);
    for (int i = 0; i < 1000 && s->dma.active; i++) snes_debug_step(s);
    CHECK_EQ(s->wram[0x0200], 0x5A);
    CHECK_EQ(s->wram[0x0201], 0x00);
    /* A write there still reaches the memory underneath (WRAM through a patch). */
    CHECK_EQ(set1(s, "04DD-9A76", SNES_CHEAT_AUTO), SNES_OK); /* $7E:0100 reads $42 */
    snes_debug_write(s, 0x7E0100, 0x99);
    CHECK_EQ(s->wram[0x0100], 0x99);
    CHECK_EQ(snes_debug_read(s, 0x7E0100), 0x42);
    CHECK_EQ(snes_debug_read(s, 0x000100), 0x42); /* the low mirror reads the same byte */
    CHECK_EQ(set1(s, "", SNES_CHEAT_AUTO), SNES_ERR_CHEAT); /* no code: none on */
    CHECK_EQ(snes_debug_read(s, 0x7E0100), 0x99);
    snes_destroy(s);
    /* HiROM: $C0:1234 and its mirror $40:1234 ($00-$3F show only the banks' upper halves) */
    s = halted(SNES_MAP_HIROM, 0);
    CHECK_EQ(set1(s, "C9F7-8FDD", SNES_CHEAT_AUTO), SNES_OK);
    CHECK_EQ(snes_debug_read(s, 0xC01234), 0xA5);
    CHECK_EQ(snes_debug_read(s, 0x401234), 0xA5);
    CHECK_EQ(snes_debug_read(s, 0xC09234), snes_debug_peek(s, 0xC09234));
    /* the patch survives a reset (the map is built again) */
    snes_reset(s);
    CHECK_EQ(snes_debug_read(s, 0xC01234), 0xA5);
    snes_destroy(s);
}

TEST(snes_raw_codes) {
    snes_t *s = halted(SNES_MAP_LOROM, 0x03);
    CHECK_EQ(set1(s, "7E0010:05 7E0011?22:33\n009000:AB+009001?00:CD 009002?11:EF 700005:77", SNES_CHEAT_RAW), SNES_OK);
    snes_run_frame(s);
    CHECK_EQ(s->wram[0x10], 0x05);
    CHECK_EQ(s->wram[0x11], 0x55); /* not $22: left alone */
    s->wram[0x11] = 0x22;
    snes_run_frame(s);
    CHECK_EQ(s->wram[0x11], 0x33);
    CHECK_EQ(snes_debug_read(s, 0x009000), 0xAB);
    CHECK_EQ(snes_debug_read(s, 0x009001), 0xCD); /* the ROM byte is $00 */
    CHECK_EQ(snes_debug_read(s, 0x009002), 0x00); /* not $11: the ROM's own byte */
    CHECK_EQ(snes_debug_read(s, 0x700005), 0x77); /* cartridge RAM: a read patch */
    CHECK_EQ(s->sram[5], 0xFF);
    int bad;
    snes_cheat_check("7E0010:5", SNES_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    snes_cheat_check("7E10:05", SNES_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    snes_destroy(s);
}

TEST(snes_cheat_check_lines) {
    int bad;
    CHECK_EQ(snes_cheat_check("7E0010FF\n\n7E0011:05\n9CBD-DDDD", SNES_CHEAT_AUTO, &bad), SNES_CHEAT_PAR);
    CHECK_EQ(bad, 0);
    snes_cheat_check("7E0010FF\n\nZZZZ", SNES_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 3);
    snes_cheat_check("7E00??FF", SNES_CHEAT_AUTO, &bad); /* placeholders */
    CHECK_EQ(bad, 1);
    snes_cheat_check("7E0010:XX", SNES_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    snes_cheat_check("7E0010FF\n7E0011:05", SNES_CHEAT_PAR, &bad); /* a raw code in a PAR cheat */
    CHECK_EQ(bad, 2);
    snes_cheat_check("", SNES_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    CHECK_EQ(snes_cheat_check("9CBD-DDDD+7E0010FF", SNES_CHEAT_AUTO, &bad), SNES_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
}

TEST(snes_cheats_too_many) {
    snes_t *s = halted(SNES_MAP_LOROM, 0);
    CHECK_EQ(set1(s, "7E0010FF", SNES_CHEAT_AUTO), SNES_OK);
    char *text = malloc(257 * 9 + 1);
    for (int i = 0; i < 257; i++) memcpy(text + i * 9, "7E002001\n", 9);
    text[257 * 9] = 0;
    CHECK_EQ(set1(s, text, SNES_CHEAT_AUTO), SNES_ERR_CHEAT); /* 257: refused, and none on */
    CHECK_EQ(s->ncheats, 0);
    text[256 * 9] = 0;
    CHECK_EQ(set1(s, text, SNES_CHEAT_AUTO), SNES_OK); /* 256 fit */
    CHECK_EQ(s->ncheats, 256);
    free(text);
    /* Loading another ROM drops them. */
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 512, 0, 0, &size);
    CHECK_EQ(snes_load_rom(s, rom, size), SNES_OK);
    CHECK_EQ(s->ncheats, 0);
    free(rom);
    snes_destroy(s);
}

TEST(snes_cheats_not_in_state) {
    snes_t *s = halted(SNES_MAP_LOROM, 0x03);
    size_t n = snes_state_size(s);
    uint8_t *a = malloc(n), *b = malloc(n);
    CHECK_EQ(snes_state_save(s, a, n), n);
    CHECK_EQ(set1(s, "9CBD-DDDD 700000:12 7E0010FF", SNES_CHEAT_AUTO), SNES_OK);
    CHECK_EQ(snes_state_size(s), n);
    CHECK_EQ(snes_state_save(s, b, n), n);
    CHECK(memcmp(a, b, n) == 0);
    CHECK_EQ(snes_state_load(s, a, n), SNES_OK); /* a state load keeps the cheats on */
    CHECK_EQ(snes_debug_read(s, 0x009000), 0x5A);
    free(a);
    free(b);
    snes_destroy(s);
}
