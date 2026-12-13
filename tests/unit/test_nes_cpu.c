/* The 6502: power-on and reset, loads and stores in every addressing mode, cycle counts, the dummy reads and writes,
 * a jammed CPU. Single instructions run from RAM at $0700 (nestu_exec). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nestestutil.h"
#include "test.h"

#define BOOT(...)                                 \
    static const uint8_t code_[] = {__VA_ARGS__}; \
    nes_t *n = nestu_boot(code_, sizeof code_)

#define EXEC(n, ...)                                \
    do {                                            \
        static const uint8_t c_[] = {__VA_ARGS__}; \
        nestu_exec(n, c_, sizeof c_);               \
    } while (0)

static uint16_t reg(const nes_t *n, int r) {
    return nes_debug_reg(n, r);
}

TEST(nes_cpu_power_on) {
    BOOT(0xA9, 0x12,  /* LDA #$12 */
         0xA2, 0x34,  /* LDX #$34 */
         0xEA);       /* NOP */
    CHECK_EQ(reg(n, NES_REG_PC), 0x8000);
    CHECK_EQ(reg(n, NES_REG_S), 0xFD);
    CHECK_EQ(reg(n, NES_REG_P), 0x24);
    CHECK_EQ(reg(n, NES_REG_A), 0);
    CHECK_EQ(reg(n, NES_REG_X), 0);
    CHECK_EQ(reg(n, NES_REG_Y), 0);
    CHECK_EQ(nes_debug_cycles(n), 7);
    CHECK_EQ(nestu_step(n), 2);
    CHECK_EQ(nestu_step(n), 2);
    CHECK_EQ(reg(n, NES_REG_A), 0x12);
    CHECK_EQ(reg(n, NES_REG_X), 0x34);
    CHECK_EQ(reg(n, NES_REG_PC), 0x8004);

    /* The reset button: the registers stay, S goes down by 3, I is set, the reset vector again. */
    nes_debug_set_reg(n, NES_REG_P, 0x20);
    nes_debug_press_reset(n);
    CHECK_EQ(reg(n, NES_REG_PC), 0x8000);
    CHECK_EQ(reg(n, NES_REG_S), 0xFA);
    CHECK_EQ(reg(n, NES_REG_P), 0x24);
    CHECK_EQ(reg(n, NES_REG_A), 0x12);
    CHECK_EQ(nes_debug_cycles(n), 7 + 2 + 2 + 7);

    /* P keeps bit 5 set and has no B flag. */
    nes_debug_set_reg(n, NES_REG_P, 0xDB);
    CHECK_EQ(reg(n, NES_REG_P), 0xEB);

    /* Power off and on: RAM and registers as at the start. */
    n->ram[0x10] = 5;
    nes_reset(n);
    CHECK_EQ(n->ram[0x10], 0);
    CHECK_EQ(reg(n, NES_REG_A), 0);
    CHECK_EQ(reg(n, NES_REG_S), 0xFD);
    CHECK_EQ(reg(n, NES_REG_P), 0x24);
    CHECK_EQ(reg(n, NES_REG_PC), 0x8000);
    CHECK_EQ(nes_debug_cycles(n), 7);
    nes_destroy(n);
}

