#include <stdlib.h>
#include <string.h>

#include "snestestutil.h"
#include "test.h"

/* Task 17: the RetroAchievements memory view (rcheevos' console 3): WRAM at 0, the cartridge RAM at 0x020000 as far
 * as it goes, nothing at the SA-1's 0x0A0000 in 21a. */

TEST(snes_ra_peek_map) {
    snes_t *s = snestu_machine(SNES_MAP_LOROM, 512, 0x02, 0x03); /* 8 KiB of cartridge RAM */
    for (int i = 0; i < 0x20000; i++) s->wram[i] = (uint8_t)(i * 7);
    for (int i = 0; i < 0x2000; i++) s->sram[i] = (uint8_t)(i * 3 + 1);
    uint8_t buf[64];
    CHECK_EQ(snes_ra_peek(s, 0, buf, 16), 16);
    CHECK(memcmp(buf, s->wram, 16) == 0);
    CHECK_EQ(snes_ra_peek(s, 0x1FFF8, buf, 16), 16); /* WRAM's end runs on into the cartridge RAM */
    CHECK(memcmp(buf, s->wram + 0x1FFF8, 8) == 0);
    CHECK(memcmp(buf + 8, s->sram, 8) == 0);
    CHECK_EQ(snes_ra_peek(s, 0x021FF0, buf, 32), 16); /* the RAM ends at 8 KiB */
    CHECK(memcmp(buf, s->sram + 0x1FF0, 16) == 0);
    CHECK_EQ(snes_ra_peek(s, 0x022000, buf, 1), 0);
    CHECK_EQ(snes_ra_peek(s, 0x0A0000, buf, 1), 0); /* the SA-1's I-RAM: not in 21a */
    CHECK_EQ(snes_ra_peek(s, 0xFFFFFFF8u, buf, 16), 0);
    snes_destroy(s);
    s = snestu_machine(SNES_MAP_LOROM, 512, 0x00, 0x00); /* no cartridge RAM */
    CHECK_EQ(snes_ra_peek(s, 0x1FFF0, buf, 32), 16);
    CHECK_EQ(snes_ra_peek(s, 0x020000, buf, 1), 0);
    snes_destroy(s);
}

TEST(snes_ra_peek_sa1) {
    /* An SA-1 cartridge: BW-RAM as the cartridge RAM (256 KiB here), and I-RAM at 0x0A0000-0x0A07FF. */
    snes_t *s = snestu_sa1_machine(1024, 0x35, 8);
    for (int i = 0; i < 0x40000; i++) s->sram[i] = (uint8_t)(i * 5 + 2);
    for (int i = 0; i < 0x800; i++) s->sa1.iram[i] = (uint8_t)(i * 11 + 3);
    uint8_t buf[64];
    CHECK_EQ(snes_ra_peek(s, 0x05FFF0, buf, 32), 16); /* the RAM's end */
    CHECK(memcmp(buf, s->sram + 0x3FFF0, 16) == 0);
    CHECK_EQ(snes_ra_peek(s, 0x060000, buf, 1), 0);
    CHECK_EQ(snes_ra_peek(s, 0x09FFFF, buf, 4), 0);
    CHECK_EQ(snes_ra_peek(s, 0x0A0000, buf, 16), 16);
    CHECK(memcmp(buf, s->sa1.iram, 16) == 0);
    CHECK_EQ(snes_ra_peek(s, 0x0A07F8, buf, 16), 8); /* I-RAM's end */
    CHECK(memcmp(buf, s->sa1.iram + 0x7F8, 8) == 0);
    CHECK_EQ(snes_ra_peek(s, 0x0A0800, buf, 1), 0);
    snes_destroy(s);
}

TEST(snes_ra_peek_no_side_effects) {
    snes_t *s = snestu_machine(SNES_MAP_HIROM, 512, 0x02, 0x05);
    const char *text = "C9F7-8FDD 7E0010FF";
    snes_cheat_type_t type = SNES_CHEAT_AUTO;
    CHECK_EQ(snes_cheats_set(s, &text, &type, 1), SNES_OK);
    snes_run_frame(s);
    size_t n = snes_state_size(s);
    uint8_t *a = malloc(n), *b = malloc(n), buf[256];
    CHECK_EQ(snes_state_save(s, a, n), n);
    uint32_t got = 0;
    for (uint32_t i = 0; i < 1000; i++) got += snes_ra_peek(s, i * 0xA5Bu % 0x0B0000, buf, 256);
    CHECK(got > 0);
    CHECK_EQ(snes_state_save(s, b, n), n);
    CHECK(memcmp(a, b, n) == 0);
    free(a);
    free(b);
    snes_destroy(s);
}
