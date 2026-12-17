/* The Z80's interrupts: IM 0 / 1 / 2, EI's delay, DI, NMI, RETN / RETI, HALT; a frame always ends. */
#include <stdlib.h>
#include <string.h>

#include "smstestutil.h"
#include "test.h"

#define REG(s, r) sms_debug_reg(s, SMS_REG_##r)
#define SET(s, r, v) sms_debug_set_reg(s, SMS_REG_##r, v)
#define BOOT(...) smstu_boot(SMS_CONSOLE_SMS, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

TEST(sms_z80_interrupts) {
    /* IM 1, and EI takes effect after the next instruction */
    sms_t *s = BOOT(0xED, 0x56, 0xFB, 0x00, 0x00, 0x00);
    smstu_step(s); /* JP $0100 */
    smstu_step(s); /* IM 1 */
    CHECK_EQ(smstu_step(s), 4); /* EI */
    CHECK_EQ(REG(s, IFF1), 1);
    CHECK_EQ(REG(s, IFF2), 1);
    sms_z80_irq(s, 1);
    CHECK_EQ(smstu_step(s), 4); /* the NOP after EI runs first */
    CHECK_EQ(REG(s, PC), 0x0104);
    uint16_t sp = REG(s, SP);
    CHECK_EQ(smstu_step(s), 13); /* RST $38 */
    CHECK_EQ(REG(s, PC), 0x0038);
    CHECK_EQ(REG(s, WZ), 0x0038);
    CHECK_EQ(REG(s, SP), (uint16_t)(sp - 2));
    CHECK_EQ(sms_debug_peek(s, (uint16_t)(sp - 2)), 0x04);
    CHECK_EQ(sms_debug_peek(s, (uint16_t)(sp - 1)), 0x01);
    CHECK_EQ(REG(s, IFF1), 0);
    CHECK_EQ(REG(s, IFF2), 0);
    sms_z80_irq(s, 0);
    smstu_step(s);               /* EI */
    CHECK_EQ(smstu_step(s), 14); /* RETI */
    CHECK_EQ(REG(s, PC), 0x0104);
    CHECK_EQ(REG(s, IFF1), 1);
    sms_destroy(s);

    /* IM 2 through I and the bus value $FF */
    s = BOOT(0xED, 0x5E, 0xFB, 0x00, 0x00);
    s->ram[0xFF] = 0x00, s->ram[0x100] = 0x02; /* the vector at $C0FF: $0200 */
    SET(s, I, 0xC0);
    smstu_step(s), smstu_step(s), smstu_step(s);
    sms_z80_irq(s, 1);
    smstu_step(s);
    CHECK_EQ(smstu_step(s), 19);
    CHECK_EQ(REG(s, PC), 0x0200);
    sms_destroy(s);

    /* IM 0 takes $FF as RST $38 */
    s = BOOT(0xED, 0x46, 0xFB, 0x00, 0x00);
    smstu_step(s), smstu_step(s), smstu_step(s);
    CHECK_EQ(REG(s, IM), 0);
    sms_z80_irq(s, 1);
    smstu_step(s);
    CHECK_EQ(smstu_step(s), 13);
    CHECK_EQ(REG(s, PC), 0x0038);
    sms_destroy(s);

    /* DI at once: EI; DI with the line held never enters */
    s = BOOT(0xFB, 0xF3, 0x00, 0x00);
    sms_z80_irq(s, 1);
    for (int i = 0; i < 5; i++) smstu_step(s);
    CHECK_EQ(REG(s, PC), 0x0104);
    CHECK_EQ(REG(s, IFF1), 0);
    sms_destroy(s);

    /* NMI: $0066 in 11 T-states, IFF1 = 0, IFF2 kept; RETN copies IFF2 back */
    s = BOOT(0xFB, 0x00, 0x00);
    smstu_step(s), smstu_step(s);
    sms_z80_nmi(s);
    CHECK_EQ(smstu_step(s), 11);
    CHECK_EQ(REG(s, PC), 0x0066);
    CHECK_EQ(REG(s, IFF1), 0);
    CHECK_EQ(REG(s, IFF2), 1);
    CHECK_EQ(smstu_step(s), 14); /* RETN, back after the EI */
    CHECK_EQ(REG(s, PC), 0x0101);
    CHECK_EQ(REG(s, IFF1), 1);
    sms_destroy(s);

    /* HALT: 4-T-state NOPs that count R, until an interrupt, which returns after the HALT */
    s = BOOT(0xED, 0x56, 0xFB, 0x76, 0x00);
    smstu_step(s), smstu_step(s), smstu_step(s);
    CHECK_EQ(smstu_step(s), 4); /* HALT */
    CHECK_EQ(REG(s, PC), 0x0104);
    uint16_t r = REG(s, R);
    for (int i = 0; i < 3; i++) CHECK_EQ(smstu_step(s), 4);
    CHECK_EQ(REG(s, PC), 0x0104);
    CHECK_EQ(REG(s, R), (r + 3) & 0x7F);
    sms_z80_irq(s, 1);
    CHECK_EQ(smstu_step(s), 13);
    CHECK_EQ(REG(s, PC), 0x0038);
    CHECK_EQ(sms_debug_peek(s, REG(s, SP)), 0x04);
    sms_destroy(s);
}

