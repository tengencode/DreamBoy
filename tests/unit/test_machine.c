/* The layer over both cores. */
#include <stdlib.h>
#include <string.h>

#include "gb.h"
#include "gba.h"
#include "gba_debug.h"
#include "gbtestutil.h"
#include "machine.h"
#include "nes.h"
#include "nes_debug.h"
#include "key_script.h"
#include "sms.h"
#include "sms_debug.h"
#include "snes.h"
#include "snes_debug.h"
#include "test.h"

/* From nestestutil.h, whose internal header cannot share a file with the Game Boy one (both name a cart_info_t). */
uint8_t *nestu_rom(size_t prg_kib, size_t chr_kib, int mapper, uint8_t flags6, size_t *size);
uint8_t *smstu_rom(size_t kib, size_t *size); /* smstestutil.h */
uint8_t *snestu_rom(snes_map_t map, size_t kib, uint8_t chip, uint8_t ram_byte, size_t *size); /* snestestutil.h */

/* A 0x200-byte ROM with a valid Game Boy Advance header and "b ." at its start. */
static uint8_t *gba_rom(void) {
    uint8_t *rom = calloc(1, 0x200);
    static const uint8_t loop[] = {0xFE, 0xFF, 0xFF, 0xEA};
    memcpy(rom, loop, 4);
    memcpy(rom + 0xA0, "TESTGAME", 8);
    rom[0xB2] = 0x96;
    uint8_t sum = 0;
    for (int i = 0xA0; i <= 0xBC; i++) sum = (uint8_t)(sum - rom[i]);
    rom[0xBD] = (uint8_t)(sum - 0x19);
    return rom;
}

TEST(machine_detect_by_content) {
    uint8_t *rom = gba_rom();
    CHECK_EQ(machine_detect(rom, 0x200, "game.gb"), MACHINE_GBA);
    CHECK_EQ(machine_detect(rom, 0x200, NULL), MACHINE_GBA);
    free(rom);
    rom = gbtu_rom(0x8000, 0, 0, 0);
    CHECK_EQ(machine_detect(rom, 0x8000, "game.gba"), MACHINE_GB);
    CHECK_EQ(machine_detect(rom, 0x8000, "game.zip"), MACHINE_GB);
    free(rom);
    rom = gbtu_rom(0x10000, 0x19, 0, 0xC0);
    CHECK_EQ(machine_detect(rom, 0x10000, "game.gba"), MACHINE_GBC);
    free(rom);
}

TEST(machine_detect_by_name) {
    uint8_t *rom = gbtu_rom(0x8000, 0, 0, 0);
    rom[0x14D] ^= 1; /* a wrong header checksum (homebrew, hacks): the name decides */
    CHECK_EQ(machine_detect(rom, 0x8000, "x.GB"), MACHINE_GB);
    CHECK_EQ(machine_detect(rom, 0x8000, "x.gbc"), MACHINE_GB); /* the colour flag still comes from the header */
    rom[0x143] = 0x80;
    CHECK_EQ(machine_detect(rom, 0x8000, "x.gb"), MACHINE_GBC);
    CHECK_EQ(machine_detect(rom, 0x8000, "x.gba"), MACHINE_GBA);
    CHECK_EQ(machine_detect(rom, 0x8000, "x.bin"), MACHINE_NONE);
    CHECK_EQ(machine_detect(rom, 0x8000, "gb"), MACHINE_NONE);
    CHECK_EQ(machine_detect(rom, 0x8000, NULL), MACHINE_NONE);
    CHECK_EQ(machine_detect(rom, 0, "x.gb"), MACHINE_GB); /* too short to be read: the core will refuse it */
    CHECK_EQ(machine_detect(NULL, 0, "x.gb"), MACHINE_NONE);
    free(rom);
    rom = gbtu_rom(0x8000, 0, 0, 0); /* a right checksum but a size byte that does not fit the file: the name */
    rom[0x148] = 3;
    gbtu_fix_checksum(rom);
    CHECK_EQ(machine_detect(rom, 0x8000, "x.gba"), MACHINE_GBA);
    free(rom);
}

TEST(machine_gb_runs) {
    uint8_t *rom = gbtu_rom(0x8000, 0, 0, 0);
    machine_t *m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    CHECK_EQ(machine_kind(m), MACHINE_GB);
    CHECK_EQ(machine_width(m), 160);
    CHECK_EQ(machine_height(m), 144);
    CHECK(machine_gb(m) != NULL);
    CHECK(machine_gba(m) == NULL);
    machine_run_frame(m);
    CHECK(machine_framebuffer(m) != NULL);
    CHECK(!strcmp(machine_title(m), "TEST"));
    CHECK_EQ(machine_crc32(m), gb_rom_crc32(machine_gb(m)));
    rom[0x143] = 0x80;
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    CHECK_EQ(machine_kind(m), MACHINE_GBC);
    rom[0x147] = 0xFF;
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_ERR_UNSUPPORTED);
    CHECK_EQ(machine_load_rom(m, rom, 0x10), MACHINE_ERR_ROM);
    machine_destroy(m);
    free(rom);
    CHECK(machine_create(MACHINE_NONE) == NULL);
    machine_destroy(NULL);
}

