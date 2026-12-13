#!/usr/bin/env python3
"""Build our own NES test ROM from bytes: tests/own_roms/nes_demo.nes.

One small 6502 program, written here as machine code with labels (no assembler needed), on an NROM-128 board
(16 KiB PRG, 8 KiB CHR-ROM, a battery, vertical mirroring):
- the top 32 lines are a still bar of block tiles; below them a background of stripes and columns scrolls one pixel a
  frame - the split comes from sprite 0, which sits at line 32 (its hit flag tells the program the bar is drawn);
- sprite 1 moves one pixel a frame to the right;
- a pulse tone changes every 60 frames (a second at 60 Hz), over a triangle bass at a steady 110 Hz;
- a counter in the battery RAM at $6000 counts those seconds (so there is a save to keep), and picks the tone.
Re-run after editing and commit the regenerated file.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "tests/own_roms/nes_demo.nes"
NTSC_CPU_HZ = 1789773

# The tone's four notes (C4 E4 G4 C5) as pulse periods: f = CPU / (16 * (period + 1)).
NOTES = [round(NTSC_CPU_HZ / (16 * f)) - 1 for f in (261.63, 329.63, 392.00, 523.25)]
BASS = round(NTSC_CPU_HZ / (32 * 110.0)) - 1  # the triangle: f = CPU / (32 * (period + 1))


class Code:
    """6502 machine code at an address, with labels for jumps, branches and tables."""

    def __init__(self, origin):
        self.origin, self.data, self.labels, self.fixups = origin, bytearray(), {}, []

    def label(self, name):
        self.labels[name] = self.origin + len(self.data)

    def op(self, *values):
        self.data += bytes(values)

    def abs(self, opcode, target, index=0):  # an opcode with a label's 16-bit address (+ index)
        self.data += bytes([opcode, 0, 0])
        self.fixups.append(("abs", len(self.data) - 2, target, index))

    def rel(self, opcode, target):  # a branch
        self.data += bytes([opcode, 0])
        self.fixups.append(("rel", len(self.data) - 1, target, 0))

    def done(self):
        for kind, at, target, index in self.fixups:
            addr = self.labels[target] + index
            if kind == "abs":
                self.data[at:at + 2] = addr.to_bytes(2, "little")
            else:
                offset = addr - (self.origin + at + 1)
                assert -128 <= offset <= 127, target
                self.data[at] = offset & 0xFF
        return bytes(self.data)


# Opcodes used below.
LDA_I, LDX_I, LDY_I, LDA_A, LDA_AX, STA_A, STX_A, INC_A, BIT_A = 0xA9, 0xA2, 0xA0, 0xAD, 0xBD, 0x8D, 0x8E, 0xEE, 0x2C
INX, DEX, DEY, TXA, TAX, TXS, CLC, SEI, CLD, RTI, RTS = 0xE8, 0xCA, 0x88, 0x8A, 0xAA, 0x9A, 0x18, 0x78, 0xD8, 0x40, 0x60
AND_I, ADC_I, CMP_I, CPX_I, JMP, JSR = 0x29, 0x69, 0xC9, 0xE0, 0x4C, 0x20
BNE, BPL, BVS, BVC, STA_AX = 0xD0, 0x10, 0x70, 0x50, 0x9D

FRAME, SCROLL = 0x10, 0x11  # zero-page: frames in this second, the scroll
SECONDS = 0x6000            # the battery RAM


def sta(c, addr):
    c.op(STA_A, addr & 0xFF, addr >> 8)


def fill(c, tile, count):
    """count (1-256) writes of tile to $2007."""
    c.op(LDA_I, tile, LDX_I, count & 0xFF)
    loop = f"fill{len(c.data)}"
    c.label(loop)
    sta(c, 0x2007)
    c.op(DEX)
    c.rel(BNE, loop)


def program():
    c = Code(0xC000)
    c.label("reset")
    c.op(SEI, CLD, LDX_I, 0xFF, TXS, INX)
    c.op(STX_A, 0x00, 0x20, STX_A, 0x01, 0x20, STX_A, 0x10, 0x40)  # NMI, rendering and DMC IRQ off
    c.op(LDA_I, 0x40)
    sta(c, 0x4017)                  # no frame IRQ
    for name in ("vbl1", "vbl2"):   # the picture chip needs two frames to warm up
        c.label(name)
        c.op(BIT_A, 0x02, 0x20)
        c.rel(BPL, name)
    c.op(LDA_I, 0x3F)               # the palettes
    sta(c, 0x2006)
    c.op(LDA_I, 0x00)
    sta(c, 0x2006)
    c.op(LDX_I, 0)
    c.label("pal")
    c.abs(LDA_AX, "palette")
    sta(c, 0x2007)
    c.op(INX, CPX_I, 32)
    c.rel(BNE, "pal")
    c.op(LDA_I, 0x20)               # the two nametables, $2000 then $2400
    sta(c, 0x2006)
    c.op(LDA_I, 0x00)
    sta(c, 0x2006)
    fill(c, 2, 128)                 # table 0: the bar (4 rows of blocks), 26 rows of stripes, attributes 0
    c.op(LDY_I, 13)
    c.label("stripes")
    fill(c, 1, 64)
    c.op(DEY)
    c.rel(BNE, "stripes")
    fill(c, 0, 64)
    fill(c, 2, 128)                 # table 1: the bar, then columns of stripes and blocks
    c.op(LDY_I, 13)
    c.label("columns")
    c.op(LDX_I, 64)
    c.label("column")
    c.op(TXA, AND_I, 1, CLC, ADC_I, 1)
    sta(c, 0x2007)
    c.op(DEX)
    c.rel(BNE, "column")
    c.op(DEY)
    c.rel(BNE, "columns")
    fill(c, 0, 64)
    c.op(LDA_I, 0xFF, LDX_I, 0)     # the sprite page at $0200: all hidden ...
    c.label("hide")
    c.op(STA_AX, 0x00, 0x02, INX)
    c.rel(BNE, "hide")
    c.op(LDX_I, 7)                  # ... but sprite 0 (the split, x 128 on line 32) and sprite 1 (moving)
    c.label("sprites")
    c.abs(LDA_AX, "oam")
    c.op(STA_AX, 0x00, 0x02, DEX)
    c.rel(BPL, "sprites")
    c.op(LDA_I, 0x05)               # sound: pulse 1 and the triangle
    sta(c, 0x4015)
    c.op(LDA_I, 0xB8)               # pulse 1: duty 50 %, length halted, constant volume 8
    sta(c, 0x4000)
    c.op(LDA_I, 0x00)
    sta(c, 0x4001)
    c.op(LDA_I, 0xFF)               # the triangle: always on
    sta(c, 0x4008)
    c.op(LDA_I, BASS & 0xFF)
    sta(c, 0x400A)
    c.op(LDA_I, 0xF8 | BASS >> 8)
    sta(c, 0x400B)
    c.abs(JSR, "note")
    c.op(LDA_I, 0x00)
    c.op(0x85, FRAME, 0x85, SCROLL)  # STA zp
    c.label("vbl3")
    c.op(BIT_A, 0x02, 0x20)         # (this read also clears the $2005 / $2006 write toggle)
    c.rel(BPL, "vbl3")
    c.op(LDA_I, 0x1E)               # background and sprites on, left columns too
    sta(c, 0x2001)
    c.op(LDA_I, 0x80)               # NMI on; everything else happens there
    sta(c, 0x2000)
    c.label("main")
    c.abs(JMP, "main")

    c.label("nmi")
    c.op(LDA_I, 0x00)
    sta(c, 0x2003)
    c.op(LDA_I, 0x02)               # the sprites, by DMA
    sta(c, 0x4014)
    c.op(LDA_I, 0x00)               # the bar does not scroll
    sta(c, 0x2005)
    sta(c, 0x2005)
    c.op(LDA_I, 0x80)
    sta(c, 0x2000)
    c.op(INC_A, 0x07, 0x02)         # sprite 1 one pixel right (shown from the next frame)
    c.op(0xE6, FRAME, 0xA5, FRAME, CMP_I, 60)  # INC zp; LDA zp: a second?
    c.rel(BNE, "same")
    c.op(LDA_I, 0, 0x85, FRAME)
    c.op(INC_A, SECONDS & 0xFF, SECONDS >> 8)
    c.abs(JSR, "note")
    c.label("same")
    c.op(0xE6, SCROLL)
    c.label("hit_off")              # wait for the pre-render line to clear sprite 0's hit ...
    c.op(BIT_A, 0x02, 0x20)
    c.rel(BVS, "hit_off")
    c.label("hit_on")               # ... and for line 32, where it comes again
    c.op(BIT_A, 0x02, 0x20)
    c.rel(BVC, "hit_on")
    c.op(0xA5, SCROLL)              # the rest of the picture scrolls
    sta(c, 0x2005)
    c.op(LDA_I, 0x00)
    sta(c, 0x2005)
    c.label("irq")
    c.op(RTI)

    c.label("note")                 # the tone for this second: NOTES[seconds & 3]
    c.op(LDA_A, SECONDS & 0xFF, SECONDS >> 8, AND_I, 3, TAX)
    c.abs(LDA_AX, "notes_lo")
    sta(c, 0x4002)
    c.abs(LDA_AX, "notes_hi")
    sta(c, 0x4003)
    c.op(RTS)

    c.label("palette")  # background: black, red, green, blue; sprites: white (sprite 0), orange (sprite 1)
    c.op(0x0F, 0x16, 0x2A, 0x12, 0x0F, 0x16, 0x2A, 0x12, 0x0F, 0x16, 0x2A, 0x12, 0x0F, 0x16, 0x2A, 0x12)
    c.op(0x0F, 0x30, 0x30, 0x30, 0x0F, 0x27, 0x27, 0x27, 0x0F, 0x30, 0x30, 0x30, 0x0F, 0x30, 0x30, 0x30)
    c.label("oam")      # y (drawn from y + 1), tile, attributes, x
    c.op(31, 2, 0x00, 128, 100, 2, 0x01, 0)
    c.label("notes_lo")
    c.op(*[p & 0xFF for p in NOTES])
    c.label("notes_hi")
    c.op(*[0xF8 | p >> 8 for p in NOTES])
    return c


def chr_rom():
    chr_data = bytearray(0x2000)
    # tile 1: vertical stripes of colours 1 and 2, four pixels each; tile 2: a block of colour 3
    chr_data[0x10:0x18] = bytes([0xF0] * 8)
    chr_data[0x18:0x20] = bytes([0x0F] * 8)
    chr_data[0x20:0x30] = bytes([0xFF] * 16)
    return chr_data


def build():
    c = program()
    code = c.done()
    prg = bytearray(0x4000)
    prg[:len(code)] = code
    for at, name in ((0x3FFA, "nmi"), (0x3FFC, "reset"), (0x3FFE, "irq")):
        prg[at:at + 2] = c.labels[name].to_bytes(2, "little")
    header = b"NES\x1a" + bytes([1, 1, 0x03, 0x00]) + bytes(8)  # 16 KiB PRG, 8 KiB CHR, vertical, battery
    rom = header + prg + chr_rom()
    OUT.write_bytes(rom)
    print(f"wrote tests/own_roms/{OUT.name} ({len(rom)} bytes); notes {NOTES}, bass {BASS}")


if __name__ == "__main__":
    build()
