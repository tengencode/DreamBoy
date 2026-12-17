/* The CPU's memory and ports, and the cartridge types. SMS Power!: "Memory map", "Port map", "Peripheral ports"
 * (I/O port control, $3F / $DD), "Region detection", "Mappers" (the Sega mapper), "Codemasters mapper", "Korean
 * mapper", "Start button" (the Game Gear's port $00); SG-1000 from rcheevos' memory map of its boards. */
#include "sms_internal.h"

static uint8_t *bank_at(sms_t *s, unsigned bank) {
    return s->rom + bank % s->rom_banks * 0x4000;
}

/* The 8 KiB pages of $0000-$BFFF from the mapper's registers. */
void sms_map(sms_t *s) {
    sms_mapper_t *m = &s->mapper;
    for (int slot = 0; slot < 3; slot++) {
        /* the Codemasters $4000 register's bit 7 switches its RAM on, it is no bank bit */
        uint8_t *b = bank_at(s, m->type == SMS_MAPPER_CODEMASTERS && slot == 1 ? m->bank[1] & 0x7F : m->bank[slot]);
        s->page[slot * 2] = b, s->page[slot * 2 + 1] = b + 0x2000;
    }
    s->page_ram = 0;
    if (m->type == SMS_MAPPER_SEGA && (m->ctrl & 0x08)) { /* cartridge RAM at $8000, bit 2 picks the half */
        uint8_t *r = s->cart_ram + ((m->ctrl & 0x04) ? 0x4000 : 0);
        s->page[4] = r, s->page[5] = r + 0x2000, s->page_ram = 0x30;
    } else if (m->type == SMS_MAPPER_CODEMASTERS && (m->bank[1] & 0x80)) { /* 8 KiB at $A000 */
        s->page[5] = s->cart_ram, s->page_ram = 0x20;
    } else if (m->type == SMS_MAPPER_NONE && s->rom_size <= 0x8000) { /* the SG-1000's work RAM at $8000 */
        s->page[4] = s->page[5] = s->cart_ram, s->page_ram = 0x30;
    }
}

void sms_mapper_reset(sms_t *s) {
    sms_mapper_t *m = &s->mapper;
    const uint8_t *r = s->rom;
    *m = (sms_mapper_t){0};
    m->type = SMS_MAPPER_SEGA;
    if (s->console == SMS_CONSOLE_SG) m->type = SMS_MAPPER_NONE;
    else if (s->rom_size >= 0x8000 && (r[0x7FE6] | r[0x7FE7]) &&
             ((r[0x7FE6] | r[0x7FE7] << 8) + (r[0x7FE8] | r[0x7FE9] << 8)) == 0x10000)
        m->type = SMS_MAPPER_CODEMASTERS; /* "Codemasters header": the checksum and $10000 minus it at $7FE6 */
    m->decided = m->type != SMS_MAPPER_SEGA;
    m->bank[0] = 0, m->bank[1] = 1, m->bank[2] = m->type == SMS_MAPPER_CODEMASTERS ? 0 : 2;
    sms_map(s);
}

uint8_t sms_mem_peek(const sms_t *s, uint16_t addr) {
    if (addr >= 0xC000) return s->ram[addr & (s->console == SMS_CONSOLE_SG ? 0x3FF : SMS_RAM_SIZE - 1)];
    if (addr < 0x400 && s->mapper.type == SMS_MAPPER_SEGA) return s->rom[addr]; /* the first 1 KiB stays bank 0 */
    return s->page[addr >> 13][addr & 0x1FFF];
}

uint8_t sms_mem_read(sms_t *s, uint16_t addr) {
    uint8_t v = sms_mem_peek(s, addr);
    return s->npatches && addr < 0xC000 ? sms_cheat_read(s, addr, v) : v;
}

static void cart_ram_write(sms_t *s, uint16_t addr, uint8_t v) {
    uint8_t *p = &s->page[addr >> 13][addr & 0x1FFF];
    *p = v;
    if (s->mapper.type == SMS_MAPPER_NONE) return; /* the SG-1000's work RAM is not saved */
    uint32_t end = (uint32_t)(p - s->cart_ram) + 1;
    if (end > s->save_used) s->save_used = end;
    s->save_dirty = true;
}

static void decide(sms_t *s, int type) {
    s->mapper.type = type;
    s->mapper.decided = true;
    if (type == SMS_MAPPER_CODEMASTERS) s->mapper.bank[2] = 0;
}

void sms_mem_write(sms_t *s, uint16_t addr, uint8_t v) {
    sms_mapper_t *m = &s->mapper;
    if (addr >= 0xC000) {
        s->ram[addr & (s->console == SMS_CONSOLE_SG ? 0x3FF : SMS_RAM_SIZE - 1)] = v;
        if (addr < 0xFFFC || m->type != SMS_MAPPER_SEGA) return;
        m->decided = true; /* a Sega-mapper write: Sega for good */
        if (addr == 0xFFFC) m->ctrl = v;
        else m->bank[addr - 0xFFFD] = v;
        sms_map(s);
        return;
    }
    if (s->page_ram >> (addr >> 13) & 1) {
        cart_ram_write(s, addr, v);
        return;
    }
    if (m->type == SMS_MAPPER_NONE) return;
    if (!m->decided) {
        if (addr == 0x0000 || addr == 0x4000 || addr == 0x8000) {
            if (s->rom_size <= 0xC000) return; /* fits without a mapper: a stray write, not a register */
            decide(s, SMS_MAPPER_CODEMASTERS);
        } else if (addr == 0xA000) decide(s, SMS_MAPPER_KOREAN);
        else return;
    }
    if (m->type == SMS_MAPPER_CODEMASTERS && (addr & 0x3FFF) == 0) m->bank[addr >> 14] = v;
    else if (m->type == SMS_MAPPER_KOREAN && addr == 0xA000) m->bank[2] = v;
    else return;
    sms_map(s);
}

