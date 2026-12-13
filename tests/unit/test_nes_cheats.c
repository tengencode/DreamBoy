/* NES cheats (spec §7.1; 19a plan Task 13): Game Genie codes (6 and 8 letters) and raw codes (AAAA:VV,
 * AAAA?CC:VV). The Game Genie codes here are made up; their values were worked out by hand from the letter table
 * and bit map of the NES Game Genie code format document the NESdev wiki links (Benzene's nesgg.txt). */
#include <stdlib.h>
#include <string.h>

#include "nes_debug.h"
#include "nestestutil.h"
#include "test.h"

static const uint8_t SPIN[] = {0x4C, 0x00, 0x80}; /* JMP $8000 */

static nes_err_t set1(nes_t *n, const char *text, nes_cheat_type_t type) {
    return nes_cheats_set(n, &text, &type, 1);
}

static int bad_line(const char *text, nes_cheat_type_t type) {
    int bad = -1;
    nes_cheat_check(text, type, &bad);
    return bad;
}

TEST(nes_gg_decode) {
    /* ZILPGX: Z I L P G X = 2 5 3 1 4 10. Value: (Z&8)<<4 | (I&7)<<4 | (X&8) | (Z&7) = 0x00|0x50|0x08|0x02 = $5A.
     * Address: $8000 | (P&7)<<12 | (G&8)<<8 | (X&7)<<8 | (I&8)<<4 | (L&7)<<4 | (P&8) | (G&7)
     *        = $8000 | $1000 | 0 | $200 | 0 | $30 | 0 | 4 = $9234. */
    int bad;
    CHECK_EQ(nes_cheat_check("ZILPGX", NES_CHEAT_AUTO, &bad), NES_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x00);
    CHECK_EQ(set1(n, "ZILPGX", NES_CHEAT_GAME_GENIE), NES_OK);
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x5A);
    CHECK_EQ(nes_bus_read(n, 0x9235), 0x00);
    /* YNSKTEGL: Y N S K T E G L = 7 15 13 12 6 8 4 3. Value: (Y&8)<<4 | (N&7)<<4 | (L&8) | (Y&7) = $77;
     * compare: (G&8)<<4 | (L&7)<<4 | (E&8) | (G&7) = 0 | $30 | 8 | 4 = $3C;
     * address: $8000 | (K&7)<<12 | (T&8)<<8 | (E&7)<<8 | (N&8)<<4 | (S&7)<<4 | (K&8) | (T&7) = $C0DE. */
    CHECK_EQ(set1(n, "ynsktegl", NES_CHEAT_AUTO), NES_OK); /* (either case) */
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x00);               /* the old cheat is gone */
    CHECK_EQ(nes_bus_read(n, 0xC0DE), 0x00);               /* the ROM holds $00 there, not the compare $3C */
    n->info.prg[0x40DE] = 0x3C;
    CHECK_EQ(nes_bus_read(n, 0xC0DE), 0x77);
    nes_destroy(n);
}

TEST(nes_gg_patches_reads) {
    /* The CPU's own fetches see the code: LDA $9234; STA $10; JMP *. */
    static const uint8_t PROG[] = {0xAD, 0x34, 0x92, 0x85, 0x10, 0x4C, 0x05, 0x80};
    nes_t *n = nestu_boot(PROG, sizeof PROG);
    CHECK_EQ(set1(n, "ZILPGX", NES_CHEAT_AUTO), NES_OK);
    nes_run_frame(n);
    CHECK_EQ(n->ram[0x10], 0x5A);
    nes_destroy(n);

    /* 8 letters, UxROM: ZGEAAAZA = $8000 (the E only sets the length bit), value $42, compare $02 - only while
     * 16 KiB bank 1 (whose first byte is its first 8 KiB bank's number, 2) is mapped at $8000. */
    size_t size;
    uint8_t *rom = nestu_rom(64, 0, 2, 0, &size);
    n = nes_create();
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    CHECK_EQ(set1(n, "ZGEAAAZA", NES_CHEAT_GAME_GENIE), NES_OK);
    CHECK_EQ(nes_bus_read(n, 0x8000), 0x00); /* bank 0 */
    nes_bus_write(n, 0x8000, 1);
    nes_tick(n);
    CHECK_EQ(nes_bus_read(n, 0x8000), 0x42); /* bank 1 */
    nes_bus_write(n, 0x8000, 2);
    nes_tick(n);
    CHECK_EQ(nes_bus_read(n, 0x8000), 0x04); /* bank 2 */
    nes_destroy(n);
}