TEST(machine_gba_runs) {
    uint8_t *rom = gba_rom();
    machine_t *m = machine_create(MACHINE_GBA);
    CHECK_EQ(machine_load_rom(m, rom, 0x200), MACHINE_OK);
    CHECK_EQ(machine_kind(m), MACHINE_GBA);
    CHECK_EQ(machine_width(m), 240);
    CHECK_EQ(machine_height(m), 160);
    CHECK(machine_gba(m) != NULL);
    CHECK(machine_gb(m) == NULL);
    machine_run_frame(m);
    machine_run_frame(m);
    int16_t sound[2048 * 2];
    CHECK(machine_audio_read(m, sound, 2048) > 0);
    CHECK_EQ(machine_crc32(m), gba_rom_crc32((gba_t *)machine_gba(m)));
    size_t size = machine_state_size(m);
    uint8_t *state = malloc(size);
    CHECK_EQ(machine_state_save(m, state, size), size);
    CHECK_EQ(machine_state_load(m, state, size), MACHINE_OK);
    state[0] ^= 1;
    CHECK_EQ(machine_state_load(m, state, size), MACHINE_ERR_STATE);
    free(state);
    CHECK_EQ(machine_load_rom(m, rom, 0), MACHINE_ERR_ROM);
    machine_destroy(m);
    free(rom);
}

TEST(machine_keys_drop_lr) {
    uint8_t *rom = gbtu_rom(0x8000, 0, 0, 0);
    machine_t *m = machine_create(MACHINE_GB);
    machine_load_rom(m, rom, 0x8000);
    free(rom);
    machine_set_keys(m, GBA_KEY_L | GBA_KEY_R | GBA_KEY_A | GBA_KEY_DOWN);
    gb_t *g = (gb_t *)machine_gb(m);
    CHECK_EQ(g->joypad.keys, GB_KEY_A | GB_KEY_DOWN);
    machine_destroy(m);
}

TEST(machine_gb_save) {
    uint8_t *rom = gbtu_rom(0x8000, 0x03, 2, 0);
    machine_t *m = machine_create(MACHINE_GB);
    machine_load_rom(m, rom, 0x8000);
    free(rom);
    CHECK_EQ(machine_save_size(m), 0x2000);
    static uint8_t save[0x2000], back[0x2000];
    for (int i = 0; i < 0x2000; i++) save[i] = (uint8_t)(i * 3);
    CHECK_EQ(machine_save_read(m, save, sizeof save), MACHINE_OK);
    CHECK_EQ(machine_save_write(m, back, sizeof back - 1), 0);
    CHECK_EQ(machine_save_write(m, back, sizeof back), 0x2000);
    CHECK(!memcmp(save, back, sizeof save));
    CHECK_EQ(machine_save_dirty(m), 0);
    machine_destroy(m);
}

TEST(machine_look_reaches_a_game_boy_and_nothing_else) {
    uint8_t *rom = gbtu_rom(0x8000, 0, 0, 0);
    machine_t *m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    free(rom);
    machine_set_look(m, 1); /* the green screen */
    machine_run_frame(m);
    machine_run_frame(m);
    uint16_t c[12];
    gb_look_colours(1, c);
    CHECK_EQ(machine_framebuffer(m)[0], c[0]);
    machine_destroy(m);
    m = machine_create(MACHINE_GBA);
    machine_set_look(m, 1); /* nothing to do, nothing breaks */
    machine_destroy(m);
}

TEST(machine_passes_a_game_boy_rumble_cartridge_on) { /* 17c */
    uint8_t *rom = gbtu_rom(0x10000, 0x1C, 0, 0);
    machine_t *m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x10000), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_has_rumble(m), 1);
    CHECK_EQ(machine_rumble_active(m), 0);
    gb_bus_write(machine_gb(m), 0x4000, 0x08);
    CHECK_EQ(machine_rumble_active(m), 1);
    machine_destroy(m);
    rom = gbtu_rom(0x8000, 0, 0, 0);
    m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_has_rumble(m), 0);
    machine_destroy(m);
}