/* The save file: the cartridge RAM a game has used (these cartridges have no battery flag). 8 KiB while every write
 * fell in the first 8 KiB, 16 KiB while in the first half, else all 32 KiB. */
size_t sms_save_size(const sms_t *s) {
    uint32_t used = s->save_used;
    return used == 0 ? 0 : used <= 0x2000 ? 0x2000 : used <= 0x4000 ? 0x4000 : 0x8000;
}

size_t sms_save_write(const sms_t *s, uint8_t *buf, size_t cap) {
    size_t n = sms_save_size(s);
    if (!n || cap < n) return 0;
    for (size_t i = 0; i < n; i++) buf[i] = s->cart_ram[i];
    return n;
}

void sms_save_read(sms_t *s, const uint8_t *data, size_t size) {
    if (s->mapper.type == SMS_MAPPER_NONE) return;
    size_t n = size < SMS_CART_RAM ? size : SMS_CART_RAM;
    for (size_t i = 0; i < SMS_CART_RAM; i++) s->cart_ram[i] = i < n ? data[i] : 0;
    s->save_used = (uint32_t)n;
}

int sms_save_dirty(sms_t *s) {
    bool d = s->save_dirty;
    s->save_dirty = false;
    return d;
}

/* $DC: player 1's up, down, left, right, 1, 2 (0 = pressed), then player 2's up / down. */
static uint8_t port_dc(const sms_t *s) {
    return (uint8_t)~s->pad;
}

/* $DD: player 2's left / right / 1 / 2, the reset button, bit 5 1, then the two TH lines. A TH line set as an
 * output in $3F (direction bit 0) reads back its level on an overseas console and 0 on a Japanese one; as an input
 * it reads 1 (nothing plugged in). */
static uint8_t port_dd(const sms_t *s) {
    uint8_t v = 0x3F, io = s->io_ctrl;
    bool japan = s->run_region == SMS_REGION_JAPAN;
    if (io & 0x02) v |= 0x40;
    else if (!japan && (io & 0x20)) v |= 0x40;
    if (io & 0x08) v |= 0x80;
    else if (!japan && (io & 0x80)) v |= 0x80;
    return v;
}

/* The two TH lines' levels as $3F sets them: an input floats high, an output is its level bit. */
static unsigned th_levels(uint8_t io) {
    return ((io & 0x02) || (io & 0x20) ? 1u : 0u) | ((io & 0x08) || (io & 0x80) ? 2u : 0u);
}

uint8_t sms_port_in(sms_t *s, uint8_t port) {
    if (s->console == SMS_CONSOLE_GG && port <= 0x06) {
        /* $00: bit 7 Start (0 = pressed), bit 6 the region (1 = overseas), bit 5 0 = NTSC; $01-$05 the idle link
         * port (the values the 20a plan pinned from SMS Power!'s GG port notes); $06 is write-only. */
        static const uint8_t link[7] = {0x00, 0x7F, 0xFF, 0x00, 0xFF, 0x00, 0xFF};
        if (port) return link[port];
        return (uint8_t)((s->start ? 0 : 0x80) | (s->run_region == SMS_REGION_JAPAN ? 0 : 0x40));
    }
    switch (port & 0xC1) {
    case 0x40: case 0x41: return s->console == SMS_CONSOLE_SG ? 0xFF : sms_vdp_in(s, port); /* the V / H counters */
    case 0x80: case 0x81: return sms_vdp_in(s, port);
    case 0xC0: return port_dc(s);
    case 0xC1: return port_dd(s);
    default: return 0xFF;
    }
}

void sms_port_out(sms_t *s, uint8_t port, uint8_t v) {
    if (s->console == SMS_CONSOLE_GG && port <= 0x06) {
        if (port == 0x06) sms_psg_run(s), s->gg_stereo = v; /* the sound so far keeps the old sides */
        return;
    }
    switch (port & 0xC1) {
    case 0x01: /* $3F; $3E (memory control) does nothing without a BIOS */
        if (s->console == SMS_CONSOLE_SG) return;
        if (th_levels(v) & ~th_levels(s->io_ctrl)) sms_vdp_latch_h(s); /* a TH line goes 0 -> 1: the H counter latches */
        s->io_ctrl = v;
        return;
    case 0x80: case 0x81: sms_vdp_out(s, port, v); return;
    case 0x40: case 0x41: sms_psg_write(s, v); return; /* $40-$7F: the sound chip */
    default: return;
    }
}