TEST(nes_cpu_loads_stores) {
    BOOT(0xEA);
    uint8_t *ram = n->ram;
    ram[0xFF] = 0x34, ram[0x00] = 0x02; /* the pointer at $FF takes its high byte from $00: $0234 */
    ram[0x10] = 0x42;
    ram[0x234] = 0x77, ram[0x235] = 0x55, ram[0x236] = 0x66;

    EXEC(n, 0xA9, 0x80); /* LDA #$80 */
    CHECK_EQ(reg(n, NES_REG_A), 0x80);
    CHECK_EQ(reg(n, NES_REG_P), 0xA4);
    EXEC(n, 0xA9, 0x00);
    CHECK_EQ(reg(n, NES_REG_P), 0x26);
    EXEC(n, 0xA5, 0x10); /* LDA $10 */
    CHECK_EQ(reg(n, NES_REG_A), 0x42);
    nes_debug_set_reg(n, NES_REG_X, 1);
    EXEC(n, 0xB5, 0xFF); /* LDA $FF,X: $00, not $0100 */
    CHECK_EQ(reg(n, NES_REG_A), 0x02);
    nes_debug_set_reg(n, NES_REG_X, 0x20);
    EXEC(n, 0xB5, 0xF0);
    CHECK_EQ(reg(n, NES_REG_A), 0x42);
    EXEC(n, 0xAD, 0x34, 0x02); /* LDA $0234 */
    CHECK_EQ(reg(n, NES_REG_A), 0x77);
    nes_debug_set_reg(n, NES_REG_X, 1);
    EXEC(n, 0xBD, 0x34, 0x02); /* LDA $0234,X */
    CHECK_EQ(reg(n, NES_REG_A), 0x55);
    nes_debug_set_reg(n, NES_REG_Y, 2);
    EXEC(n, 0xB9, 0x34, 0x02); /* LDA $0234,Y */
    CHECK_EQ(reg(n, NES_REG_A), 0x66);
    nes_debug_set_reg(n, NES_REG_X, 0);
    EXEC(n, 0xA1, 0xFF); /* LDA ($FF,X) */
    CHECK_EQ(reg(n, NES_REG_A), 0x77);
    nes_debug_set_reg(n, NES_REG_X, 1);
    EXEC(n, 0xA1, 0xFE); /* ($FE + 1) = $FF */
    CHECK_EQ(reg(n, NES_REG_A), 0x77);
    nes_debug_set_reg(n, NES_REG_Y, 1);
    EXEC(n, 0xB1, 0xFF); /* LDA ($FF),Y */
    CHECK_EQ(reg(n, NES_REG_A), 0x55);

    EXEC(n, 0xA2, 0x81); /* LDX # */
    CHECK_EQ(reg(n, NES_REG_X), 0x81);
    CHECK_EQ(reg(n, NES_REG_P), 0xA4);
    EXEC(n, 0xA6, 0x10); /* LDX zp */
    CHECK_EQ(reg(n, NES_REG_X), 0x42);
    nes_debug_set_reg(n, NES_REG_Y, 0x11);
    EXEC(n, 0xB6, 0xFF); /* LDX zp,Y: ($FF + $11) & $FF = $10 */
    CHECK_EQ(reg(n, NES_REG_X), 0x42);
    EXEC(n, 0xAE, 0x34, 0x02); /* LDX abs */
    CHECK_EQ(reg(n, NES_REG_X), 0x77);
    nes_debug_set_reg(n, NES_REG_Y, 1);
    EXEC(n, 0xBE, 0x34, 0x02); /* LDX abs,Y */
    CHECK_EQ(reg(n, NES_REG_X), 0x55);

    EXEC(n, 0xA0, 0x7F); /* LDY # */
    CHECK_EQ(reg(n, NES_REG_Y), 0x7F);
    CHECK_EQ(reg(n, NES_REG_P), 0x24);
    EXEC(n, 0xA4, 0x10); /* LDY zp */
    CHECK_EQ(reg(n, NES_REG_Y), 0x42);
    nes_debug_set_reg(n, NES_REG_X, 0x11);
    EXEC(n, 0xB4, 0xFF); /* LDY zp,X */
    CHECK_EQ(reg(n, NES_REG_Y), 0x42);
    EXEC(n, 0xAC, 0x34, 0x02); /* LDY abs */
    CHECK_EQ(reg(n, NES_REG_Y), 0x77);
    nes_debug_set_reg(n, NES_REG_X, 1);
    EXEC(n, 0xBC, 0x34, 0x02); /* LDY abs,X */
    CHECK_EQ(reg(n, NES_REG_Y), 0x55);

    nes_debug_set_reg(n, NES_REG_A, 0xA1);
    nes_debug_set_reg(n, NES_REG_X, 0x02);
    nes_debug_set_reg(n, NES_REG_Y, 0x03);
    EXEC(n, 0x85, 0x40); /* STA zp */
    CHECK_EQ(ram[0x40], 0xA1);
    EXEC(n, 0x95, 0xFF); /* STA zp,X: $01, not $0101 */
    CHECK_EQ(ram[0x01], 0xA1);
    CHECK_EQ(ram[0x101], 0);
    EXEC(n, 0x8D, 0x00, 0x03); /* STA abs */
    CHECK_EQ(ram[0x300], 0xA1);
    EXEC(n, 0x9D, 0x00, 0x03); /* STA abs,X */
    CHECK_EQ(ram[0x302], 0xA1);
    EXEC(n, 0x99, 0x00, 0x03); /* STA abs,Y */
    CHECK_EQ(ram[0x303], 0xA1);
    ram[0x50] = 0x10, ram[0x51] = 0x04;
    EXEC(n, 0x81, 0x4E); /* STA ($4E,X) = ($50) */
    CHECK_EQ(ram[0x410], 0xA1);
    EXEC(n, 0x91, 0x50); /* STA ($50),Y */
    CHECK_EQ(ram[0x413], 0xA1);
    CHECK_EQ(reg(n, NES_REG_P), 0x24); /* stores leave the flags (as LDY $0234,X left them) */

    nes_debug_set_reg(n, NES_REG_X, 0x5A);
    EXEC(n, 0x86, 0x41); /* STX zp */
    CHECK_EQ(ram[0x41], 0x5A);
    EXEC(n, 0x96, 0xFF); /* STX zp,Y: $02 */
    CHECK_EQ(ram[0x02], 0x5A);
    EXEC(n, 0x8E, 0x10, 0x03); /* STX abs */
    CHECK_EQ(ram[0x310], 0x5A);
    nes_debug_set_reg(n, NES_REG_X, 0x02);
    EXEC(n, 0x84, 0x42); /* STY zp */
    CHECK_EQ(ram[0x42], 0x03);
    EXEC(n, 0x94, 0xFF); /* STY zp,X: $01 */
    CHECK_EQ(ram[0x01], 0x03);
    EXEC(n, 0x8C, 0x20, 0x03); /* STY abs */
    CHECK_EQ(ram[0x320], 0x03);

    ram[0x2FF] = 0x34, ram[0x200] = 0x12, ram[0x300] = 0x56;
    EXEC(n, 0x6C, 0xFF, 0x02); /* JMP ($02FF): the high byte from $0200 */
    CHECK_EQ(reg(n, NES_REG_PC), 0x1234);
    EXEC(n, 0x4C, 0x78, 0x56); /* JMP $5678 */
    CHECK_EQ(reg(n, NES_REG_PC), 0x5678);
    nes_destroy(n);
}