TEST(machine_cheats_go_to_the_right_core) { /* 17c */
    int bad = -1;
    CHECK_EQ(machine_cheat_check(MACHINE_GB, "01AA23C1", 0, &bad), (int)GB_CHEAT_GAMESHARK);
    CHECK_EQ(bad, 0);
    CHECK_EQ(machine_cheat_check(MACHINE_GBC, "00A-17B-C49", 0, &bad), (int)GB_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
    machine_cheat_check(MACHINE_GBA, "00A-17B-C49", 0, &bad); /* no Game Boy Advance code */
    CHECK_EQ(bad, 1);
    CHECK_EQ(machine_cheat_check(MACHINE_GBA, "02000000:12", 0, &bad), (int)GBA_CHEAT_RAW);
    CHECK_EQ(bad, 0);
    uint8_t *rom = gbtu_rom(0x8000, 0, 0, 0);
    machine_t *m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    free(rom);
    const char *good = "01AA23C1", *bad_text = "02000000:12";
    int type = 0;
    CHECK_EQ(machine_cheats_set(m, &good, &type, 1), MACHINE_OK);
    machine_run_frame(m);
    CHECK_EQ(gb_wram(machine_gb(m))[0x123], 0xAA);
    CHECK_EQ(machine_cheats_set(m, &bad_text, &type, 1), MACHINE_ERR_CHEAT);
    CHECK_EQ(machine_cheats_set(m, NULL, NULL, 0), MACHINE_OK);
    machine_destroy(m);
}

TEST(machine_tilt_reaches_each_core) { /* 17c part 2 */
    uint8_t *rom = gbtu_rom(0x8000, 0x22, 0, 0); /* a Game Boy tilt cartridge */
    machine_t *m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_has_tilt(m), 1);
    CHECK_EQ(machine_has_rumble(m), 0);
    machine_set_tilt(m, 32767, 0);
    gb_t *g = machine_gb(m);
    gb_bus_write(g, 0x0000, 0x0A);
    gb_bus_write(g, 0x4000, 0x40);
    gb_bus_write(g, 0xA000, 0x55);
    gb_bus_write(g, 0xA010, 0xAA);
    CHECK_EQ(gb_bus_peek(g, 0xA020), 0x60); /* level 0x81D0 less 1 g (0x70): the low byte */
    CHECK_EQ(machine_save_size(m), 256);
    machine_destroy(m);

    rom = gbtu_rom(0x8000, 0x1B, 2, 0); /* any other cartridge: no sensor, and tilting it is harmless */
    m = machine_create(MACHINE_GB);
    CHECK_EQ(machine_load_rom(m, rom, 0x8000), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_has_tilt(m), 0);
    machine_set_tilt(m, 32767, -32767);
    machine_destroy(m);

    m = machine_create(MACHINE_GBA);
    CHECK_EQ(machine_has_tilt(m), 0);
    gba_set_cart_hardware(machine_gba(m), GBA_HW_TILT);
    CHECK_EQ(machine_has_tilt(m), 1);
    machine_set_tilt(m, 1000, -1000);
    machine_destroy(m);
}

/* Milestone 19: the NES. */

TEST(machine_kind_numbers_unchanged) { /* the app keeps these numbers (settings, game list) */
    CHECK_EQ(MACHINE_NONE, 0);
    CHECK_EQ(MACHINE_GBA, 1);
    CHECK_EQ(MACHINE_GB, 2);
    CHECK_EQ(MACHINE_GBC, 3);
    CHECK_EQ(MACHINE_NES, 4);
    CHECK_EQ(MACHINE_SMS, 5);
    CHECK_EQ(MACHINE_GG, 6);
    CHECK_EQ(MACHINE_SG, 7);
    CHECK_EQ(MACHINE_SNES, 8);
}

TEST(machine_detect_nes) {
    size_t size;
    uint8_t *rom = nestu_rom(16, 8, 0, 0, &size);
    CHECK_EQ(machine_detect(rom, size, "x.gba"), MACHINE_NES); /* the magic wins over the name */
    CHECK_EQ(machine_detect(rom, size, NULL), MACHINE_NES);
    CHECK_EQ(machine_detect(rom, 3, NULL), MACHINE_NONE); /* too short for the magic, no name */
    rom[3] = 0x1B;                                        /* no magic: the name decides */
    CHECK_EQ(machine_detect(rom, size, "x.NES"), MACHINE_NES);
    CHECK_EQ(machine_detect(rom, size, "x.bin"), MACHINE_NONE);
    free(rom);
    rom = gbtu_rom(0x8000, 0, 0, 0); /* a Game Boy header under an NES name: the content */
    CHECK_EQ(machine_detect(rom, 0x8000, "x.nes"), MACHINE_GB);
    memcpy(rom, "NES\x1A", 4); /* a Game Boy ROM whose first code bytes spell the magic stays a Game Boy ROM */
    CHECK_EQ(machine_detect(rom, 0x8000, NULL), MACHINE_GB);
    free(rom);
    rom = gba_rom();
    CHECK_EQ(machine_detect(rom, 0x200, "x.nes"), MACHINE_GBA);
    free(rom);
}

