/* The cartridge: the size checks, the copier header, the CRC, the ROM buffer. */
#include <stdlib.h>
#include <string.h>

#include "sms_internal.h"

static uint32_t crc32_of(const uint8_t *data, size_t size) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

void sms_cart_free(sms_t *s) {
    free(s->rom);
    s->rom = NULL;
    s->rom_size = s->rom_banks = 0;
}

sms_err_t sms_cart_load(sms_t *s, const uint8_t *rom, size_t size) {
    if (!rom) return SMS_ERR_ROM;
    /* A copier header: 512 bytes more than a whole number of 16 KiB banks (SMS Power!, "ROM header" notes). */
    size_t skip = size % 0x4000 == 512 ? 512 : 0;
    size_t len = size - skip;
    if (len < SMS_MIN_ROM || len > SMS_MAX_ROM) return SMS_ERR_ROM;
    uint32_t banks = (uint32_t)((len + 0x3FFF) / 0x4000);
    uint8_t *copy = malloc((size_t)banks * 0x4000);
    if (!copy) return SMS_ERR_NOMEM;
    memcpy(copy, rom + skip, len);
    for (size_t i = len; i < (size_t)banks * 0x4000; i++) copy[i] = copy[i % len]; /* a short last bank repeats */
    sms_cart_free(s);
    s->rom = copy;
    s->rom_size = (uint32_t)len;
    s->rom_banks = banks;
    s->crc32 = crc32_of(rom, size);
    return SMS_OK;
}