/* Every opcode's cycles with no page crossed and no branch taken (NESdev wiki, "6502 cycle times"); 0: KIL. */
static const uint8_t cycles[256] = {
    7, 6, 0, 8, 3, 3, 5, 5, 3, 2, 2, 2, 4, 4, 6, 6, /* 0x00 */
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7, /* 0x10 */
    6, 6, 0, 8, 3, 3, 5, 5, 4, 2, 2, 2, 4, 4, 6, 6, /* 0x20 */
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7, /* 0x30 */
    6, 6, 0, 8, 3, 3, 5, 5, 3, 2, 2, 2, 3, 4, 6, 6, /* 0x40 */
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7, /* 0x50 */
    6, 6, 0, 8, 3, 3, 5, 5, 4, 2, 2, 2, 5, 4, 6, 6, /* 0x60 */
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7, /* 0x70 */
    2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4, /* 0x80 */
    2, 6, 0, 6, 4, 4, 4, 4, 2, 5, 2, 5, 5, 5, 5, 5, /* 0x90 */
    2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4, /* 0xA0 */
    2, 5, 0, 5, 4, 4, 4, 4, 2, 4, 2, 4, 4, 4, 4, 4, /* 0xB0 */
    2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6, /* 0xC0 */
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7, /* 0xD0 */
    2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6, /* 0xE0 */
    2, 5, 0, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7, /* 0xF0 */
};