TEST(machine_nes_runs) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    machine_t *m = machine_create(MACHINE_NES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    CHECK_EQ(machine_kind(m), MACHINE_NES);
    CHECK_EQ(machine_width(m), 256);
    CHECK_EQ(machine_height(m), 224);
    CHECK(machine_nes(m) != NULL);
    CHECK(machine_gb(m) == NULL);
    CHECK(machine_gba(m) == NULL);
    machine_run_frame(m); /* power-on to line 240: a short first frame */
    uint64_t before = nes_debug_cycles(machine_nes(m));
    machine_run_frame(m);
    CHECK(nes_debug_cycles(machine_nes(m)) - before >= 29780 - 7); /* a frame, give or take an instruction */
    CHECK(machine_framebuffer(m) != NULL);
    CHECK(!strcmp(machine_title(m), ""));
    CHECK_EQ(machine_crc32(m), nes_rom_crc32(machine_nes(m)));
    rom[6] = 0xF0; /* mapper 15: not one of ours */
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_ERR_UNSUPPORTED);
    CHECK_EQ(machine_load_rom(m, rom, 10), MACHINE_ERR_ROM);
    machine_destroy(m);
    free(rom);
    m = machine_create(MACHINE_GB);
    CHECK(machine_nes(m) == NULL);
    machine_destroy(m);
}

static bool near(double a, double b) {
    return a > b - 0.0001 && a < b + 0.0001;
}

TEST(machine_fps_each_console) {
    machine_t *m = machine_create(MACHINE_SNES);
    size_t sz;
    uint8_t *srom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &sz);
    CHECK_EQ(machine_load_rom(m, srom, sz), MACHINE_OK);
    CHECK(near(machine_fps(m), 60.0988));
    snes_set_tv(machine_snes(m), SNES_PAL);
    CHECK_EQ(machine_load_rom(m, srom, sz), MACHINE_OK);
    CHECK(near(machine_fps(m), 50.0070));
    machine_destroy(m);
    free(srom);
    m = machine_create(MACHINE_GBA);
    CHECK(near(machine_fps(m), 59.7275));
    machine_destroy(m);
    m = machine_create(MACHINE_GB);
    CHECK(near(machine_fps(m), 59.7275));
    machine_destroy(m);
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    m = machine_create(MACHINE_NES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    CHECK(near(machine_fps(m), 60.0988));
    nes_set_timing(machine_nes(m), NES_PAL);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    CHECK(near(machine_fps(m), 50.0070));
    machine_destroy(m);
    free(rom);
    rom = smstu_rom(32, &size);
    m = machine_create(MACHINE_SMS);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    CHECK(near(machine_fps(m), 59.9227));
    sms_set_tv(machine_sms(m), SMS_PAL);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    CHECK(near(machine_fps(m), 49.7015));
    machine_destroy(m);
    for (int k = MACHINE_GG; k <= MACHINE_SG; k++) {
        m = machine_create((machine_kind_t)k);
        CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
        CHECK(near(machine_fps(m), 59.9227));
        machine_destroy(m);
    }
    free(rom);
}

TEST(machine_nes_no_extras) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    machine_t *m = machine_create(MACHINE_NES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_has_rumble(m), 0);
    CHECK_EQ(machine_rumble_active(m), 0);
    CHECK_EQ(machine_has_tilt(m), 0);
    machine_set_tilt(m, 32767, -32767);
    machine_set_look(m, 1);
    machine_set_rtc(m, 1700000000, 3600);
    machine_set_keys(m, 0xFFFF);
    machine_run_frame(m);
    machine_destroy(m);
}

/* The machine layer passes an NES game's save file on (Task 12 of milestone 19a). */
TEST(machine_nes_save) {
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0x02, &size); /* battery */
    machine_t *m = machine_create(MACHINE_NES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_save_size(m), 0x2000);
    static uint8_t save[0x2000];
    save[0] = 0x5A;
    CHECK_EQ(machine_save_read(m, save, sizeof save), MACHINE_OK);
    CHECK_EQ(nes_debug_peek(machine_nes(m), 0x6000), 0x5A);
    CHECK_EQ(machine_save_dirty(m), 0);
    save[0] = 0;
    CHECK_EQ(machine_save_write(m, save, sizeof save), sizeof save);
    CHECK_EQ(save[0], 0x5A);
    machine_destroy(m);
}