TEST(nes_raw_writes_ram) {
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    CHECK(n->prg_ram != NULL);
    static const char *const texts[] = {"0010:42+0811:55", "6000:5C\n7FFF:01", "0020?07:99"};
    static const nes_cheat_type_t types[] = {NES_CHEAT_AUTO, NES_CHEAT_RAW, NES_CHEAT_RAW};
    CHECK_EQ(nes_cheats_set(n, texts, types, 3), NES_OK);
    CHECK_EQ(n->ram[0x10], 0x00); /* nothing until a frame ends */
    nes_run_frame(n);
    CHECK_EQ(n->ram[0x10], 0x42);
    CHECK_EQ(n->ram[0x11], 0x55); /* a mirror of $0011 */
    CHECK_EQ(n->prg_ram[0], 0x5C);
    CHECK_EQ(n->prg_ram[0x1FFF], 0x01);
    CHECK_EQ(n->ram[0x20], 0x00); /* the compare: $0020 holds 0, not 7 */
    n->ram[0x10] = 0;
    n->ram[0x20] = 7;
    nes_run_frame(n);
    CHECK_EQ(n->ram[0x10], 0x42); /* every frame */
    CHECK_EQ(n->ram[0x20], 0x99);
    nes_destroy(n);
}

TEST(nes_raw_rom_patch) {
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    static const char *const texts[] = {"8005:AB 8006?00:CD 8007?11:EF"};
    static const nes_cheat_type_t types[] = {NES_CHEAT_AUTO};
    CHECK_EQ(nes_cheats_set(n, texts, types, 1), NES_OK);
    CHECK_EQ(nes_bus_read(n, 0x8005), 0xAB);
    CHECK_EQ(nes_bus_read(n, 0x8006), 0xCD);
    CHECK_EQ(nes_bus_read(n, 0x8007), 0x00); /* the ROM byte is 0, not the compare $11 */
    CHECK_EQ(nes_bus_read(n, 0x8008), 0x00);
    nes_run_frame(n); /* a read patch writes nothing */
    CHECK_EQ(nes_bus_read(n, 0x8005), 0xAB);
    CHECK_EQ(n->info.prg[5], 0x00);
    nes_destroy(n);
}

TEST(nes_cheat_check_lines) {
    CHECK_EQ(bad_line("ZILPGX\n\n0010:42\nnope", NES_CHEAT_AUTO), 4); /* blank lines counted */
    CHECK_EQ(bad_line("ZILPGX 0010:42", NES_CHEAT_AUTO), 0);          /* auto reads each code as what it is */
    int bad;
    CHECK_EQ(nes_cheat_check("0010:42\nZILPGX", NES_CHEAT_AUTO, &bad), NES_CHEAT_RAW); /* named after the first */
    CHECK_EQ(bad_line("ZILPGX\n0010:42", NES_CHEAT_GAME_GENIE), 2);
    CHECK_EQ(bad_line("0010:42\nZILPGX", NES_CHEAT_RAW), 2);
    CHECK_EQ(bad_line("", NES_CHEAT_AUTO), 1);
    CHECK_EQ(bad_line(" \n ", NES_CHEAT_AUTO), 1);
    CHECK_EQ(bad_line("ZILPG", NES_CHEAT_AUTO), 1);     /* 5 letters */
    CHECK_EQ(bad_line("ZILPGXA", NES_CHEAT_AUTO), 1);   /* 7 */
    CHECK_EQ(bad_line("ZILPGXAAA", NES_CHEAT_AUTO), 1); /* 9 */
    CHECK_EQ(bad_line("BILPGX", NES_CHEAT_AUTO), 1);    /* B is no Game Genie letter */
    CHECK_EQ(bad_line("10:4", NES_CHEAT_RAW), 0);       /* short hex is fine */
    CHECK_EQ(bad_line("10000:42", NES_CHEAT_RAW), 1);   /* 5 address digits */
    CHECK_EQ(bad_line("0010:142", NES_CHEAT_RAW), 1);
    CHECK_EQ(bad_line("0010?:42", NES_CHEAT_RAW), 1);
    CHECK_EQ(bad_line("0010?1:", NES_CHEAT_RAW), 1);
    CHECK_EQ(bad_line(":42", NES_CHEAT_RAW), 1);
    CHECK_EQ(bad_line("00G0:42", NES_CHEAT_RAW), 1);
    CHECK_EQ(bad_line("1FFF:01\n6000:01\n7FFF:01\nFFFF:01", NES_CHEAT_RAW), 0);
    CHECK_EQ(bad_line("2000:01", NES_CHEAT_RAW), 1); /* the picture chip */
    CHECK_EQ(bad_line("4015:01", NES_CHEAT_RAW), 1); /* the sound chip */
    CHECK_EQ(bad_line("5FFF:01", NES_CHEAT_RAW), 1); /* the cartridge's registers */
    CHECK_EQ(bad_line("2000?00:01", NES_CHEAT_RAW), 1);
}