TEST(nes_cpu_cycles_table) {
    BOOT(0xEA);
    static const uint8_t branch_flag[4] = {0x80, 0x40, 0x01, 0x02}; /* N V C Z */
    for (int op = 0; op < 256; op++) {
        if (!cycles[op]) continue;
        n->ram[0x10] = 0x00, n->ram[0x11] = 0x02; /* ($10,X) and ($10),Y point at $0200 */
        nes_debug_set_reg(n, NES_REG_X, 0);
        nes_debug_set_reg(n, NES_REG_Y, 0);
        nes_debug_set_reg(n, NES_REG_S, 0xFD);
        uint8_t p = 0x24;
        if ((op & 0x1F) == 0x10 && !(op & 0x20)) p |= branch_flag[op >> 6]; /* branches not taken */
        nes_debug_set_reg(n, NES_REG_P, p);
        const uint8_t code[3] = {(uint8_t)op, 0x10, 0x02};
        uint64_t got = nestu_exec(n, code, 3);
        if (got != cycles[op]) {
            fprintf(stderr, "  opcode %02X: %llu cycles, want %u\n", op, (unsigned long long)got, cycles[op]);
            test_fail();
        }
    }

    /* A page crossed costs a read one more cycle; writes and read-modify-writes always take the extra cycle. */
    nes_debug_set_reg(n, NES_REG_X, 0x20);
    nes_debug_set_reg(n, NES_REG_Y, 0x20);
    static const struct { uint8_t op, cycles; } crossed[] = {
        {0xBD, 5}, {0xB9, 5}, {0xBF, 5}, {0x1C, 5}, {0x9D, 5}, {0x99, 5}, {0x1E, 7}, {0x1B, 7},
    };
    for (size_t i = 0; i < sizeof crossed / sizeof crossed[0]; i++) {
        const uint8_t code[3] = {crossed[i].op, 0xF0, 0x02}; /* $02F0 + $20 */
        nes_debug_set_reg(n, NES_REG_X, 0x20); /* LAX changes X */
        CHECK_EQ(nestu_exec(n, code, 3), crossed[i].cycles);
    }
    static const struct { uint8_t op, cycles; } crossed_zpy[] = {{0xB1, 6}, {0xB3, 6}, {0x91, 6}, {0x13, 8}};
    for (size_t i = 0; i < sizeof crossed_zpy / sizeof crossed_zpy[0]; i++) {
        n->ram[0x10] = 0xF0, n->ram[0x11] = 0x02;
        const uint8_t code[2] = {crossed_zpy[i].op, 0x10};
        CHECK_EQ(nestu_exec(n, code, 2), crossed_zpy[i].cycles);
    }

    /* Branches: 2 not taken, 3 taken, 4 taken into another page. */
    nes_debug_set_reg(n, NES_REG_P, 0x24); /* Z clear */
    const uint8_t beq[2] = {0xF0, 0x02}, bne[2] = {0xD0, 0x02}, bne_back[2] = {0xD0, 0xFC};
    CHECK_EQ(nestu_exec(n, beq, 2), 2);
    CHECK_EQ(reg(n, NES_REG_PC), 0x0702);
    CHECK_EQ(nestu_exec(n, bne, 2), 3);
    CHECK_EQ(reg(n, NES_REG_PC), 0x0704);
    CHECK_EQ(nestu_exec(n, bne_back, 2), 4);
    CHECK_EQ(reg(n, NES_REG_PC), 0x06FE);
    n->ram[0x7F0] = 0xD0, n->ram[0x7F1] = 0x20;
    nes_debug_set_reg(n, NES_REG_PC, 0x07F0);
    CHECK_EQ(nestu_step(n), 4);
    CHECK_EQ(reg(n, NES_REG_PC), 0x0812);
    nes_destroy(n);
}

static void check_access(int i, uint16_t addr, uint8_t v, bool write) {
    CHECK(i < nestu_logged);
    CHECK_EQ(nestu_log[i].addr, addr);
    CHECK_EQ(nestu_log[i].v, v);
    CHECK_EQ(nestu_log[i].write, write);
}

TEST(nes_cpu_dummy_accesses) {
    BOOT(0xEA);
    n->ram[0x300] = 5;
    nestu_log_on(n);
    EXEC(n, 0xEE, 0x00, 0x03); /* INC $0300: read, write the old value, write the new */
    CHECK_EQ(nestu_logged, 6);
    check_access(3, 0x0300, 5, false);
    check_access(4, 0x0300, 5, true);
    check_access(5, 0x0300, 6, true);

    n->ram[0x210] = 0x11, n->ram[0x310] = 0x22;
    nes_debug_set_reg(n, NES_REG_X, 0x20);
    nestu_log_on(n);
    EXEC(n, 0xBD, 0xF0, 0x02); /* LDA $02F0,X: first the address without the carry */
    CHECK_EQ(nestu_logged, 5);
    check_access(3, 0x0210, 0x11, false);
    check_access(4, 0x0310, 0x22, false);
    CHECK_EQ(reg(n, NES_REG_A), 0x22);

    n->ram[0x10] = 0xF0, n->ram[0x11] = 0x02;
    nes_debug_set_reg(n, NES_REG_Y, 0x20);
    nestu_log_on(n);
    EXEC(n, 0xB1, 0x10); /* LDA ($10),Y */
    CHECK_EQ(nestu_logged, 6);
    check_access(4, 0x0210, 0x11, false);
    check_access(5, 0x0310, 0x22, false);

    nes_debug_set_reg(n, NES_REG_X, 1);
    nestu_log_on(n);
    EXEC(n, 0x9D, 0x00, 0x03); /* STA $0300,X: the extra read without a page crossed */
    CHECK_EQ(nestu_logged, 5);
    CHECK_EQ(nestu_log[3].addr, 0x0301);
    CHECK(!nestu_log[3].write);
    check_access(4, 0x0301, 0x22, true);

    nestu_log_on(n);
    EXEC(n, 0xEA); /* NOP: the byte after it is read */
    CHECK_EQ(nestu_logged, 2);
    CHECK_EQ(nestu_log[1].addr, 0x0701);
    n->debug_hook = NULL;
    nes_destroy(n);
}