/* The machine layer passes NES cheats on with the core's own type numbers (Task 13 of milestone 19a). */
TEST(machine_nes_cheats) {
    int bad = -1;
    CHECK_EQ(machine_cheat_check(MACHINE_NES, "ZILPGX", 0, &bad), (int)NES_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
    CHECK_EQ(machine_cheat_check(MACHINE_NES, "0010:42", 0, &bad), (int)NES_CHEAT_RAW);
    CHECK_EQ(bad, 0);
    machine_cheat_check(MACHINE_NES, "01AA23C1", 0, &bad); /* a Game Boy code */
    CHECK_EQ(bad, 1);
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    machine_t *m = machine_create(MACHINE_NES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    const char *good = "0010:42", *bad_text = "01AA23C1";
    int type = NES_CHEAT_RAW;
    CHECK_EQ(machine_cheats_set(m, &good, &type, 1), MACHINE_OK);
    machine_run_frame(m);
    CHECK_EQ(nes_debug_peek(machine_nes(m), 0x10), 0x42);
    CHECK_EQ(machine_cheats_set(m, &bad_text, &type, 1), MACHINE_ERR_CHEAT);
    CHECK_EQ(machine_cheats_set(m, NULL, NULL, 0), MACHINE_OK);
    machine_destroy(m);
}

/* Review Focus 1: the Master System family has no magic; the content checks come first, but a file named .sms, .gg
 * or .sg counts as a Game Boy or GBA ROM only with the logo's first bytes too. */
TEST(machine_detect_sms_family) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    CHECK_EQ(machine_detect(rom, size, "x.sms"), MACHINE_SMS);
    CHECK_EQ(machine_detect(rom, size, "x.SMS"), MACHINE_SMS);
    CHECK_EQ(machine_detect(rom, size, "dir/x.Gg"), MACHINE_GG);
    CHECK_EQ(machine_detect(rom, size, "x.sg"), MACHINE_SG);
    CHECK_EQ(machine_detect(rom, size, NULL), MACHINE_NONE);
    CHECK_EQ(machine_detect(rom, size, "x.bin"), MACHINE_NONE);
    /* passes the Game Boy size and checksum test (byte $148 = 0, the sum fits) but has no logo */
    rom[0x14D] = 0xE7;
    CHECK_EQ(machine_detect(rom, size, NULL), MACHINE_GB);
    CHECK_EQ(machine_detect(rom, size, "x.sms"), MACHINE_SMS);
    static const uint8_t logo[8] = {0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B};
    memcpy(rom + 0x104, logo, 8);
    CHECK_EQ(machine_detect(rom, size, "x.gg"), MACHINE_GB); /* a real Game Boy ROM under a Game Gear name */
    free(rom);
    rom = gba_rom();
    CHECK_EQ(machine_detect(rom, 0x200, "x.sms"), MACHINE_SMS); /* no GBA logo */
    static const uint8_t gba_logo[8] = {0x24, 0xFF, 0xAE, 0x51, 0x69, 0x9A, 0xA2, 0x21};
    memcpy(rom + 4, gba_logo, 8);
    CHECK_EQ(machine_detect(rom, 0x200, "x.sms"), MACHINE_GBA);
    free(rom);
    rom = nestu_rom(32, 8, 0, 0, &size);
    CHECK_EQ(machine_detect(rom, size, "x.sms"), MACHINE_NES);
    free(rom);
    /* no telling name: the TMR SEGA header's region nibble */
    static const size_t at[3] = {0x7FF0, 0x3FF0, 0x1FF0};
    static const struct {
        uint8_t nibble;
        machine_kind_t kind;
    } regions[] = {{3, MACHINE_SMS}, {4, MACHINE_SMS}, {5, MACHINE_GG}, {6, MACHINE_GG}, {7, MACHINE_GG},
                   {1, MACHINE_NONE}, {0xF, MACHINE_NONE}};
    for (int i = 0; i < 3; i++)
        for (size_t r = 0; r < sizeof regions / sizeof regions[0]; r++) {
            rom = smstu_rom(32, &size);
            memcpy(rom + at[i], "TMR SEGA", 8);
            rom[at[i] + 15] = (uint8_t)(regions[r].nibble << 4 | 0x0C);
            CHECK_EQ(machine_detect(rom, size, NULL), regions[r].kind);
            CHECK_EQ(machine_detect(rom, size, "game.bin"), regions[r].kind);
            CHECK_EQ(machine_detect(rom, 0x2000, NULL), at[i] < 0x2000 ? regions[r].kind : MACHINE_NONE);
            free(rom);
        }
}

TEST(machine_sms_runs) {
    static const struct {
        machine_kind_t kind;
        int w, h;
    } each[] = {{MACHINE_SMS, 256, 192}, {MACHINE_GG, 160, 144}, {MACHINE_SG, 256, 192}};
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    for (int i = 0; i < 3; i++) {
        machine_t *m = machine_create(each[i].kind);
        CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
        CHECK_EQ(machine_kind(m), each[i].kind);
        CHECK_EQ(machine_width(m), each[i].w);
        CHECK_EQ(machine_height(m), each[i].h);
        CHECK(machine_sms(m) != NULL);
        CHECK(machine_nes(m) == NULL && machine_gb(m) == NULL && machine_gba(m) == NULL);
        machine_run_frame(m);
        uint64_t before = sms_debug_cycles(machine_sms(m));
        machine_run_frame(m);
        uint64_t ran = sms_debug_cycles(machine_sms(m)) - before;
        CHECK(ran > 59736 - 24 && ran < 59736 + 24);
        CHECK(machine_framebuffer(m) != NULL);
        CHECK(!strcmp(machine_title(m), ""));
        CHECK_EQ(machine_crc32(m), sms_rom_crc32(machine_sms(m)));
        CHECK_EQ(machine_load_rom(m, rom, 10), MACHINE_ERR_ROM);
        machine_destroy(m);
    }
    free(rom);
    machine_t *m = machine_create(MACHINE_GB);
    CHECK(machine_sms(m) == NULL);
    machine_destroy(m);
}

TEST(machine_sms_no_extras) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    machine_t *m = machine_create(MACHINE_SMS);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_has_rumble(m), 0);
    CHECK_EQ(machine_rumble_active(m), 0);
    CHECK_EQ(machine_has_tilt(m), 0);
    machine_set_tilt(m, 32767, -32767);
    machine_set_look(m, 1);
    machine_set_rtc(m, 1700000000, 3600);
    machine_set_keys(m, 0xFFFF);
    machine_run_frame(m);
    CHECK_EQ(machine_save_size(m), 0);
    machine_destroy(m);
}