/* Review Focus 4: a frame always ends with its cycles, whatever the game does. */
TEST(sms_cpu_halt_frame_returns) {
    sms_t *s = BOOT(0xF3, 0x76); /* DI; HALT */
    sms_run_frame(s); /* power-on to the picture chip's line 192 */
    uint64_t last = sms_debug_cycles(s);
    CHECK(last >= 192 * 228 && last < 192 * 228 + 4);
    for (int i = 0; i < 3; i++) {
        sms_run_frame(s);
        CHECK_EQ(sms_debug_cycles(s) - last, 59736);
        last = sms_debug_cycles(s);
    }
    sms_destroy(s);
    s = BOOT(0xFB, 0x18, 0xFD); /* EI; JR -3 */
    for (int i = 1; i <= 3; i++) {
        sms_run_frame(s);
        uint64_t now = sms_debug_cycles(s);
        CHECK(now >= 192 * 228 + 59736u * (i - 1) && now < 192 * 228 + 59736u * (i - 1) + 12);
    }
    sms_destroy(s);
}

/* /INT held low by the picture chip: the frame flag set and frame interrupts on, the status never read. */
static void hold_int(sms_t *s) {
    s->vdp.status = 0x80;
    s->vdp.reg[1] = 0x20;
    sms_z80_irq(s, 1);
}

TEST(sms_z80_ei_chain) {
    uint8_t code[4002];
    memset(code, 0xFB, 4000);
    code[4000] = 0x00, code[4001] = 0x76;
    sms_t *s = smstu_boot(SMS_CONSOLE_SMS, code, sizeof code);
    smstu_step(s); /* JP $0100 */
    hold_int(s);
    for (int i = 0; i < 4000; i++) {
        smstu_step(s);
        CHECK_EQ(REG(s, PC), 0x0101 + i);
    }
    CHECK_EQ(smstu_step(s), 4); /* the NOP */
    CHECK_EQ(REG(s, PC), 0x0100 + 4001);
    CHECK_EQ(smstu_step(s), 13);
    CHECK_EQ(REG(s, PC), 0x0038);
    sms_destroy(s);
    /* the line held all along: a frame still ends once a frame */
    s = smstu_boot(SMS_CONSOLE_SMS, code, sizeof code);
    hold_int(s);
    for (int i = 1; i <= 3; i++) {
        sms_run_frame(s);
        uint64_t end = 192 * 228 + 59736u * (i - 1);
        CHECK(sms_debug_cycles(s) >= end && sms_debug_cycles(s) < end + 20);
    }
    sms_destroy(s);
}