TEST(nes_cpu_jam_frame_returns) {
    BOOT(0x02); /* KIL */
    nes_run_frame(n); /* from power-on to line 240: a short first frame */
    uint64_t total = 0;
    for (int i = 0; i < 3; i++) {
        uint64_t before = nes_debug_cycles(n);
        nes_run_frame(n);
        uint64_t frame = nes_debug_cycles(n) - before;
        CHECK(frame == 29780 || frame == 29781);
        total += frame;
    }
    CHECK(total == 89341 || total == 89342);
    CHECK_EQ(reg(n, NES_REG_PC), 0x8001);
    CHECK_EQ(nestu_step(n), 1); /* jammed: a cycle a step */
    CHECK_EQ(reg(n, NES_REG_PC), 0x8001);
    nes_debug_press_reset(n); /* only the reset button lets go */
    CHECK_EQ(reg(n, NES_REG_PC), 0x8000);
    nes_destroy(n);

}

TEST(nes_cpu_frame_carries_overrun) {
    BOOT(0x4C, 0x00, 0x80); /* JMP $8000: a frame ends at an instruction boundary; the next one is shorter */
    nes_run_frame(n);
    uint64_t start = nes_debug_cycles(n);
    for (int i = 0; i < 4; i++) nes_run_frame(n);
    uint64_t ran = nes_debug_cycles(n) - start;
    CHECK(ran * 3 + 8 >= 4 * 89342 && ran * 3 <= 4 * 89342 + 8); /* the picture chip's frames: no drift */
    nes_destroy(n);
}

TEST(nes_cpu_open_bus) {
    BOOT(0xEA);
    EXEC(n, 0xAD, 0x00, 0x50); /* LDA $5000: nothing there, the address's high byte is still on the bus */
    CHECK_EQ(reg(n, NES_REG_A), 0x50);
    EXEC(n, 0xAD, 0x18, 0x40); /* $4018-$401F: the CPU's test registers, open bus */
    CHECK_EQ(reg(n, NES_REG_A), 0x40);
    CHECK_EQ(nes_debug_peek(n, 0x5000), 0);
    nes_destroy(n);

    nes_t *empty = nes_create(); /* no game: nothing to read, nothing crashes */
    CHECK_EQ(nes_debug_peek(empty, 0x8000), 0);
    nes_reset(empty);
    nes_run_frame(empty);
    nes_destroy(empty);
}

/* The standard controller on port 1 (NESdev wiki, "Standard controller"): strobe with bit 0 of $4016, then each read
 * of $4016 gives the next button in bit 0 - A, B, Select, Start, Up, Down, Left, Right - then 1s. Bits 5-7 are open
 * bus ($40 after an absolute read of $4016), 1-4 zero. Port 2 ($4017) has nothing plugged in. */
static void strobe(nes_t *n, uint8_t v) { /* STA $4016 with A = v */
    nes_debug_set_reg(n, NES_REG_A, v);
    EXEC(n, 0x8D, 0x16, 0x40);
}

TEST(nes_controller_port) {
    BOOT(0xEA);
    nes_set_keys(n, NES_KEY_A | NES_KEY_START | NES_KEY_UP | NES_KEY_RIGHT);
    strobe(n, 1);
    EXEC(n, 0xAD, 0x16, 0x40); /* LDA $4016: while strobing, A again and again */
    CHECK_EQ(reg(n, NES_REG_A), 0x41);
    EXEC(n, 0xAD, 0x16, 0x40);
    CHECK_EQ(reg(n, NES_REG_A), 0x41);
    strobe(n, 0);       /* the buttons are latched */
    nes_set_keys(n, 0); /* too late for this read-out */
    static const uint8_t want[] = {1, 0, 0, 1, 1, 0, 0, 1, 1, 1};
    for (int i = 0; i < 10; i++) {
        EXEC(n, 0xAD, 0x16, 0x40);
        CHECK_EQ(reg(n, NES_REG_A), 0x40 | want[i]);
    }
    EXEC(n, 0xAD, 0x17, 0x40); /* port 2: nothing */
    CHECK_EQ(reg(n, NES_REG_A), 0x40);
    nes_set_keys(n, NES_KEY_B | NES_KEY_DOWN | NES_KEY_LEFT);
    strobe(n, 1);
    strobe(n, 0);
    static const uint8_t want2[] = {0, 1, 0, 0, 0, 1, 1, 0};
    for (int i = 0; i < 8; i++) {
        EXEC(n, 0xAD, 0x16, 0x40);
        CHECK_EQ(reg(n, NES_REG_A) & 1, want2[i]);
    }
    nes_destroy(n);
}