/* The machine layer passes a Master System machine's sound on: a frame's worth of samples each frame. */
TEST(machine_sms_sound) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    machine_t *m = machine_create(MACHINE_SMS);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    int16_t buf[4096];
    long total = 0;
    for (int f = 0; f < 60; f++) {
        machine_run_frame(m);
        total += (long)machine_audio_read(m, buf, 2048);
    }
    CHECK(labs(total - 32810) <= 600); /* 60 x 32768 / 59.9227; the first frame is short (power-on starts at line 0) */
    machine_destroy(m);
}

/* The machine layer reads and sets these consoles' cheats (types 0 auto, 1 Pro Action Replay, 2 Game Genie, 3 raw). */
TEST(machine_sms_cheats) {
    int bad;
    CHECK_EQ(machine_cheat_check(MACHINE_GG, "00C1-23AB", 0, &bad), 1);
    CHECK_EQ(bad, 0);
    CHECK_EQ(machine_cheat_check(MACHINE_SG, "3A9-F7E", 2, &bad), 2);
    CHECK_EQ(bad, 0);
    machine_cheat_check(MACHINE_SMS, "nonsense", 0, &bad);
    CHECK_EQ(bad, 1);
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    machine_t *m = machine_create(MACHINE_SMS);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    const char *text = "C010:5A";
    int type = 3;
    CHECK_EQ(machine_cheats_set(m, &text, &type, 1), MACHINE_OK);
    machine_run_frame(m);
    CHECK_EQ(sms_ram(machine_sms(m))[0x10], 0x5A);
    text = "zz";
    CHECK_EQ(machine_cheats_set(m, &text, &type, 1), MACHINE_ERR_CHEAT);
    machine_destroy(m);
}

/* A Master System state never goes into a Game Gear machine. */
TEST(machine_sms_state_kind_mismatch) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    machine_t *sms = machine_create(MACHINE_SMS), *gg = machine_create(MACHINE_GG);
    CHECK_EQ(machine_load_rom(sms, rom, size), MACHINE_OK);
    CHECK_EQ(machine_load_rom(gg, rom, size), MACHINE_OK);
    free(rom);
    size_t n = machine_state_size(sms);
    CHECK(n > 0);
    uint8_t *state = malloc(n ? n : 1);
    size_t saved = machine_state_save(sms, state, n);
    CHECK_EQ(saved, n);
    CHECK_EQ(machine_state_load(gg, state, saved), MACHINE_ERR_STATE);
    machine_t *twin = machine_create(MACHINE_SMS); /* and into its own kind it goes */
    rom = smstu_rom(32, &size);
    CHECK_EQ(machine_load_rom(twin, rom, size), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_state_load(twin, state, saved), MACHINE_OK);
    CHECK_EQ(machine_rewind_configure(twin, 1u << 20, 1), MACHINE_OK);
    machine_run_frame(twin);
    machine_run_frame(twin);
    CHECK_EQ(machine_rewind_step_back(twin), 1);
    machine_destroy(twin);
    free(state);
    machine_destroy(sms);
    machine_destroy(gg);
}