TEST(nes_cheats_too_many) {
    char *text = malloc(257 * 8 + 1);
    for (int i = 0; i < 257; i++) memcpy(text + i * 8, "0010:42\n", 8);
    text[256 * 8] = '\0'; /* 256 codes: fine */
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    CHECK_EQ(set1(n, text, NES_CHEAT_AUTO), NES_OK);
    text[256 * 8] = '0';  /* 257 */
    text[257 * 8] = '\0';
    CHECK_EQ(set1(n, "ZILPGX", NES_CHEAT_AUTO), NES_OK);
    CHECK_EQ(set1(n, text, NES_CHEAT_AUTO), NES_ERR_CHEAT);
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x00); /* none on, not even the earlier one */
    nes_run_frame(n);
    CHECK_EQ(n->ram[0x10], 0x00);
    CHECK_EQ(set1(n, "ZILPGX\nnope", NES_CHEAT_AUTO), NES_ERR_CHEAT); /* a bad line: none on either */
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x00);
    free(text);
    nes_destroy(n);
}

TEST(nes_cheats_not_in_state) {
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    nes_run_frame(n);
    size_t size = nes_state_size(n);
    uint8_t *plain = malloc(size), *cheat = malloc(size);
    CHECK_EQ(nes_state_save(n, plain, size), size);
    CHECK_EQ(set1(n, "ZILPGX 8000:EA 0010?00:00", NES_CHEAT_AUTO), NES_OK);
    CHECK_EQ(nes_state_size(n), size);
    CHECK_EQ(nes_state_save(n, cheat, size), size);
    CHECK(memcmp(plain, cheat, size) == 0);
    /* A state loaded into another machine running the same game brings no cheat along. */
    nes_t *other = nestu_boot(SPIN, sizeof SPIN);
    CHECK_EQ(nes_state_load(other, cheat, size), NES_OK);
    CHECK_EQ(nes_bus_read(other, 0x9234), 0x00);
    /* ...and loading a state keeps the cheats of the machine it is loaded into. */
    CHECK_EQ(nes_state_load(n, plain, size), NES_OK);
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x5A);
    free(plain);
    free(cheat);
    nes_destroy(other);
    nes_destroy(n);
}

TEST(nes_cheats_dropped_by_new_rom) {
    nes_t *n = nestu_boot(SPIN, sizeof SPIN);
    CHECK_EQ(set1(n, "ZILPGX 0010:42", NES_CHEAT_AUTO), NES_OK);
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    rom[16] = 0x4C, rom[17] = 0x00, rom[18] = 0x80;
    CHECK_EQ(nes_load_rom(n, rom, size), NES_OK);
    free(rom);
    CHECK_EQ(nes_bus_read(n, 0x9234), 0x00);
    nes_run_frame(n);
    CHECK_EQ(n->ram[0x10], 0x00);
    nes_destroy(n);
}
