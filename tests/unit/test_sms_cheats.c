/* Cheats (spec §7.1; the 20a plan's Task 13): Pro Action Replay 00AA-AAVV, Game Genie ABC-DEF[-GHI], raw AAAA:VV and
 * AAAA?CC:VV. Every code here is made up. */
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

static sms_t *plain(sms_console_t c) {
    size_t size;
    uint8_t *rom = smstu_rom(64, &size);
    rom[0x2000] = rom[0x6000] = 0; /* NOPs where the program runs */
    rom[0x19F7] = 0x11;
    rom[2 * 0x4000 + 0x2123] = 0xE2; /* bank 2 at $A123: the compare value */
    rom[3 * 0x4000 + 0x2123] = 0x00;
    sms_t *s = sms_create(c);
    sms_load_rom(s, rom, size);
    free(rom);
    return s;
}

static sms_err_t one(sms_t *s, const char *text, sms_cheat_type_t type) {
    return sms_cheats_set(s, &text, &type, 1);
}

/* What the CPU reads at addr (LD A,(nn) run from RAM). */
static uint8_t cpu_read(sms_t *s, uint16_t addr) {
    const uint8_t code[] = {0x3A, (uint8_t)addr, (uint8_t)(addr >> 8)};
    smstu_exec(s, code, sizeof code);
    return (uint8_t)(sms_debug_reg(s, SMS_REG_AF) >> 8);
}

TEST(sms_par_decode) {
    int bad;
    CHECK_EQ(sms_cheat_check("00C1-23AB", SMS_CHEAT_AUTO, &bad), SMS_CHEAT_PAR);
    CHECK_EQ(bad, 0);
    CHECK_EQ(sms_cheat_check("00c1-23ab", SMS_CHEAT_PAR, &bad), SMS_CHEAT_PAR);
    CHECK_EQ(bad, 0);
    sms_cheat_check("01C1-23AB", SMS_CHEAT_AUTO, &bad); /* the first two digits are 00 */
    CHECK_EQ(bad, 1);
    sms_cheat_check("0012-3456", SMS_CHEAT_AUTO, &bad); /* ROM: no RAM to write */
    CHECK_EQ(bad, 1);
    sms_cheat_check("00C1-23A", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    sms_cheat_check("00C123AB", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
}

/* A Pro Action Replay code writes its value at the end of every frame: the system RAM (mirrored), and the cartridge
 * RAM at $8000-$BFFF while it is mapped there. */
TEST(sms_par_writes_ram) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    CHECK_EQ(one(s, "00C1-23AB 00E0-0012 0080-0077", SMS_CHEAT_AUTO), SMS_OK);
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x123], 0xAB);
    CHECK_EQ(sms_ram(s)[0x000], 0x12); /* $E000: the mirror of $C000 */
    CHECK_EQ(s->cart_ram[0], 0);       /* the cartridge RAM is not mapped */
    sms_mem_write(s, 0xFFFC, 0x08); /* the cartridge RAM on at $8000 */
    sms_run_frame(s);
    CHECK_EQ(s->cart_ram[0], 0x77);
    s->ram[0x123] = 0;
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x123], 0xAB); /* again every frame */
    sms_destroy(s);
}

/* ABC-DEF-GHI: value AB, address (F << 12 | C << 8 | D << 4 | E) ^ $F000, compare GI turned right by 2, ^ $BA.
 * 3A9-F7E: value $3A at $19F7. AB1-235-6F1: value $AB at $A123 while the byte there is ($61 ror 2) ^ $BA = $E2. */