/* Milestone 21a Task 8: the SNES in the machine layer. */
TEST(machine_detect_snes) {
    static const snes_map_t maps[2] = {SNES_MAP_LOROM, SNES_MAP_HIROM};
    for (int i = 0; i < 2; i++) {
        size_t size;
        uint8_t *rom = snestu_rom(maps[i], 256, 0, 0, &size);
        CHECK_EQ(machine_detect(rom, size, "x.sfc"), MACHINE_SNES);
        CHECK_EQ(machine_detect(rom, size, "dir/X.SMC"), MACHINE_SNES);
        CHECK_EQ(machine_detect(rom, size, "x.Sfc"), MACHINE_SNES);
        CHECK_EQ(machine_detect(rom, size, NULL), MACHINE_SNES); /* a valid header and no telling name */
        CHECK_EQ(machine_detect(rom, size, "x.bin"), MACHINE_SNES);
        CHECK_EQ(machine_detect(rom, size, "x.gba"), MACHINE_GBA); /* the ending still decides first */
        rom[i ? 0xFFDC : 0x7FDC] ^= 1; /* the checksum pair broken */
        CHECK_EQ(machine_detect(rom, size, NULL), MACHINE_NONE);
        CHECK_EQ(machine_detect(rom, size, "x.sfc"), MACHINE_SNES);
        free(rom);
    }
    size_t size;
    uint8_t *rom = nestu_rom(32, 8, 0, 0, &size);
    CHECK_EQ(machine_detect(rom, size, "x.sfc"), MACHINE_NES);
    free(rom);
    /* A 32 KiB SNES file that passes the Game Boy size and checksum test: SNES under its own name, unless it has the
     * Game Boy logo. */
    rom = snestu_rom(SNES_MAP_LOROM, 32, 0, 0, &size);
    uint8_t sum = 0;
    for (int k = 0x134; k <= 0x14C; k++) sum = (uint8_t)(sum - rom[k] - 1);
    rom[0x14D] = sum;
    CHECK_EQ(machine_detect(rom, size, NULL), MACHINE_GB);
    CHECK_EQ(machine_detect(rom, size, "x.sfc"), MACHINE_SNES);
    static const uint8_t logo[8] = {0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B};
    memcpy(rom + 0x104, logo, 8);
    CHECK_EQ(machine_detect(rom, size, "x.smc"), MACHINE_GB);
    free(rom);
    /* A GBA file with a GBA header but no logo, named .sfc: SNES; with the logo: GBA. */
    rom = gba_rom();
    CHECK_EQ(machine_detect(rom, 0x200, "x.sfc"), MACHINE_SNES);
    static const uint8_t gba_logo[8] = {0x24, 0xFF, 0xAE, 0x51, 0x69, 0x9A, 0xA2, 0x21};
    memcpy(rom + 4, gba_logo, 8);
    CHECK_EQ(machine_detect(rom, 0x200, "x.sfc"), MACHINE_GBA);
    free(rom);
}

TEST(machine_snes_runs) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    machine_t *m = machine_create(MACHINE_SNES);
    CHECK(m != NULL);
    CHECK_EQ(machine_kind(m), MACHINE_SNES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    CHECK_EQ(machine_width(m), 256);
    CHECK_EQ(machine_height(m), 224);
    CHECK(machine_snes(m) != NULL);
    CHECK(machine_gba(m) == NULL && machine_gb(m) == NULL && machine_nes(m) == NULL && machine_sms(m) == NULL);
    CHECK_EQ(machine_crc32(m), snes_rom_crc32(machine_snes(m)));
    CHECK_EQ(strcmp(machine_title(m), ""), 0);
    uint64_t frames = snes_debug_frames(machine_snes(m));
    machine_run_frame(m);
    machine_run_frame(m);
    CHECK_EQ(snes_debug_frames(machine_snes(m)), frames + 1);
    CHECK(machine_framebuffer(m) != NULL);
    int16_t buf[64];
    machine_audio_read(m, buf, 32);
    CHECK_EQ(machine_has_rumble(m), 0);
    CHECK_EQ(machine_has_tilt(m), 0);
    machine_set_tilt(m, 1, 1);
    machine_set_look(m, 1);
    machine_set_rtc(m, 1700000000, 0);
    rom[0x7FD6] = 0x43; /* a chip the core does not have */
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_ERR_UNSUPPORTED);
    CHECK_EQ(machine_load_rom(m, rom, 1), MACHINE_ERR_ROM);
    machine_destroy(m);
    free(rom);
}

