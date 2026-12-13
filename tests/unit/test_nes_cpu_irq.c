/* The 6502's interrupts (NESdev wiki, "CPU interrupts"): IRQ and NMI entry, when they are polled, the I-flag delays
 * of CLI / SEI / PLP, the BRK taken over by an NMI. Programs start at $8000; the NMI handler at $9000 and the IRQ /
 * BRK handler at $9100 are an RTI each (nestu_boot). */
#include "nestestutil.h"
#include "test.h"

#define BOOT(...)                                 \
    static const uint8_t code_[] = {__VA_ARGS__}; \
    nes_t *n = nestu_boot(code_, sizeof code_)

static uint16_t pc(const nes_t *n) {
    return nes_debug_reg(n, NES_REG_PC);
}

TEST(nes_cpu_irq_nmi_entry) {
    BOOT(0x58, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA, 0xEA); /* CLI; NOP ... */
    nes_debug_step(n);
    nes_cpu_set_irq(n, NES_IRQ_MAPPER, 1);
    CHECK_EQ(nestu_step(n), 2); /* the NOP at $8001 runs; the IRQ follows it */
    CHECK_EQ(pc(n), 0x8002);
    CHECK_EQ(nestu_step(n), 7);
    CHECK_EQ(pc(n), 0x9100);
    CHECK_EQ(nes_debug_reg(n, NES_REG_S), 0xFA);
    CHECK_EQ(n->ram[0x1FD], 0x80);
    CHECK_EQ(n->ram[0x1FC], 0x02);
    CHECK_EQ(n->ram[0x1FB], 0x20); /* B clear, I clear */
    CHECK_EQ(nes_debug_reg(n, NES_REG_P), 0x24);

    /* RTI clears I at once: the IRQ still held comes straight back. The sources are ORed. */
    nes_cpu_set_irq(n, NES_IRQ_FRAME, 1);
    nes_cpu_set_irq(n, NES_IRQ_MAPPER, 0);
    CHECK_EQ(nestu_step(n), 6);
    CHECK_EQ(pc(n), 0x8002);
    CHECK_EQ(nestu_step(n), 7);
    CHECK_EQ(pc(n), 0x9100);
    nes_cpu_set_irq(n, NES_IRQ_FRAME, 0);
    nes_debug_step(n);
    CHECK_EQ(nestu_step(n), 2); /* released: the NOP */
    CHECK_EQ(pc(n), 0x8003);

    /* NMI: a rising edge, whatever I says. */
    nes_debug_set_reg(n, NES_REG_P, 0x24);
    nes_cpu_set_nmi(n, 1);
    CHECK_EQ(nestu_step(n), 2);
    CHECK_EQ(nestu_step(n), 7);
    CHECK_EQ(pc(n), 0x9000);
    CHECK_EQ(n->ram[0x1FB], 0x24); /* B clear */
    nes_debug_step(n);              /* RTI */
    CHECK_EQ(pc(n), 0x8004);
    CHECK_EQ(nestu_step(n), 2); /* the line still high is no new edge */
    CHECK_EQ(pc(n), 0x8005);
    nes_cpu_set_nmi(n, 0);
    nes_cpu_set_nmi(n, 1); /* low and high again between two of the CPU's looks at the line: nothing */
    nes_cpu_set_nmi(n, 0);
    nes_debug_step(n);
    nes_cpu_set_nmi(n, 1);
    nes_debug_step(n);
    CHECK_EQ(nestu_step(n), 7);
    CHECK_EQ(pc(n), 0x9000);
    nes_destroy(n);
}