TEST(gg_genie_decode) {
    int bad;
    CHECK_EQ(sms_cheat_check("3A9-F7E", SMS_CHEAT_AUTO, &bad), SMS_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
    CHECK_EQ(sms_cheat_check("AB1-235-6F1", SMS_CHEAT_GAME_GENIE, &bad), SMS_CHEAT_GAME_GENIE);
    CHECK_EQ(bad, 0);
    sms_cheat_check("3A9-F7", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    sms_cheat_check("3A9-F7G", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    sms_cheat_check("3A9-F73", SMS_CHEAT_AUTO, &bad); /* address $C9F7: RAM, not a read patch */
    CHECK_EQ(bad, 1);
    sms_t *s = plain(SMS_CONSOLE_GG);
    CHECK_EQ(cpu_read(s, 0x19F7), 0x11);
    CHECK_EQ(one(s, "3A9-F7E", SMS_CHEAT_AUTO), SMS_OK);
    CHECK_EQ(cpu_read(s, 0x19F7), 0x3A);
    CHECK_EQ(sms_debug_peek(s, 0x19F7), 0x11); /* the debug view shows the cartridge itself */
    sms_destroy(s);
}

TEST(gg_genie_patches_reads) {
    sms_t *s = plain(SMS_CONSOLE_GG);
    CHECK_EQ(one(s, "AB1-235-6F1", SMS_CHEAT_GAME_GENIE), SMS_OK);
    CHECK_EQ(cpu_read(s, 0xA123), 0xAB); /* bank 2 in slot 2: $E2 there */
    sms_mem_write(s, 0xFFFF, 3);         /* bank 3: $00, not the compare */
    CHECK_EQ(cpu_read(s, 0xA123), 0x00);
    sms_mem_write(s, 0xFFFF, 2);
    CHECK_EQ(cpu_read(s, 0xA123), 0xAB);
    sms_destroy(s);
}

/* Raw AAAA:VV and AAAA?CC:VV: below $C000 a read patch, from $C000 a RAM write each frame (the compare form only while
 * the byte reads CC). */
TEST(sms_raw_codes) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    CHECK_EQ(one(s, "C010:55\nC011?12:34\n19F7:99", SMS_CHEAT_RAW), SMS_OK);
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x10], 0x55);
    CHECK_EQ(sms_ram(s)[0x11], 0x00); /* not $12: left alone */
    s->ram[0x11] = 0x12;
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x11], 0x34);
    CHECK_EQ(cpu_read(s, 0x19F7), 0x99);
    sms_destroy(s);
    s = plain(SMS_CONSOLE_SG); /* the SG-1000's 1 KiB, mirrored */
    CHECK_EQ(one(s, "C410:66", SMS_CHEAT_AUTO), SMS_OK);
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x10], 0x66);
    sms_destroy(s);
}

TEST(sms_cheat_check_lines) {
    int bad;
    sms_cheat_check("00C1-23AB\n\nzzz", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 3); /* blank lines count */
    CHECK_EQ(sms_cheat_check("00C1-23AB+C010:55 3A9-F7E", SMS_CHEAT_AUTO, &bad), SMS_CHEAT_PAR); /* its first code */
    CHECK_EQ(bad, 0);
    sms_cheat_check("C010:55", SMS_CHEAT_PAR, &bad); /* a raw code is no Pro Action Replay code */
    CHECK_EQ(bad, 1);
    sms_cheat_check("00C1-23AB", SMS_CHEAT_RAW, &bad);
    CHECK_EQ(bad, 1);
    sms_cheat_check("", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 1);
    sms_cheat_check("C000:1\n\n0100:2 C001?3:4", SMS_CHEAT_AUTO, &bad);
    CHECK_EQ(bad, 0);
}

/* At most 256 codes; a refused set leaves none on. Another ROM drops them. */
TEST(sms_cheats_too_many) {
    sms_t *s = plain(SMS_CONSOLE_SMS);
    CHECK_EQ(one(s, "C010:55", SMS_CHEAT_AUTO), SMS_OK);
    char *text = malloc(257 * 9 + 1);
    text[0] = 0;
    for (int i = 0; i < 257; i++) strcat(text, "C020:01\n");
    CHECK_EQ(one(s, text, SMS_CHEAT_AUTO), SMS_ERR_CHEAT);
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x10], 0x00);
    text[256 * 8] = 0;
    CHECK_EQ(one(s, text, SMS_CHEAT_AUTO), SMS_OK);
    CHECK_EQ(one(s, "C010:55", SMS_CHEAT_AUTO), SMS_OK);
    size_t size;
    uint8_t *rom = smstu_rom(32, &size);
    sms_load_rom(s, rom, size);
    free(rom);
    sms_run_frame(s);
    CHECK_EQ(sms_ram(s)[0x10], 0x00);
    free(text);
    sms_destroy(s);
}

/* No state holds cheats: a machine with a cheat on saves what an untouched twin saves. */
TEST(sms_cheats_not_in_state) {
    sms_t *a = plain(SMS_CONSOLE_SMS), *b = plain(SMS_CONSOLE_SMS);
    CHECK_EQ(one(a, "AB1-235-6F1", SMS_CHEAT_AUTO), SMS_OK); /* (an address the frame's NOPs never reach) */
    CHECK_EQ(cpu_read(a, 0xA123), 0xAB);
    CHECK_EQ(cpu_read(b, 0xA123), 0xE2);
    cpu_read(a, 0x0100), cpu_read(b, 0x0100); /* the same A in both again */
    sms_run_frame(a);
    sms_run_frame(b);
    size_t size = sms_state_size(a);
    uint8_t *sa = malloc(size), *sb = malloc(size);
    sms_state_save(a, sa, size);
    sms_state_save(b, sb, size);
    CHECK(!memcmp(sa, sb, size));
    CHECK_EQ(sms_state_load(b, sa, size), SMS_OK);
    CHECK_EQ(cpu_read(b, 0xA123), 0xE2); /* no cheat came with it */
    free(sa);
    free(sb);
    sms_destroy(a);
    sms_destroy(b);
}