TEST(machine_snes_cheats) { /* 21a Task 17 */
    int bad;
    CHECK_EQ(machine_cheat_check(MACHINE_SNES, "7E0010FF", 0, &bad), (int)SNES_CHEAT_PAR);
    CHECK_EQ(bad, 0);
    CHECK_EQ(machine_cheat_check(MACHINE_SNES, "9CBD-DDDD", 0, &bad), (int)SNES_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
    machine_cheat_check(MACHINE_SNES, "0010:42", 0, &bad); /* an NES raw code: not the SNES's */
    CHECK_EQ(bad, 1);
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    machine_t *m = machine_create(MACHINE_SNES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    const char *good = "7E0010:5A", *bad_text = "7E0010:5";
    int type = (int)SNES_CHEAT_RAW;
    CHECK_EQ(machine_cheats_set(m, &good, &type, 1), MACHINE_OK);
    machine_run_frame(m);
    CHECK_EQ(snes_wram(machine_snes(m))[0x10], 0x5A);
    CHECK_EQ(machine_cheats_set(m, &bad_text, &type, 1), MACHINE_ERR_CHEAT);
    CHECK_EQ(machine_cheats_set(m, NULL, NULL, 0), MACHINE_OK);
    machine_destroy(m);
    free(rom);
}

/* The pad's 16 bits through the manual port $4016. */
static uint16_t snes_pad_bits(snes_t *s) {
    snes_debug_write(s, 0x004016, 1);
    snes_debug_write(s, 0x004016, 0);
    uint16_t v = 0;
    for (int i = 0; i < 16; i++) v = (uint16_t)(v << 1 | (snes_debug_read(s, 0x004016) & 1));
    return v;
}

TEST(machine_snes_keys) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    machine_t *m = machine_create(MACHINE_SNES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    machine_set_keys(m, SNES_KEY_X | SNES_KEY_Y);
    CHECK_EQ(snes_pad_bits(machine_snes(m)), 0x4040); /* Y second, X tenth */
    machine_set_keys(m, GBA_KEY_A | GBA_KEY_L | 0x3C00); /* the app's bits 10-13 reach no console */
    CHECK_EQ(snes_pad_bits(machine_snes(m)), 0x0080 | 0x0020);
    machine_destroy(m);
    /* A GBA machine given bits 14-15 behaves as without them. */
    uint8_t *grom = gba_rom();
    m = machine_create(MACHINE_GBA);
    CHECK_EQ(machine_load_rom(m, grom, 0x200), MACHINE_OK);
    free(grom);
    machine_set_keys(m, GBA_KEY_A);
    machine_run_frame(m);
    uint32_t plain = gba_debug_peek32(machine_gba(m), 0x04000130);
    machine_set_keys(m, GBA_KEY_A | SNES_KEY_X | SNES_KEY_Y);
    machine_run_frame(m);
    CHECK_EQ(gba_debug_peek32(machine_gba(m), 0x04000130), plain);
    machine_destroy(m);
}

TEST(machine_snes_state_kind_mismatch) {
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    machine_t *sms = machine_create(MACHINE_SMS);
    CHECK_EQ(machine_load_rom(sms, rom, size), MACHINE_OK);
    free(rom);
    size_t n = machine_state_size(sms);
    uint8_t *state = malloc(n);
    CHECK_EQ(machine_state_save(sms, state, n), n);
    rom = snestu_rom(SNES_MAP_LOROM, 256, 0, 0, &size);
    machine_t *snes = machine_create(MACHINE_SNES);
    CHECK_EQ(machine_load_rom(snes, rom, size), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_state_load(snes, state, n), MACHINE_ERR_STATE);
    /* And the other way: an SNES state into a Master System machine; its own state into itself loads. */
    size_t sn = machine_state_size(snes);
    uint8_t *sstate = malloc(sn);
    CHECK_EQ(machine_state_save(snes, sstate, sn), sn);
    CHECK_EQ(machine_state_load(sms, sstate, sn), MACHINE_ERR_STATE);
    CHECK_EQ(machine_state_load(snes, sstate, sn), MACHINE_OK);
    free(sstate);
    machine_destroy(snes);
    machine_destroy(sms);
    free(state);
}

/* The SNES's save file, states and rewind through the machine layer (21a Task 15). */
TEST(machine_snes_save_state_rewind) {
    size_t size;
    uint8_t *rom = snestu_rom(SNES_MAP_LOROM, 256, 0x02, 0x01, &size); /* 2 KiB with a battery */
    machine_t *m = machine_create(MACHINE_SNES);
    CHECK_EQ(machine_load_rom(m, rom, size), MACHINE_OK);
    free(rom);
    CHECK_EQ(machine_save_size(m), 2048);
    uint8_t save[2048];
    memset(save, 0x5A, sizeof save);
    CHECK_EQ(machine_save_read(m, save, 100), MACHINE_OK);
    CHECK_EQ(machine_save_write(m, save, sizeof save), 2048);
    CHECK(save[99] == 0x5A && save[100] == 0xFF);
    snes_debug_write(machine_snes(m), 0x700000, 1);
    CHECK_EQ(machine_save_dirty(m), 1);
    CHECK_EQ(machine_rewind_configure(m, 4u * 1024 * 1024, 1), MACHINE_OK);
    machine_run_frame(m);
    machine_run_frame(m);
    CHECK_EQ(machine_rewind_step_back(m), 1);
    size_t n = machine_state_size(m);
    CHECK(n > 0);
    uint8_t *st = malloc(n);
    CHECK_EQ(machine_state_save(m, st, n), n);
    CHECK_EQ(machine_state_load(m, st, n), MACHINE_OK);
    free(st);
    machine_destroy(m);
}

TEST(key_script_xy_and_sensors) {
    key_script_t ks = {NULL, 0, 0};
    CHECK(key_script_parse("0:X+Y,5:CW,7:TILT_LEFT+A,9:CCW+TILT_DOWN+R", &ks));
    CHECK_EQ(key_script_at(&ks, 0), (1u << 14) | (1u << 15));
    CHECK_EQ(KEY_CW, 1u << 16);
    CHECK_EQ(KEY_CCW, 1u << 17);
    CHECK_EQ(KEY_TILT_LEFT, 1u << 18);
    CHECK_EQ(KEY_TILT_DOWN, 1u << 21);
    CHECK_EQ(key_script_at(&ks, 6), KEY_CW);
    CHECK_EQ(key_script_at(&ks, 8), KEY_TILT_LEFT | GBA_KEY_A);
    CHECK_EQ(key_script_at(&ks, 100), KEY_CCW | KEY_TILT_DOWN | GBA_KEY_R);
    CHECK_EQ(key_script_at(&ks, 8) & 0xC3FF, GBA_KEY_A); /* what the tools pass to machine_set_keys */
    free(ks.ev);
}
