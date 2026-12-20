/* 21b's guards: plain and DSP-1 cartridges never enter the chips' code, and their states stay byte for byte 21a's
 * (Review Focus 5 of the 21b plan). The pinned numbers were taken from the 21a code before any 21b change. */
#include <stdlib.h>

#include "snestestutil.h"
#include "test.h"

static snes_t *own_rom(const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", OWN_ROMS_DIR, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc((size_t)n);
    snes_t *s = NULL;
    if (rom && fread(rom, 1, (size_t)n, f) == (size_t)n) {
        s = snes_create();
        if (snes_load_rom(s, rom, (size_t)n) != SNES_OK) snes_destroy(s), s = NULL;
    }
    free(rom);
    fclose(f);
    return s;
}

static const char *const roms[] = {"snes_demo.sfc", "snes_hirom.sfc", "snes_dsp1.sfc"};

TEST(snes_fx_plain_states_unchanged) {
    static const size_t sizes[] = {389198, 387138, 387268};
    /* Pinned again in 21b Task 5: the $43xx registers now power on $FF (snes_dma_power_on_ff), so the channels these
     * ROMs never touch hold $FF in the DMA chunk; before that the three were 0x8AC2E1DE, 0x7C96378F, 0x35DFBF47. */
    static const uint32_t crcs[] = {0x2E2DFD43, 0xB0556476, 0xF33AEF34};
    for (int i = 0; i < 3; i++) {
        snes_t *s = own_rom(roms[i]);
        CHECK(s != NULL);
        if (!s) continue;
        for (int f = 0; f < 100; f++) snes_run_frame(s);
        size_t n = snes_state_size(s);
        uint8_t *buf = malloc(n);
        CHECK_EQ(snes_state_save(s, buf, n), n);
        uint32_t crc = snestu_crc32(buf, n);
        CHECK_EQ(n, sizes[i]);
        CHECK_EQ(crc, crcs[i]);
        free(buf);
        snes_destroy(s);
    }
}

TEST(snes_fx_plain_never_enters) {
    for (int i = 0; i < 3; i++) {
        snes_t *s = own_rom(roms[i]);
        CHECK(s != NULL);
        if (!s) continue;
        for (int f = 0; f < 300; f++) snes_run_frame(s);
        CHECK_EQ(snes_debug_chip_entries(s), 0);
        snes_destroy(s);
    }
}