TEST(nes_cpu_irq_nmi_i_flag) {
    { /* CLI: the IRQ waits for one more instruction */
        BOOT(0x58, 0xEA, 0xEA);
        nes_cpu_set_irq(n, NES_IRQ_MAPPER, 1);
        nes_debug_step(n);
        CHECK_EQ(nestu_step(n), 2);
        CHECK_EQ(pc(n), 0x8002);
        CHECK_EQ(nestu_step(n), 7);
        CHECK_EQ(pc(n), 0x9100);
        nes_destroy(n);
    }
    { /* SEI: an IRQ seen before it still comes, with I set on the stack */
        BOOT(0x58, 0x78, 0xEA);
        nes_debug_step(n);
        nes_cpu_set_irq(n, NES_IRQ_MAPPER, 1);
        nes_debug_step(n);
        CHECK_EQ(pc(n), 0x8002);
        CHECK_EQ(nestu_step(n), 7);
        CHECK_EQ(pc(n), 0x9100);
        CHECK_EQ(n->ram[0x1FB], 0x24);
        nes_destroy(n);
    }
    { /* PLP clearing I: one instruction late, as CLI */
        BOOT(0xA9, 0x00, 0x48, 0x28, 0xEA, 0xEA); /* LDA #0; PHA; PLP; NOP */
        nes_cpu_set_irq(n, NES_IRQ_MAPPER, 1);
        nes_debug_step(n);
        nes_debug_step(n);
        CHECK_EQ(nestu_step(n), 4);
        CHECK_EQ(nes_debug_reg(n, NES_REG_P), 0x20);
        CHECK_EQ(nestu_step(n), 2);
        CHECK_EQ(pc(n), 0x8005);
        CHECK_EQ(nestu_step(n), 7);
        CHECK_EQ(pc(n), 0x9100);
        nes_destroy(n);
    }
}

static uint16_t irq_at;

static void raise_irq_at(nes_t *n, uint16_t addr, uint8_t v, bool write) {
    if (addr == irq_at) nes_cpu_set_irq(n, NES_IRQ_MAPPER, 1);
}

/* Runs CLI and the instruction after it, the IRQ raised during the access to `at`; returns the cycles of the step
 * after that (7: the IRQ came at once). */
static uint64_t irq_after(const uint8_t *code, size_t len, uint16_t at) {
    nes_t *n = nestu_boot(code, len);
    irq_at = at;
    n->debug_hook = raise_irq_at;
    nes_debug_step(n);
    nes_debug_step(n);
    uint64_t cycles = nestu_step(n);
    nes_destroy(n);
    return cycles;
}

TEST(nes_cpu_irq_nmi_poll) {
    /* Polled before an instruction's last cycle: LDA $0300 is op $8001, $8002, $8003, then $0300. */
    static const uint8_t lda_abs[] = {0x58, 0xAD, 0x00, 0x03, 0xEA, 0xEA};
    CHECK_EQ(irq_after(lda_abs, sizeof lda_abs, 0x8003), 7);
    CHECK_EQ(irq_after(lda_abs, sizeof lda_abs, 0x0300), 2);
    static const uint8_t lda_zp[] = {0x58, 0xA5, 0x10, 0xEA, 0xEA};
    CHECK_EQ(irq_after(lda_zp, sizeof lda_zp, 0x8002), 7);
    /* A taken branch without a page crossed polls before its second cycle only. */
    static const uint8_t bne[] = {0x58, 0xD0, 0x00, 0xEA, 0xEA};
    CHECK_EQ(irq_after(bne, sizeof bne, 0x8002), 2);
    CHECK_EQ(irq_after(bne, sizeof bne, 0x8001), 7);
}

static void nmi_on_push(nes_t *n, uint16_t addr, uint8_t v, bool write) {
    if (write && addr == 0x01FD) nes_cpu_set_nmi(n, 1);
}

TEST(nes_cpu_irq_nmi_hijack) {
    BOOT(0x00, 0x00, 0xEA, 0xEA); /* BRK */
    CHECK_EQ(nestu_step(n), 7);
    CHECK_EQ(pc(n), 0x9100);
    CHECK_EQ(n->ram[0x1FB], 0x34); /* B set on the stack */
    CHECK_EQ(n->ram[0x1FC], 0x02); /* BRK skips the byte after it */
    nes_debug_step(n);              /* RTI */
    CHECK_EQ(pc(n), 0x8002);

    /* An NMI during BRK's first cycles: BRK's pushes, the NMI's vector, and no second NMI. */
    nes_debug_set_reg(n, NES_REG_PC, 0x8000);
    n->debug_hook = nmi_on_push;
    CHECK_EQ(nestu_step(n), 7);
    n->debug_hook = NULL;
    CHECK_EQ(pc(n), 0x9000);
    CHECK_EQ(n->ram[0x1FB] & 0x10, 0x10);
    nes_debug_step(n);
    CHECK_EQ(pc(n), 0x8002);
    CHECK_EQ(nestu_step(n), 2);
    CHECK_EQ(pc(n), 0x8003);
    nes_destroy(n);
}
