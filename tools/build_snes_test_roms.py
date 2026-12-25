#!/usr/bin/env python3
"""Build our own SNES test ROMs from bytes, into tests/own_roms/ (milestone 21a Task 15):

- snes_demo.sfc (64 KiB LoROM SlowROM, chip $02, 2 KiB battery RAM): mode 1; a still BG1 bar on the top 32 lines;
  BG2 stripes below it scrolling one pixel a frame through an HDMA BG2HOFS table (the split); one sprite moving right;
  a blue colour-math gradient on the backdrop from an HDMA table on COLDATA; a seconds counter in the battery RAM (the
  save) drawn as eight blocks (green 1, red 0) in row 5; STAT78's PAL bit as a block in row 5, column 12 (green on
  PAL, red on NTSC). The sound program goes in through the sound processor's start-up program: a square BRR note on
  voice 0 with ADSR (C4 E4 G4 C5, picked by the seconds counter), a noise tick on voice 1 every quarter second
  (timer 0), echo on voice 0.
- snes_hirom.sfc (512 KiB HiROM FastROM, map $31): each 64 KiB bank's marker bytes read through $C0-$FF, $40-$7D and
  the $00-$3F:$8000 mirror; then FastROM on and a loop's length in dots measured with the H counter, slower with it
  off. A green backdrop when everything matched; red with one block per failing step's number in row 2 otherwise.
- snes_hires.sfc (32 KiB LoROM): mode 5 text ("HIRES OK" in 16-wide tiles on both screens) on the upper half, and
  pseudo hi-res (mode 1, SETINI bit 3) on the lower half: red stripes on the main screen, green stripes on the sub
  screen, which the picture averages (the transparency use); switched at line 112 by HDMA. Interlace off.
- snes_dsp1.sfc (32 KiB LoROM, chip $03: a DSP-1; Task 16): at start it asks the DSP-1 for a multiply (00h), an
  inverse (10h) and a triangle (04h) and compares each answer with the value worked out here (within 1, 2 and 1):
  three sprites at the top left, green when it agreed, red when not. Then, every frame, a mode 7 floor (32-pixel
  checks) seen from a camera that turns: 02h sets the view, 0Ah gives each line's matrix from line 48 down, written
  into one of two HDMA tables (the other one is being shown) and swapped in at VBlank; above line 48 only the sky.
- snes_superfx.sfc (128 KiB LoROM, chip $15: a Super FX of the second generation with 64 KiB of battery RAM; 21b
  Task 6): the GSU draws a test card (colour bars of every colour, a border, a diagonal, a square with a transparent
  and a drawn part, a dithered square, a bar as long as the boot counter in the battery RAM) at 21.48 MHz, its loops
  from the code cache; the CPU copies it to VRAM and shows it for a second, then the next of four: 4 colours at 128
  lines (mode 0), 16 at 160 (mode 1), 256 at 192 (mode 3), 16 in OBJ mode (mode 1). With A held the GSU draws the
  card over and over and never stops (the bench's busy scene: not a game).
- snes_sa1.sfc (2 MiB LoROM, map $23, chip $35: an SA-1 with 32 KiB of battery BW-RAM; 21b Task 12): the CPU starts
  the SA-1 and shows seven checks as sprites in a row, green or red: (1) a message and an IRQ each way, (2) a ROM bank
  switch seen by both processors, (3) a DMA from ROM to I-RAM and its checksum, (4) the maths unit (a multiply, a
  divide, a sum of 16 products), (5) the bit reader over a known pattern, (6) the timer's IRQs counted over 60 frames,
  (7) BW-RAM's write protection refusing a write. Under them the boot counter in the battery BW-RAM as eight sprites
  (green 1, red 0). Then a moving picture: the SA-1 draws 64 x 64 pixels into BW-RAM through the bitmap view and makes
  one tile from pixels it writes (character conversion type 2); the CPU's DMA reads the picture as tiles (type 1) and
  asks for the next one. With A held the SA-1 draws and converts without waiting, every clock of every frame, and the
  picture stays (the bench's busy scene: not a game).

Each ROM's header at $FFC0 (in bank 0) has its map and chip bytes, sizes, country 01 and the checksum pair. Written as
65816 and SPC700 machine code with labels (no assembler). Re-run after editing and commit the regenerated files.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "tests/own_roms"


class Code:
    """65816 (or SPC700) machine code at an address, with labels for jumps and tables."""

    def __init__(self, origin, bank=0):
        self.origin, self.bank, self.data, self.labels, self.fixups = origin, bank, bytearray(), {}, []

    def label(self, name):
        assert name not in self.labels, name
        self.labels[name] = self.origin + len(self.data)

    def here(self):
        return self.origin + len(self.data)

    def op(self, *values):
        self.data += bytes(v & 0xFF for v in values)

    def abs16(self, opcode, target, add=0):  # an opcode with a label's 16-bit address
        self.op(opcode, 0, 0)
        self.fixups.append(("abs", len(self.data) - 2, target, add))

    def long24(self, opcode, target):  # an opcode with a label's 24-bit address (this code's bank)
        self.op(opcode, 0, 0, 0)
        self.fixups.append(("long", len(self.data) - 3, target, 0))

    def rel8(self, opcode, target):
        self.op(opcode, 0)
        self.fixups.append(("rel", len(self.data) - 1, target, 0))

    def rel16(self, opcode, target):
        self.op(opcode, 0, 0)
        self.fixups.append(("rel16", len(self.data) - 2, target, 0))

    def pad_to(self, addr):
        assert self.here() <= addr, hex(self.here())
        self.data += bytes(addr - self.here())

    def done(self):
        for kind, at, target, add in self.fixups:
            addr = self.labels[target] + add
            if kind == "abs":
                self.data[at:at + 2] = (addr & 0xFFFF).to_bytes(2, "little")
            elif kind == "long":
                self.data[at:at + 3] = (self.bank << 16 | addr).to_bytes(3, "little")
            elif kind == "rel":
                offset = addr - (self.origin + at + 1)
                assert -128 <= offset <= 127, target
                self.data[at] = offset & 0xFF
            else:
                offset = addr - (self.origin + at + 2)
                self.data[at:at + 2] = (offset & 0xFFFF).to_bytes(2, "little")
        return bytes(self.data)


# 65816 opcodes used below (the WDC 65C816 data sheet's table).
SEI, CLC, XCE, SEC, NOP, WAI, RTI, RTS, STP = 0x78, 0x18, 0xFB, 0x38, 0xEA, 0xCB, 0x40, 0x60, 0xDB
REP, SEP, TXS, TXA, TAX, INX, INY, DEY, DEX, PHA, PLA = 0xC2, 0xE2, 0x9A, 0x8A, 0xAA, 0xE8, 0xC8, 0x88, 0xCA, 0x48, 0x68
LDA_I, LDX_I, LDY_I, CMP_I, CPX_I, CPY_I, AND_I, ORA_I, ADC_I, SBC_I = 0xA9, 0xA2, 0xA0, 0xC9, 0xE0, 0xC0, 0x29, 0x09, \
    0x69, 0xE9
LDA_A, STA_A, STZ_A, CMP_A, INC_A, LDX_A, STX_A, LDA_AX, STA_AX = 0xAD, 0x8D, 0x9C, 0xCD, 0xEE, 0xAE, 0x8E, 0xBD, 0x9D
LDA_L, STA_L, LDA_LX = 0xAF, 0x8F, 0xBF
LDA_D, STA_D, INC_D, DEC_D, STZ_D = 0xA5, 0x85, 0xE6, 0xC6, 0x64
BNE, BEQ, BCC, BCS, BPL, BMI, BRA, BRL = 0xD0, 0xF0, 0x90, 0xB0, 0x10, 0x30, 0x80, 0x82
JSR, JML, ASL, LSR, INC, DEC = 0x20, 0x5C, 0x0A, 0x4A, 0x1A, 0x3A


def sta(c, addr):
    c.op(STA_A, addr & 0xFF, addr >> 8)


def stz(c, addr):
    c.op(STZ_A, addr & 0xFF, addr >> 8)


def set_reg(c, addr, value):
    """LDA #value; STA addr (8-bit A)."""
    c.op(LDA_I, value)
    sta(c, addr)


def dma(c, ch, mode, bbad, src_label, count, fixed=False, src_bank=0):
    """A DMA from a label in bank src_bank (this ROM's bank 0) to B-bus $21xx, count bytes (16-bit X assumed)."""
    base = 0x4300 + ch * 16
    set_reg(c, base, mode | (0x08 if fixed else 0))
    set_reg(c, base + 1, bbad)
    c.op(LDX_I, 0, 0)
    c.fixups.append(("abs", len(c.data) - 2, src_label, 0))
    c.op(STX_A, (base + 2) & 0xFF, (base + 2) >> 8)
    set_reg(c, base + 4, src_bank)
    c.op(LDX_I, count & 0xFF, count >> 8)
    c.op(STX_A, (base + 5) & 0xFF, (base + 5) >> 8)
    set_reg(c, 0x420B, 1 << ch)


def tile4(rows):
    """A 4 bpp tile (32 bytes) from eight rows of eight hex digits (the colour), left pixel first."""
    planes = [[0] * 8 for _ in range(4)]
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            v = int(ch, 16)
            for p in range(4):
                planes[p][y] |= (v >> p & 1) << (7 - x)
    out = bytearray()
    for y in range(8):
        out += bytes((planes[0][y], planes[1][y]))
    for y in range(8):
        out += bytes((planes[2][y], planes[3][y]))
    return bytes(out)


def solid(colour):
    return tile4([f"{colour:x}" * 8] * 8)


def bgr(r, g, b):
    v = r | g << 5 | b << 10
    return bytes((v & 0xFF, v >> 8))


def header(rom, at, title, map_byte, chip, ram_byte, vectors):
    """The internal header at file offset `at` (bank 0's $FFC0): title, map, chip, ROM and RAM sizes, country 01,
    the vectors (native NMI, emulation RESET), then the checksum pair over the whole file."""
    rom[at:at + 21] = title.ljust(21).encode("ascii")
    rom[at + 0x15] = map_byte
    rom[at + 0x16] = chip
    n = 0
    while (0x400 << n) < len(rom):
        n += 1
    rom[at + 0x17] = n
    rom[at + 0x18] = ram_byte
    rom[at + 0x19] = 0x01
    for off, addr in vectors.items():  # $FFE0-$FFFF
        rom[at + 0x20 + off:at + 0x22 + off] = addr.to_bytes(2, "little")
    rom[at + 0x1C:at + 0x20] = b"\xFF\xFF\x00\x00"
    total = sum(rom) & 0xFFFF
    rom[at + 0x1C:at + 0x1E] = (total ^ 0xFFFF).to_bytes(2, "little")
    rom[at + 0x1E:at + 0x20] = total.to_bytes(2, "little")


NMI_NATIVE, RESET_EMU = 0x0A, 0x1C  # offsets from $FFE0


def boot(c):
    """Reset: native mode, 8-bit A, 16-bit X / Y, the stack at $1FFF, direct page 0, the picture off."""
    c.op(SEI, CLC, XCE)
    c.op(REP, 0x10, SEP, 0x20)
    c.op(LDX_I, 0xFF, 0x1F, TXS)
    set_reg(c, 0x2100, 0x80)
    stz(c, 0x4200)
    stz(c, 0x420C)


def wait_port(c, port, label):
    """Wait until $2140 + port equals A."""
    c.label(label)
    c.op(CMP_A, 0x40 + port, 0x21)
    c.rel8(BNE, label)


# ---------------------------------------------------------------------------------------------------------------
# The demo's sound program (SPC700, loaded at $0200 and started there).

def spc_dsp(c, reg, value):
    c.op(0x8F, reg, 0xF2, 0x8F, value, 0xF3)  # MOV $F2,#reg; MOV $F3,#value


# The note's pitch: the square wave's period is 16 samples, so f = 32,000 x pitch / 4,096 / 16.
PITCHES = [round(f * 16 * 4096 / 32000) for f in (261.63, 329.63, 392.00, 523.25)]


def sound_program():
    s = Code(0x0200)
    spc_dsp(s, 0x6C, 0x60)                    # FLG: reset off, mute on, echo writes off while setting up
    for reg, value in ((0x5D, 0x03), (0x6D, 0x60), (0x7D, 0x02), (0x0D, 0x40), (0x2C, 0x20), (0x3C, 0x20),
                       (0x7F, 0x7F), (0x4D, 0x01), (0x0C, 0x60), (0x1C, 0x60), (0x3D, 0x02),
                       (0x00, 0x40), (0x01, 0x40), (0x02, PITCHES[0] & 0xFF), (0x03, PITCHES[0] >> 8), (0x04, 0x00),
                       (0x05, 0x8F), (0x06, 0xE0),
                       (0x10, 0x30), (0x11, 0x30), (0x12, 0x00), (0x13, 0x10), (0x14, 0x01), (0x15, 0xFF),
                       (0x16, 0x1C), (0x5C, 0x00)):
        spc_dsp(s, reg, value)
    spc_dsp(s, 0x6C, 0x1A)                    # FLG: noise rate 26, echo writes on, sound on
    spc_dsp(s, 0x4C, 0x01)                    # key on voice 0
    s.op(0x8F, 250, 0xFA)                     # MOV $FA,#250: timer 0 at 8 kHz / 250 = 32 Hz
    s.op(0x8F, 0x01, 0xF1)                    # MOV $F1,#1: timer 0 on (the start-up program off)
    s.op(0x8F, 0x00, 0x10)                    # MOV $10,#0: ticks
    s.op(0x8F, 0x00, 0x11)                    # MOV $11,#0: the note playing
    s.label("loop")
    s.op(0xE4, 0xFD)                          # MOV A,$FD (timer 0's counter, cleared by reading)
    s.rel8(0xF0, "no_tick")                   # BEQ
    s.op(0x60, 0x84, 0x10, 0xC4, 0x10)        # CLRC; ADC A,$10; MOV $10,A
    s.op(0x68, 8)                             # CMP A,#8
    s.rel8(0x90, "no_tick")                   # BCC
    s.op(0x8F, 0x00, 0x10)                    # MOV $10,#0
    spc_dsp(s, 0x4C, 0x02)                    # key on voice 1: the tick, every quarter second
    s.label("no_tick")
    s.op(0xE4, 0xF4, 0x28, 0x03)              # MOV A,$F4; AND A,#3: the note the CPU picked
    s.op(0x64, 0x11)                          # CMP A,$11
    s.rel8(0xF0, "loop")                      # BEQ
    s.op(0xC4, 0x11, 0x1C, 0x5D)              # MOV $11,A; ASL A; MOV X,A
    s.op(0xF5)                                # MOV A,!pitches+X
    s.fixups.append(("abs", len(s.data), "pitches", 0))
    s.op(0, 0)
    s.op(0x8F, 0x02, 0xF2, 0xC4, 0xF3)        # MOV $F2,#2; MOV $F3,A
    s.op(0xF5)                                # MOV A,!pitches+1+X
    s.fixups.append(("abs", len(s.data), "pitches", 1))
    s.op(0, 0)
    s.op(0x8F, 0x03, 0xF2, 0xC4, 0xF3)        # MOV $F2,#3; MOV $F3,A
    spc_dsp(s, 0x4C, 0x01)                    # key on voice 0: the new note
    s.rel8(0x2F, "loop")                      # BRA
    s.label("pitches")
    for p in PITCHES:
        s.op(p & 0xFF, p >> 8)
    s.pad_to(0x0300)
    s.op(0x00, 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x04)  # the directory: samples 0 and 1 at $0400, looping there
    s.pad_to(0x0400)
    s.op(0xB3, 0x77, 0x77, 0x77, 0x77, 0x99, 0x99, 0x99, 0x99)  # one BRR block, End + Loop: +7, then -7
    return s.done()


def upload(c, data):
    """The CPU's side of the start-up program's protocol: one block to $0200, then a jump there."""
    c.op(LDA_I, 0xAA)
    wait_port(c, 0, "up_aa")
    c.op(LDA_I, 0xBB)
    wait_port(c, 1, "up_bb")
    set_reg(c, 0x2142, 0x00)
    set_reg(c, 0x2143, 0x02)
    set_reg(c, 0x2141, 0x01)
    c.op(LDA_I, 0xCC)
    sta(c, 0x2140)
    wait_port(c, 0, "up_cc")
    c.op(LDX_I, 0, 0)
    c.label("up_byte")
    c.abs16(LDA_AX, "sound")
    sta(c, 0x2141)
    c.op(TXA)
    sta(c, 0x2140)
    wait_port(c, 0, "up_echo")
    c.op(INX, CPX_I, len(data) & 0xFF, len(data) >> 8)
    c.rel8(BNE, "up_byte")
    set_reg(c, 0x2142, 0x00)
    set_reg(c, 0x2143, 0x02)
    stz(c, 0x2141)
    c.op(TXA, CLC, ADC_I, 2)                  # the next counter: the last index + 2 (never 0 here)
    sta(c, 0x2140)
    wait_port(c, 0, "up_go")


# WRAM variables (direct page) and the HDMA scroll table.
FRAME, TICK60, SPRITE_X = 0x00, 0x01, 0x02
SCROLL_TABLE = 0x0100


def snes_demo():
    c = Code(0x8000)
    c.label("reset")
    boot(c)
    upload(c, sound_program())
    set_reg(c, 0x2140, 0)                     # the first note
    # the picture: mode 1, BG1 map at word $0400, BG2 map at $0800, their tiles at $1000; sprites' at 0, 8 x 8
    set_reg(c, 0x2105, 0x01)
    set_reg(c, 0x2107, 0x04)
    set_reg(c, 0x2108, 0x08)
    set_reg(c, 0x210B, 0x11)
    stz(c, 0x2101)
    set_reg(c, 0x2115, 0x80)                  # VRAM: a word per high-byte write
    c.op(LDX_I, 0x00, 0x10, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "bg_tiles", 6 * 32)
    c.op(LDX_I, 0x00, 0x00, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "obj_tiles", 32)
    c.op(LDX_I, 0x00, 0x04, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "bg1_map", 4 * 64)
    c.op(LDX_I, 0x00, 0x08, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "bg2_map", 2048)
    stz(c, 0x2121)
    dma(c, 0, 0x02, 0x22, "colours", 2 * 160)
    stz(c, 0x2102)
    stz(c, 0x2103)
    dma(c, 0, 0x02, 0x04, "oam", 544)
    # the PAL block: row 5, column 12 (tile 4 green on PAL, tile 5 red on NTSC)
    c.op(LDX_I, 0xAC, 0x04, STX_A, 0x16, 0x21)  # $0400 + 5 x 32 + 12
    c.op(LDA_A, 0x3F, 0x21, AND_I, 0x10)
    c.rel8(BNE, "pal")
    c.op(LDA_I, 5)
    c.rel8(BRA, "pal_done")
    c.label("pal")
    c.op(LDA_I, 4)
    c.label("pal_done")
    sta(c, 0x2118)
    stz(c, 0x2119)
    # the HDMA tables: BG2HOFS (32 lines still, then the scroll), COLDATA (blue rising every 8 lines)
    c.op(LDX_I, 0, 0)
    c.label("copy_hdma")
    c.abs16(LDA_AX, "scroll_init")
    c.op(STA_AX, SCROLL_TABLE & 0xFF, SCROLL_TABLE >> 8, INX, CPX_I, 10, 0)
    c.rel8(BNE, "copy_hdma")
    set_reg(c, 0x4310, 0x02)                  # channel 1: write twice to BG2HOFS, from WRAM
    set_reg(c, 0x4311, 0x0F)
    c.op(LDX_I, SCROLL_TABLE & 0xFF, SCROLL_TABLE >> 8, STX_A, 0x12, 0x43)
    set_reg(c, 0x4314, 0x7E)
    set_reg(c, 0x4320, 0x00)                  # channel 2: COLDATA, from ROM
    set_reg(c, 0x4321, 0x32)
    c.op(LDX_I, 0, 0)
    c.fixups.append(("abs", len(c.data) - 2, "gradient", 0))
    c.op(STX_A, 0x22, 0x43)
    stz(c, 0x4324)
    set_reg(c, 0x420C, 0x06)
    # colour math: add the fixed colour to the backdrop; BG1, BG2 and the sprites on the main screen
    stz(c, 0x2130)
    set_reg(c, 0x2131, 0x20)
    set_reg(c, 0x212C, 0x13)
    c.op(STZ_D, FRAME, STZ_D, SPRITE_X)
    c.op(LDA_I, 60, STA_D, TICK60)
    set_reg(c, 0x2100, 0x0F)
    set_reg(c, 0x4200, 0x81)                  # NMI and the automatic joypad reading on, last
    c.label("main")
    c.op(WAI)
    c.rel8(BRA, "main")

    c.label("nmi")
    c.op(PHA, 0xDA, 0x5A)                     # PHA; PHX; PHY
    c.op(LDA_A, 0x10, 0x42)                   # the NMI flag read
    c.op(INC_D, FRAME, INC_D, SPRITE_X)
    c.op(LDA_D, FRAME)                        # the scroll below the bar: one pixel a frame
    c.op(STA_A, (SCROLL_TABLE + 4) & 0xFF, SCROLL_TABLE >> 8, STA_A, (SCROLL_TABLE + 7) & 0xFF, SCROLL_TABLE >> 8)
    stz(c, 0x2102)                            # sprite 0: X, Y 120, tile 0, priority 3
    stz(c, 0x2103)
    c.op(LDA_D, SPRITE_X)
    sta(c, 0x2104)
    set_reg(c, 0x2104, 120)
    stz(c, 0x2104)
    set_reg(c, 0x2104, 0x30)
    c.op(DEC_D, TICK60)                       # a second: the counter in the battery RAM, the note to the SMP
    c.rel8(BNE, "no_second")
    c.op(LDA_I, 60, STA_D, TICK60)
    c.op(LDA_L, 0x00, 0x00, 0x70, INC, STA_L, 0x00, 0x00, 0x70)
    sta(c, 0x2140)
    c.label("no_second")
    # the counter's eight bits as blocks in row 5, columns 2-9 (tile 4 green: 1, tile 5 red: 0)
    c.op(LDX_I, 0xA2, 0x04, STX_A, 0x16, 0x21)
    c.op(LDA_L, 0x00, 0x00, 0x70, STA_D, 0x03)
    c.op(LDY_I, 8, 0)
    c.label("bits")
    c.op(0x06, 0x03)                          # ASL $03: the next bit into the carry
    c.op(LDA_I, 5)
    c.rel8(BCC, "bit0")
    c.op(LDA_I, 4)
    c.label("bit0")
    sta(c, 0x2118)
    stz(c, 0x2119)
    c.op(DEY)
    c.rel8(BNE, "bits")
    c.op(0x7A, 0xFA, PLA, RTI)                # PLY; PLX; PLA

    c.label("scroll_init")
    c.op(32, 0, 0, 127, 0, 0, 65, 0, 0, 0)
    c.label("gradient")
    for half in range(2):
        c.op(0x80 | 112)
        for i in range(112):
            c.op(0x80 | min(31, (half * 112 + i) // 8))
    c.op(0)
    c.label("bg_tiles")                       # tiles 0-5 at word $1000: clear, the bar, the stripes, -, green, red
    c.data += solid(0)
    c.data += solid(1)
    c.data += tile4(["22220000"] * 8)
    c.data += solid(0)
    c.data += solid(2)
    c.data += solid(3)
    c.label("obj_tiles")
    c.data += tile4(["11111111", "1aaaaaa1", "1a1111a1", "1a1aa1a1", "1a1aa1a1", "1a1111a1", "1aaaaaa1", "11111111"])
    c.label("bg1_map")                        # rows 0-3: the bar (tile 1, priority 1)
    for _ in range(4 * 32):
        c.op(0x01, 0x20)
    c.label("bg2_map")                        # 32 x 32 stripes (tile 2, palette 1)
    for _ in range(32 * 32):
        c.op(0x02, 0x04)
    c.label("colours")                        # 160 colours: palette 0 BG1's, 1 BG2's, 128-143 the sprites'
    colours = bytearray(2 * 160)
    for i, (r, g, b) in {0: (2, 2, 6), 1: (28, 28, 28), 2: (4, 26, 6), 3: (28, 4, 4), 18: (24, 16, 4),
                         129: (31, 31, 0), 138: (31, 8, 0)}.items():
        colours[i * 2:i * 2 + 2] = bgr(r, g, b)
    c.data += colours
    c.label("oam")
    for _ in range(128):
        c.op(0, 224, 0, 0)
    c.data += bytes(32)
    sound = sound_program()
    c.label("sound")
    c.data += sound
    code = c.done()
    assert (len(sound) & 0xFF) != 0xFE  # the start-up program's last counter must not be 0
    rom = bytearray(0x10000)
    rom[0:len(code)] = code
    header(rom, 0x7FC0, "DREAMBOY SNES DEMO", 0x20, 0x02, 0x01,
           {NMI_NATIVE: c.labels["nmi"], RESET_EMU: c.labels["reset"]})
    return bytes(rom)


# ---------------------------------------------------------------------------------------------------------------

def solid_screen(c, colour_label):
    """CGRAM 0 from a 2-byte table at a label (8-bit A, 16-bit X)."""
    stz(c, 0x2121)
    c.abs16(LDA_A, colour_label)
    sta(c, 0x2122)
    c.abs16(LDA_A, colour_label, 1)
    sta(c, 0x2122)


def far(c, skip_op, target):
    """A branch too far for 8 bits: the opposite branch over a BRL."""
    c.op(skip_op, 3)
    c.rel16(BRL, target)


def snes_hirom():
    size = 512 * 1024
    rom = bytearray(size)
    for b in range(8):  # each 64 KiB bank: a marker at $0000 and another at $8000
        rom[b * 0x10000] = 0xA0 + b
        rom[b * 0x10000 + 0x8000 + 0x7000] = 0xB0 + b
    c = Code(0x8000, bank=0xC0)
    c.label("reset")
    boot(c)
    c.long24(JML, "fast")                     # on in bank $C0, where FastROM counts
    c.label("fast")
    c.op(STZ_D, 0x00)                         # $00: the failing step (0: none)
    c.op(LDX_I, 0, 0)                         # X: the bank 0-7; the steps: 1 + 4 x bank + which mirror
    c.label("bank")
    c.op(TXA, STA_D, 0x04)
    c.op(CLC, ADC_I, 0xC0, STA_D, 0x12)       # $10-$12: a long pointer
    c.op(STZ_D, 0x10, STZ_D, 0x11)
    c.op(LDA_I, 0xA0, CLC, 0x65, 0x04, STA_D, 0x05)   # $05: the marker at $0000 (ADC dp = $65)
    c.op(0xA7, 0x10, CMP_A, 0x05, 0x00)       # LDA [$10]; CMP $0005: $C0-$C7:0000
    far(c, BEQ, "fail")
    c.op(LDA_D, 0x12, SEC, SBC_I, 0x80, STA_D, 0x12)  # $40-$47:0000
    c.op(0xA7, 0x10, CMP_A, 0x05, 0x00)
    far(c, BEQ, "fail")
    c.op(LDA_I, 0xB0, CLC, 0x65, 0x04, STA_D, 0x05)   # the marker at $F000 of the bank's upper half
    c.op(LDA_D, 0x12, SEC, SBC_I, 0x40, STA_D, 0x12)  # $00-$07:F000, the system banks' mirror of the upper half
    c.op(LDA_I, 0xF0, STA_D, 0x11)
    c.op(0xA7, 0x10, CMP_A, 0x05, 0x00)
    far(c, BEQ, "fail")
    c.op(LDA_D, 0x12, ORA_I, 0x80, STA_D, 0x12)       # $80-$87:F000
    c.op(0xA7, 0x10, CMP_A, 0x05, 0x00)
    far(c, BEQ, "fail")
    c.op(INX, CPX_I, 8, 0)
    c.rel8(BNE, "bank")
    # the speed: the same loop timed with the H counter, FastROM off then on; on must take fewer dots
    stz(c, 0x420D)
    c.abs16(JSR, "timed")
    c.op(LDA_D, 0x20, STA_D, 0x22)            # $22: the dots with FastROM off
    set_reg(c, 0x420D, 0x01)
    c.abs16(JSR, "timed")
    c.op(LDA_D, 0x20, CMP_A, 0x22, 0x00)      # on < off
    c.op(LDX_I, 33, 0)
    far(c, BCC, "fail")
    c.op(LDA_D, 0x20, CMP_I, 0)               # and not nothing
    far(c, BNE, "fail")
    solid_screen(c, "green")
    c.rel16(BRL, "show")
    c.label("fail")                           # X + 1 (or 34 for the speed) blocks in row 2
    c.op(INX, TXA, STA_D, 0x00)
    solid_screen(c, "red")
    set_reg(c, 0x2105, 0x00)
    set_reg(c, 0x2107, 0x04)                  # BG1's map at word $0400, its tiles at 0: tile 1 solid colour 1
    set_reg(c, 0x2115, 0x80)
    c.op(LDX_I, 8, 0, STX_A, 0x16, 0x21)
    for _ in range(8):
        set_reg(c, 0x2118, 0xFF)
        stz(c, 0x2119)
    set_reg(c, 0x2121, 1)
    set_reg(c, 0x2122, 0xFF)
    set_reg(c, 0x2122, 0x7F)
    c.op(LDX_I, 0x40, 0x04, STX_A, 0x16, 0x21)  # row 2
    c.label("block")
    set_reg(c, 0x2118, 0x01)
    stz(c, 0x2119)
    c.op(DEC_D, 0x00)
    c.rel8(BNE, "block")
    set_reg(c, 0x212C, 0x01)
    c.label("show")
    set_reg(c, 0x2100, 0x0F)
    c.label("halt")
    c.rel8(BRA, "halt")
    # timed: waits for an H counter below 20 (bit 8 clear), then 20 NOPs; $20 = the dots they took
    c.label("timed")
    c.label("line")
    c.op(LDA_A, 0x37, 0x21, LDA_A, 0x3C, 0x21, STA_D, 0x24, LDA_A, 0x3C, 0x21)  # latch; H low; H's bit 8
    c.op(AND_I, 0x01)
    c.rel8(BNE, "line")
    c.op(LDA_D, 0x24, CMP_I, 20)
    c.rel8(BCS, "line")                       # start early in a line (H < 20), so the loop stays in it
    c.op(LDA_A, 0x3F, 0x21)                   # reset the byte flip-flops
    for _ in range(20):
        c.op(NOP)
    c.op(LDA_A, 0x37, 0x21, LDA_A, 0x3C, 0x21, SEC, 0xE5, 0x24, STA_D, 0x20)  # SBC $24
    c.op(LDA_A, 0x3C, 0x21, LDA_A, 0x3F, 0x21)
    c.op(RTS)
    c.label("green")
    c.data += bgr(4, 24, 6)
    c.label("red")
    c.data += bgr(26, 4, 4)
    code = c.done()
    rom[0x8000:0x8000 + len(code)] = code
    header(rom, 0xFFC0, "DREAMBOY SNES HIROM", 0x31, 0x00, 0x00,
           {RESET_EMU: c.labels["reset"]})
    return bytes(rom)


# ---------------------------------------------------------------------------------------------------------------
# 5 x 7 letters, drawn at half-pixel pairs (each pixel two half-pixels wide) in mode 5's 16-wide tiles.
FONT = {
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    " ": ["00000"] * 7,
}


def glyph_tiles(ch):
    """The letter as two 4 bpp tiles (left and right half of a 16-half-pixel cell), colour 1 on 0."""
    rows = []
    for y in range(8):
        r = FONT[ch][y] if y < 7 else "00000"
        half = "".join(("11" if b == "1" else "00") for b in r) + "000000"
        rows.append(half)
    return tile4([r[:8] for r in rows]) + tile4([r[8:16] for r in rows])


def snes_hires():
    c = Code(0x8000)
    c.label("reset")
    boot(c)
    set_reg(c, 0x2115, 0x80)
    c.op(LDX_I, 0, 0, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "tiles", 32 * 20)
    c.op(LDX_I, 0x00, 0x04, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "map5", 2 * 32 * 14)
    c.op(LDX_I, 0x00, 0x08, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "map_red", 2 * 32 * 32)
    c.op(LDX_I, 0x00, 0x0C, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "map_green", 2 * 32 * 32)
    stz(c, 0x2121)
    dma(c, 0, 0x02, 0x22, "colours", 32)
    # the upper half: mode 5, BG1 (map $0400) on both screens; the lower half by HDMA: mode 1, BG1 (map $0800, red
    # stripes) on the main screen, BG2 (map $0C00, green stripes) on the sub screen, SETINI bit 3
    set_reg(c, 0x210B, 0x00)
    set_reg(c, 0x2108, 0x0C)
    for ch, (mode, bbad, table) in enumerate(((0x04, 0x05, "h_mode"), (0x00, 0x33, "h_setini"),
                                              (0x01, 0x2C, "h_screens")), start=1):
        base = 0x4300 + ch * 16
        set_reg(c, base, mode)
        set_reg(c, base + 1, bbad)
        c.op(LDX_I, 0, 0)
        c.fixups.append(("abs", len(c.data) - 2, table, 0))
        c.op(STX_A, (base + 2) & 0xFF, (base + 2) >> 8)
        stz(c, base + 4)
    set_reg(c, 0x420C, 0x0E)
    set_reg(c, 0x2100, 0x0F)
    c.label("halt")
    c.op(WAI)
    c.rel8(BRA, "halt")
    # HDMA: lines 0-111 as the upper half, then the lower half's values
    c.label("h_mode")                         # $2105 BGMODE, $2106 MOSAIC, $2107 BG1SC, $2108 BG2SC
    c.op(112, 0x05, 0x00, 0x04, 0x0C, 1, 0x01, 0x00, 0x08, 0x0C, 0)
    c.label("h_setini")
    c.op(112, 0x00, 1, 0x08, 0)
    c.label("h_screens")                      # $212C TM, $212D TS
    c.op(112, 0x01, 0x01, 1, 0x01, 0x02, 0)
    c.label("tiles")                          # tile 0 clear; 2-17 the letters (pairs); 18 red stripes; 19 green
    c.data += solid(0) + solid(0)
    letters = "HIRESOK "
    for ch in letters:
        c.data += glyph_tiles(ch)
    c.data += tile4(["11110000"] * 8)
    c.data += tile4(["22222222"] * 4 + ["00000000"] * 4)
    c.label("map5")                           # rows 6-7: "HIRES OK" from column 4 (each letter one 16-wide entry)
    entries = [0] * (32 * 14)
    for i, ch in enumerate("HIRES OK"):
        entries[6 * 32 + 4 + i] = 2 + 2 * letters.index(ch)
    for e in entries:
        c.op(e & 0xFF, e >> 8)
    c.label("map_red")
    for _ in range(32 * 32):
        c.op(18, 0)
    c.label("map_green")
    for _ in range(32 * 32):
        c.op(19, 0)
    c.label("colours")
    c.data += bgr(0, 0, 8) + bgr(31, 31, 31) + bgr(4, 28, 4) + bytes(26)
    code = c.done()
    rom = bytearray(0x8000)
    rom[0:len(code)] = code
    # the red stripes use colour 1 (white) in mode 5 and red in mode 1: colour 1 is shared, so make it red
    colours = c.labels["colours"] - 0x8000
    rom[colours + 2:colours + 4] = bgr(31, 6, 6)
    header(rom, 0x7FC0, "DREAMBOY SNES HIRES", 0x20, 0x00, 0x00, {RESET_EMU: c.labels["reset"]})
    return bytes(rom)


# ---------------------------------------------------------------------------------------------------------------
# The DSP-1 picture. The chip's data register at $30:8000 (LoROM up to 1 MiB, no RAM).
DR = (0x00, 0x80, 0x30)
STA_LX = 0x9F  # STA long,X
FLOOR_FROM, CENTRE = 48, 112                 # the first floor line; the screen's centre line
FLOOR_LINES = 224 - FLOOR_FROM                # 176 = 127 + 49 (two repeat runs of HDMA)
VIEW = (512, 512, 0, 1000, 256)               # Fx, Fy, Fz, Lfe, Les; then Aas (turning) and Azs
AZS = 0x3400                                  # about 73° from straight down: the horizon near line 34


def dsp_out(c, value):
    c.op(LDA_I, value & 0xFF, STA_L, *DR)


def dsp_words(c, op, words):
    dsp_out(c, op)
    for w in words:
        dsp_out(c, w)
        dsp_out(c, (w & 0xFFFF) >> 8)


def dsp_read(c, dp):
    """One answer word into direct page dp, dp + 1."""
    c.op(LDA_L, *DR, STA_D, dp, LDA_L, *DR, STA_D, dp + 1)


def snes_dsp1():
    import math
    checks = [  # (command, inputs, the words to compare: (index, expected, tolerance))
        (0x00, (0x4000, 0x3000), [(0, 0x1800, 1)]),
        (0x10, (0x6000, 0), [(0, round(32768 * 2 / 3), 2), (1, 1, 0)]),  # 1 / 0.75 = (2/3) x 2^1
        (0x04, (0x2000, 0x4000), [(0, math.floor(0x4000 * 32767 * math.sqrt(0.5) / 32768), 1),
                                  (1, math.floor(0x4000 * 32767 * math.sqrt(0.5) / 32768), 1)]),
    ]
    c = Code(0x8000)
    c.label("reset")
    boot(c)
    # the checks: $30-$32 hold each sprite's attribute (palette 0 green, 1 red)
    for i, (op, words, compare) in enumerate(checks):
        c.op(LDA_I, 0x30, STA_D, 0x30 + i)
        dsp_words(c, op, words)
        for k in range(max(w[0] for w in compare) + 1):
            dsp_read(c, 0x40 + 2 * k)
        for k, want, tol in compare:  # |answer - want| <= tol, in 16 bits
            c.op(REP, 0x20, LDA_D, 0x40 + 2 * k, SEC, SBC_I, want & 0xFF, (want >> 8) & 0xFF)
            c.op(CLC, ADC_I, tol, 0, CMP_I, 2 * tol + 1, 0, SEP, 0x20)
            c.op(BCC, 4, LDA_I, 0x32, STA_D, 0x30 + i)
    # the floor's VRAM: the map (low bytes) one tile per 32 pixels alternating, tiles 0 and 1 (high bytes) solid
    stz(c, 0x2115)
    c.op(LDX_I, 0, 0, STX_A, 0x16, 0x21)
    c.label("map")
    c.op(REP, 0x20, TXA, LSR, LSR, LSR, LSR, LSR, LSR, LSR, STA_D, 0x02, TXA, 0x45, 0x02)  # EOR $02
    c.op(LSR, LSR, AND_I, 0x01, 0x00, SEP, 0x20)
    sta(c, 0x2118)
    c.op(INX, CPX_I, 0x00, 0x40)
    c.rel8(BNE, "map")
    set_reg(c, 0x2115, 0x80)
    c.op(LDX_I, 0, 0, STX_A, 0x16, 0x21)
    for colour in (1, 2):
        c.op(LDY_I, 64, 0, LDA_I, colour)
        c.label(f"tile{colour}")
        sta(c, 0x2119)
        c.op(DEY)
        c.rel8(BNE, f"tile{colour}")
    # the sprites' tile at word $4000 (OBSEL base 2): 4 bpp, colour 1
    c.op(LDX_I, 0x00, 0x40, STX_A, 0x16, 0x21)
    c.op(LDY_I, 8, 0)
    c.label("obj_tile")
    set_reg(c, 0x2118, 0xFF)
    stz(c, 0x2119)
    c.op(DEY)
    c.rel8(BNE, "obj_tile")
    c.op(LDY_I, 8, 0)
    c.label("obj_tile2")
    stz(c, 0x2118)
    stz(c, 0x2119)
    c.op(DEY)
    c.rel8(BNE, "obj_tile2")
    set_reg(c, 0x2101, 0x02)
    # OAM: the three check sprites, then the rest below the picture
    stz(c, 0x2102)
    stz(c, 0x2103)
    for i in range(3):
        set_reg(c, 0x2104, 16 + 16 * i)
        set_reg(c, 0x2104, 16)
        stz(c, 0x2104)
        c.op(LDA_D, 0x30 + i)
        sta(c, 0x2104)
    c.op(LDY_I, 125, 0)
    c.label("oam_rest")
    stz(c, 0x2104)
    set_reg(c, 0x2104, 240)
    stz(c, 0x2104)
    stz(c, 0x2104)
    c.op(DEY)
    c.rel8(BNE, "oam_rest")
    c.op(LDY_I, 32, 0)
    c.label("oam_high")
    stz(c, 0x2104)
    c.op(DEY)
    c.rel8(BNE, "oam_high")
    # colours: the sky, the light and dark checks; sprite palettes 0 (green) and 1 (red)
    for index, colour in ((0, bgr(12, 20, 31)), (1, bgr(28, 28, 26)), (2, bgr(6, 10, 18)),
                          (129, bgr(4, 28, 6)), (145, bgr(30, 4, 4))):
        set_reg(c, 0x2121, index)
        set_reg(c, 0x2122, colour[0])
        set_reg(c, 0x2122, colour[1])
    set_reg(c, 0x2105, 0x07)
    stz(c, 0x211A)
    # the two HDMA buffers' fixed bytes: AB at $7E:2000 (+$1000), CD at $7E:2800 (+$1000)
    first = FLOOR_LINES - 49
    for buf in (0x2000, 0x3000):
        for table, ident in ((buf, (0x00, 0x01, 0x00, 0x00)), (buf + 0x800, (0x00, 0x00, 0x00, 0x01))):
            fixed = {0: FLOOR_FROM, 1: ident[0], 2: ident[1], 3: ident[2], 4: ident[3], 5: 0x80 | first,
                     6 + 4 * first: 0x80 | 49, 7 + 4 * FLOOR_LINES: 0}
            for off, v in fixed.items():
                c.op(LDA_I, v, STA_L, (table + off) & 0xFF, (table + off) >> 8, 0x7E)
    # HDMA: channel 1 A, B ($211B / $211C, mode 3), 2 C, D ($211D / $211E), 3 TM by line (a table in this ROM)
    for ch, bbad in ((1, 0x1B), (2, 0x1D)):
        set_reg(c, 0x4300 + ch * 16, 0x03)
        set_reg(c, 0x4301 + ch * 16, bbad)
        set_reg(c, 0x4304 + ch * 16, 0x7E)
    set_reg(c, 0x4330, 0x00)
    set_reg(c, 0x4331, 0x2C)
    c.op(LDX_I, 0, 0)
    c.fixups.append(("abs", len(c.data) - 2, "tm_table", 0))
    c.op(STX_A, 0x32, 0x43)
    stz(c, 0x4334)
    c.op(REP, 0x20, STZ_D, 0x10, STZ_D, 0x14, SEP, 0x20)  # $10: the azimuth; $14: the buffer being built
    # every frame
    c.label("frame")
    c.op(REP, 0x20, LDA_D, 0x10, CLC, ADC_I, 0x80, 0x00, STA_D, 0x10, SEP, 0x20)
    dsp_words(c, 0x02, VIEW)
    c.op(LDA_D, 0x10)
    c.op(STA_L, *DR)
    c.op(LDA_D, 0x11)
    c.op(STA_L, *DR)
    dsp_out(c, AZS)
    dsp_out(c, AZS >> 8)
    for dp in (0x24, 0x26, 0x20, 0x22):           # Vof, Vva, Cx, Cy
        dsp_read(c, dp)
    dsp_words(c, 0x0A, (FLOOR_FROM - CENTRE,))
    c.op(REP, 0x20, LDA_D, 0x14, CLC, ADC_I, 6, 0, TAX, SEP, 0x20)
    for run, lines in ((1, first), (2, 49)):
        c.op(LDY_I, lines, 0)
        c.label(f"line{run}")
        for k in range(8):                        # A, B into the AB table; C, D into the CD table
            base = 0x2000 + (k & 3) + (0x800 if k >= 4 else 0)
            c.op(LDA_L, *DR, STA_LX, base & 0xFF, base >> 8, 0x7E)
        c.op(INX, INX, INX, INX, DEY)
        c.op(BEQ, 3)
        c.rel16(BRL, f"line{run}")
        c.op(INX)                                 # over the second run's line count
    c.label("vblank")
    c.op(LDA_A, 0x12, 0x42)
    c.rel8(BPL, "vblank")
    # show the buffer just built; the mode 7 centre and scroll from Cx, Cy
    c.op(REP, 0x20, LDA_D, 0x14, CLC, ADC_I, 0x00, 0x20)
    c.op(STA_A, 0x12, 0x43, CLC, ADC_I, 0x00, 0x08, STA_A, 0x22, 0x43)
    c.op(LDA_D, 0x14, 0x49, 0x00, 0x10, STA_D, 0x14)  # EOR #$1000
    c.op(LDA_D, 0x20, SEC, SBC_I, 128, 0, STA_D, 0x28, LDA_D, 0x22, SEC, SBC_I, CENTRE, 0, STA_D, 0x2A, SEP, 0x20)
    for reg, dp in ((0x211F, 0x20), (0x2120, 0x22), (0x210D, 0x28), (0x210E, 0x2A)):
        c.op(LDA_D, dp)
        sta(c, reg)
        c.op(LDA_D, dp + 1)
        sta(c, reg)
    set_reg(c, 0x420C, 0x0E)
    set_reg(c, 0x2100, 0x0F)
    c.label("vblank_end")
    c.op(LDA_A, 0x12, 0x42)
    c.rel8(BMI, "vblank_end")
    c.rel16(BRL, "frame")
    c.label("tm_table")                           # sprites only above the floor, then BG1 too
    c.op(FLOOR_FROM, 0x10, 1, 0x11, 0)
    code = c.done()
    rom = bytearray(0x8000)
    rom[0:len(code)] = code
    header(rom, 0x7FC0, "DREAMBOY SNES DSP1", 0x20, 0x03, 0x00, {RESET_EMU: c.labels["reset"]})
    return bytes(rom)


# ---------------------------------------------------------------------------------------------------------------
# The Super FX test ROM (21b Task 6).

class Gsu(Code):
    """Super FX (GSU) machine code beside the 65816's (fullsnes, the GSU opcode chapters). A jump runs the byte behind
    it first, so every branch here is followed by a NOP."""

    def ibt(self, r, value):                      # IBT Rr,#value (sign-extended)
        self.op(0xA0 | r, value)

    def iwt(self, r, value):                      # IWT Rr,#value
        self.op(0xF0 | r, value, value >> 8)

    def move(self, dst, src):                     # MOVE Rdst,Rsrc = WITH Rsrc; TO Rdst
        self.op(0x20 | src, 0x10 | dst)

    def inc(self, r):
        self.op(0xD0 | r)

    def dec(self, r):
        self.op(0xE0 | r)

    def branch(self, opcode, target):
        self.rel8(opcode, target)
        self.op(G_NOP)


G_STOP, G_NOP, G_CACHE, G_BNE, G_BPL, G_LOOP, G_PLOT, G_COLOR = 0x00, 0x01, 0x02, 0x08, 0x0A, 0x3C, 0x4C, 0x4E
G_ALT1, G_FROM_R2, G_FROM_R5, G_CMP_R0, G_IWT_R15 = 0x3D, 0xB2, 0xB5, (0x3F, 0x60), 0xFF


def gsu_card(g, name, busy):
    """The test card's GSU program. The CPU gives R8 = the screen's height, R9 = a colour bar's width (so that 256
    pixels show every colour of the depth) and R10 = the boot counter. It clears the screen by plotting colour 0,
    then draws: colour bars on rows 16-47; a border and a diagonal; a square of colour 3 whose left half is plotted
    again with colour 0 while colour 0 is transparent (it stays) and with a hole plotted while it is not; a dithered
    square (colours 1 and 2 in a check; one colour in 256 colours, which do not dither); a bar of R10 + 1 pixels.
    RPIX at the end writes the last pixels out. `busy`: instead of STOP it starts again, for ever."""
    count = [0]

    def lab():
        count[0] += 1
        return f"{name}_{count[0]}"

    def run(pixels=None, reg=None):               # PLOT along the row from R1: `pixels`, or the register's count
        if reg is None:
            g.iwt(12, pixels)
        else:
            g.move(12, reg)
            g.inc(12)
        g.move(13, 15)                            # R13 = the next opcode's address: the loop's start
        g.op(G_PLOT, G_LOOP, G_NOP)

    def colour(v):
        g.ibt(0, v)
        g.op(G_COLOR)

    def mode(v):                                  # CMODE: bit 0 colour 0 is drawn, bit 1 dither
        g.ibt(0, v)
        g.op(G_ALT1, G_COLOR)

    def rows_down(body):                          # R2 = R8 - 1 down to 0
        g.move(2, 8)
        g.dec(2)
        top = lab()
        g.label(top)
        body()
        g.dec(2)
        g.branch(G_BPL, top)

    def until_row(top, last):                     # INC R2; back to `top` until R2 = last
        g.inc(2)
        g.ibt(0, last)
        g.op(G_FROM_R2, *G_CMP_R0)
        g.branch(G_BNE, top)

    def rect(x, y, w, h):
        g.ibt(2, y)
        top = lab()
        g.label(top)
        g.iwt(1, x)
        run(w)
        until_row(top, y + h)

    g.label(name)
    mode(1)
    colour(0)
    g.op(G_CACHE)                                 # from here on the code runs from the cache
    rows_down(lambda: (g.ibt(1, 0), run(256)))    # the clear
    g.ibt(2, 16)                                  # the colour bars
    bar_row, bar_px, bar_next = lab(), lab(), lab()
    g.label(bar_row)
    g.ibt(1, 0)
    g.ibt(5, 0)
    g.move(6, 9)
    g.iwt(12, 256)
    g.move(13, 15)
    g.label(bar_px)
    g.op(G_FROM_R5, G_COLOR, G_PLOT)
    g.dec(6)
    g.branch(G_BNE, bar_next)
    g.move(6, 9)
    g.inc(5)
    g.label(bar_next)
    g.op(G_LOOP, G_NOP)
    until_row(bar_row, 48)
    colour(3)                                     # the border
    g.ibt(2, 0)
    g.ibt(1, 0)
    run(256)
    g.move(2, 8)
    g.dec(2)
    g.ibt(1, 0)
    run(256)
    rows_down(lambda: (g.ibt(1, 0), g.op(G_PLOT), g.iwt(1, 255), g.op(G_PLOT)))
    colour(2)                                     # the diagonal
    rows_down(lambda: (g.move(1, 2), g.op(G_PLOT)))
    colour(3)                                     # the square
    rect(32, 64, 32, 32)
    mode(0)                                       # colour 0 transparent: nothing is drawn
    colour(0)
    rect(32, 64, 16, 32)
    mode(1)                                       # colour 0 drawn: a hole
    rect(56, 72, 8, 16)
    mode(3)                                       # dither
    colour(0x21)
    rect(128, 64, 32, 32)
    mode(1)
    colour(1)                                     # the boot counter's bar
    g.ibt(2, 104)
    top = lab()
    g.label(top)
    g.ibt(1, 32)
    run(reg=10)
    until_row(top, 108)
    g.op(G_ALT1, G_PLOT)                          # RPIX
    if busy:
        g.abs16(G_IWT_R15, name)
        g.op(G_NOP)
    else:
        g.op(G_STOP, G_NOP)


def snes_superfx():
    # BGMODE, SCMR's depth and height bits, the height, a bar's width, the tiles' bytes, a blank tile's VRAM word
    # address and its bytes (a tile no card's pixels reach, for the map rows below the screen)
    cards = [
        (0x00, 0x00, 128, 64, 0x2000, 1023 * 8, 16),    # 4 colours, 128 lines: mode 0's BG1
        (0x01, 0x05, 160, 16, 0x5000, 1023 * 16, 32),   # 16 colours, 160 lines: mode 1's BG1
        (0x03, 0x23, 192, 1, 0xC000, 800 * 32, 64),     # 256 colours, 192 lines: mode 3's BG1
        (0x01, 0x25, 256, 16, 0x8000, 800 * 32, 64),    # 16 colours, OBJ mode (256 lines; every map row is its own)
    ]
    blank = (1023, 1023, 800, 0)
    c = Gsu(0x8000)
    c.label("reset")
    boot(c)
    # The CPU cannot read the ROM while the GSU has it: this routine in RAM ($1000) starts the GSU (A = R15's high
    # byte) and waits there for GO to clear. STA $301F; wait: LDA $3030; AND #$20; BNE wait; RTS
    for i, b in enumerate((0x8D, 0x1F, 0x30, 0xAD, 0x30, 0x30, 0x29, 0x20, 0xD0, 0xF9, RTS)):
        set_reg(c, 0x1000 + i, b)
    c.op(LDA_L, 0xF0, 0xFF, 0x70, INC, STA_L, 0xF0, 0xFF, 0x70, STA_D, 0x10)  # the boot counter, in the battery RAM
    stz(c, 0x2121)
    dma(c, 0, 0x00, 0x22, "palette", 512)
    set_reg(c, 0x2107, 0x70)                      # BG1's map at word $7000, its tiles at 0
    stz(c, 0x210B)
    set_reg(c, 0x210E, 0xFF)                      # BG1VOFS = -1: the first line shows the GSU's row 0
    sta(c, 0x210E)
    set_reg(c, 0x212C, 0x01)
    set_reg(c, 0x2115, 0x80)
    set_reg(c, 0x4200, 0x01)                      # the joypad is read every frame
    set_reg(c, 0x3037, 0x80)                      # CFGR: no IRQ at STOP
    set_reg(c, 0x3039, 0x01)                      # CLSR: 21.48 MHz
    stz(c, 0x3038)                                # SCBR: the screen at the RAM's start
    stz(c, 0x3034)                                # PBR

    def start(k, label):                          # R15 = the label, through the RAM routine
        c.abs16(LDX_I, label)
        c.op(0x86, 0x12, LDA_D, 0x12)             # STX $12
        sta(c, 0x301E)
        c.op(LDA_D, 0x13, JSR, 0x00, 0x10)

    c.label("again")
    for k, (bgmode, scmr, height, bar, size, blank_at, blank_bytes) in enumerate(cards):
        set_reg(c, 0x2100, 0x80)
        set_reg(c, 0x2105, bgmode)
        c.op(LDX_I, 0x00, 0x70, STX_A, 0x16, 0x21)
        dma(c, 0, 0x01, 0x18, f"map{k}", 2048)
        set_reg(c, 0x303A, scmr | 0x18)           # SCMR: the depth and height, both buses to the GSU
        for reg, value in ((8, height), (9, bar)):
            set_reg(c, 0x3000 + 2 * reg, value & 0xFF)
            set_reg(c, 0x3001 + 2 * reg, value >> 8)
        c.op(LDA_D, 0x10)
        sta(c, 0x3014)
        stz(c, 0x3015)                            # R10 = the boot counter
        start(k, "card")
        c.op(LDX_I, 0, 0, STX_A, 0x16, 0x21)      # the GSU's screen to VRAM, the picture off meanwhile
        set_reg(c, 0x4300, 0x01)
        set_reg(c, 0x4301, 0x18)
        c.op(LDX_I, 0, 0, STX_A, 0x02, 0x43)
        set_reg(c, 0x4304, 0x70)
        c.op(LDX_I, size & 0xFF, size >> 8, STX_A, 0x05, 0x43)
        set_reg(c, 0x420B, 0x01)
        c.op(LDX_I, blank_at & 0xFF, blank_at >> 8, STX_A, 0x16, 0x21)
        dma(c, 0, 0x01, 0x18, "zero", blank_bytes, fixed=True)
        set_reg(c, 0x2100, 0x0F)
        c.op(LDY_I, 60, 0)                        # a second; A held: the busy loop instead
        c.label(f"wait{k}")
        c.op(LDA_A, 0x12, 0x42)
        c.rel8(BPL, f"wait{k}")
        c.op(LDA_A, 0x18, 0x42)
        c.rel8(BMI, f"busy{k}")
        c.label(f"vblank{k}")
        c.op(LDA_A, 0x12, 0x42)
        c.rel8(BMI, f"vblank{k}")
        c.op(DEY)
        c.rel8(BNE, f"wait{k}")
        c.rel8(BRA, f"next{k}")
        c.label(f"busy{k}")
        start(k, "busy")                          # never comes back: the GSU keeps the ROM
        c.label(f"next{k}")
    c.rel16(BRL, "again")
    c.label("zero")
    c.op(0x00)
    c.label("palette")
    c.data += bgr(0, 0, 8) + bgr(31, 0, 0) + bgr(0, 31, 0) + bgr(31, 31, 31)
    for i in range(4, 16):
        c.data += bgr(i * 2 & 31, i * 5 & 31, i * 11 & 31)
    for i in range(16, 256):
        c.data += bgr(i & 31, i >> 2 & 31, 31 - (i >> 3))
    for k, (_, _, height, _, _, _, _) in enumerate(cards):
        c.label(f"map{k}")
        rows = height // 8
        for row in range(32):
            for col in range(32):
                if k == 3:                        # OBJ mode: four 16 x 16 quarters
                    tile = (row // 16) * 512 + (col // 16) * 256 + (row % 16) * 16 + col % 16
                else:                             # columns of `rows` tiles
                    tile = col * rows + row if row < rows else blank[k]
                c.data += tile.to_bytes(2, "little")
    gsu_card(c, "card", False)
    gsu_card(c, "busy", True)
    code = c.done()
    rom = bytearray(0x20000)
    rom[0:len(code)] = code
    assert len(code) < 0x7FB0, len(code)
    rom[0x7FBD] = 6                               # the extended header: 64 KiB of RAM
    rom[0x7FDA] = 0x33
    header(rom, 0x7FC0, "DREAMBOY SNES SUPERFX", 0x20, 0x15, 0x00, {RESET_EMU: c.labels["reset"]})
    return bytes(rom)


# ---------------------------------------------------------------------------------------------------------------
# The SA-1 test ROM (21b Task 12). Both processors' code is in bank 0: the CPU's from "reset", the SA-1's from
# "sa1_reset" (CRV) and "sa1_irq" (CIV). Register names are fullsnes's ("SNES Cart SA-1 I/O Map").

CLI, TAY, TYA, JMP, CMP_L, STA_LX, ADC_AX, ADC_D, EOR_D, EOR_I, CMP_D, STX_D = 0x58, 0xA8, 0x98, 0x4C, 0xCF, 0x9F, 0x7D, \
    0x65, 0x45, 0x49, 0xC5, 0x86
SA1_OK, SA1_BAD = 0x30, 0x32                      # a check sprite's attribute: palette 0 (green), palette 1 (red)
SA1_PICTURE = 0x1000                              # the bitmap's place in BW-RAM (64 x 64 pixels of 4 bits)


def dma_from(c, bbad, addr, bank, count, mode=0x01):
    """A DMA on channel 0 from a fixed A-bus address to $21xx (16-bit X assumed)."""
    set_reg(c, 0x4300, mode)
    set_reg(c, 0x4301, bbad)
    c.op(LDX_I, addr & 0xFF, addr >> 8, STX_A, 0x02, 0x43)
    set_reg(c, 0x4304, bank)
    c.op(LDX_I, count & 0xFF, count >> 8, STX_A, 0x05, 0x43)
    set_reg(c, 0x420B, 0x01)


def expect(c, addr, value, fail):
    """LDA addr; CMP #value; to `fail` unless equal (8-bit A)."""
    c.op(LDA_A, addr & 0xFF, addr >> 8, CMP_I, value)
    far(c, BEQ, fail)


def sa1_program(c, dma_bytes, bit_bytes):
    """The SA-1's side: its checks at start, its interrupt handler, the picture and the type-2 tile."""
    # The interrupt handler: the timer counts in $52-$53; a message from the CPU goes to $50.
    c.label("sa1_irq")
    c.op(PHA, LDA_A, 0x01, 0x23, AND_I, 0x40)     # CFR
    c.rel8(BEQ, "sa1_irq_cpu")
    c.op(INC_D, 0x52)
    c.rel8(BNE, "sa1_irq_ack")
    c.op(INC_D, 0x53)
    c.label("sa1_irq_ack")
    set_reg(c, 0x220B, 0x40)                      # CIC: the timer
    c.label("sa1_irq_cpu")
    c.op(LDA_A, 0x01, 0x23)
    c.rel8(BPL, "sa1_irq_end")
    c.op(AND_I, 0x0F, STA_D, 0x50)
    set_reg(c, 0x220B, 0x80)                      # CIC: the CPU's IRQ
    c.label("sa1_irq_end")
    c.op(PLA, RTI)

    c.label("sa1_reset")
    c.op(CLC, XCE, REP, 0x10, SEP, 0x20)
    set_reg(c, 0x222A, 0xFF)                      # CIWP: I-RAM is the SA-1's to write (its stack is there)
    c.op(LDX_I, 0xFF, 0x07, TXS)
    set_reg(c, 0x2227, 0x80)                      # CBWE
    stz(c, 0x223F)                                # BBF: 4 bits a pixel
    for dp in (0x50, 0x52, 0x53, 0x56):
        c.op(STZ_D, dp)
    for dp in (0x43, 0x44, 0x45):
        c.op(LDA_I, SA1_BAD, STA_D, dp)
    c.op(LDA_L, 0x00, 0x7F, 0xC0, STA_D, 0x48)    # (2) the marker of the block the CPU put at $C0
    # (3) a DMA from ROM to I-RAM $0100, 64 bytes, and their sum
    set_reg(c, 0x2230, 0x80)
    c.abs16(LDX_I, "dma_bytes")
    c.op(STX_A, 0x32, 0x22)
    stz(c, 0x2234)
    c.op(LDX_I, 64, 0, STX_A, 0x38, 0x22)
    c.op(LDX_I, 0x00, 0x01, STX_A, 0x35, 0x22)    # DDA: its second byte starts the transfer
    c.op(LDA_A, 0x01, 0x23, AND_I, 0x20)          # CFR: the end flag
    c.rel8(BEQ, "sa1_dma_done")
    set_reg(c, 0x220B, 0x20)
    c.op(LDX_I, 63, 0, LDA_I, 0)
    c.label("sa1_sum")
    c.op(CLC, ADC_AX, 0x00, 0x01, DEX)
    c.rel8(BPL, "sa1_sum")
    c.op(CMP_I, sum(dma_bytes) & 0xFF)
    c.rel8(BNE, "sa1_dma_done")
    c.op(LDA_I, SA1_OK, STA_D, 0x43)
    c.label("sa1_dma_done")
    # (4) the maths unit: $1234 x -2; -1000 / 7; the sum of i x (1000 + i) for i = 1-16
    stz(c, 0x2250)
    c.op(LDX_I, 0x34, 0x12, STX_A, 0x51, 0x22, LDX_I, 0xFE, 0xFF, STX_A, 0x53, 0x22)
    for i, b in enumerate((0x1234 * -2 & 0xFFFFFFFF).to_bytes(4, "little")):
        expect(c, 0x2306 + i, b, "sa1_math_done")
    set_reg(c, 0x2250, 0x01)
    c.op(LDX_I, -1000 & 0xFF, (-1000 >> 8) & 0xFF, STX_A, 0x51, 0x22, LDX_I, 7, 0, STX_A, 0x53, 0x22)
    quotient, remainder = divmod(-1000, 7)        # Python's floor division: the remainder is never negative
    for i, b in enumerate((quotient & 0xFFFF).to_bytes(2, "little") + remainder.to_bytes(2, "little")):
        expect(c, 0x2306 + i, b, "sa1_math_done")
    set_reg(c, 0x2250, 0x02)
    c.op(LDX_I, 1, 0)
    c.label("sa1_products")
    c.op(TXA)
    sta(c, 0x2251)
    stz(c, 0x2252)
    c.op(CLC, ADC_I, 1000 & 0xFF)
    sta(c, 0x2253)
    c.op(LDA_I, 1000 >> 8, ADC_I, 0)
    sta(c, 0x2254)
    c.op(INX, CPX_I, 17, 0)
    c.rel8(BNE, "sa1_products")
    for i, b in enumerate(sum(i * (1000 + i) for i in range(1, 17)).to_bytes(5, "little")):
        expect(c, 0x2306 + i, b, "sa1_math_done")
    c.op(LDA_A, 0x0B, 0x23)                       # OF: no overflow
    c.rel8(BMI, "sa1_math_done")
    c.op(LDA_I, SA1_OK, STA_D, 0x44)
    c.label("sa1_math_done")
    # (5) the bit reader: 5 bits at a time, auto-increment, three values
    set_reg(c, 0x2258, 0x85)
    c.abs16(LDX_I, "bit_bytes")
    c.op(STX_A, 0x59, 0x22)
    stz(c, 0x225B)
    stream = int.from_bytes(bit_bytes, "little")
    for k in range(3):
        value = stream >> (5 * k) & 0xFFFF
        expect(c, 0x230C, value & 0xFF, "sa1_bits_done")
        expect(c, 0x230D, value >> 8, "sa1_bits_done")
    c.op(LDA_I, SA1_OK, STA_D, 0x45)
    c.label("sa1_bits_done")
    # the timer: an IRQ at dot 10 of every line; the CPU's IRQ too
    c.op(LDX_I, 10, 0, STX_A, 0x12, 0x22)
    set_reg(c, 0x2210, 0x01)
    set_reg(c, 0x220A, 0xC0)
    sta(c, 0x2211)
    c.op(LDA_I, 0xFF, STA_D, 0x49, CLI)           # the start-up is over
    # Messages: 5 = answer 6 with an IRQ; 1 = draw the next picture and say when it is ready; 15 = draw for ever.
    c.label("sa1_wait")
    c.op(WAI, LDA_D, 0x50)
    c.rel8(BEQ, "sa1_wait")
    c.op(STZ_D, 0x50, CMP_I, 5)
    c.rel8(BNE, "sa1_not5")
    set_reg(c, 0x2209, 0x86)
    c.rel8(BRA, "sa1_wait")
    c.label("sa1_not5")
    c.op(CMP_I, 15)
    c.rel8(BEQ, "sa1_busy")
    stz(c, 0x2209)                                # not ready
    c.abs16(JSR, "sa1_draw")
    c.abs16(JSR, "sa1_tile")
    set_reg(c, 0x2230, 0xB0)                      # DCNT: character conversion type 1, for the CPU's DMA
    set_reg(c, 0x2209, 0x01)                      # ready
    c.op(INC_D, 0x56)
    c.rel8(BRA, "sa1_wait")
    c.label("sa1_busy")
    c.abs16(JSR, "sa1_draw")
    c.abs16(JSR, "sa1_tile")
    c.op(INC_D, 0x56)
    c.rel8(BRA, "sa1_busy")

    # The picture through the bitmap view: pixel (x, y) = ((x + t) ^ y) / 4, t the picture's number.
    c.label("sa1_draw")
    c.op(LDX_I, 0, 0, STZ_D, 0x54)
    c.label("sa1_row")
    c.op(LDY_I, 64, 0)
    c.label("sa1_pixel")
    c.op(TXA, AND_I, 0x3F, CLC, ADC_D, 0x56, EOR_D, 0x54, LSR, LSR)
    view = 0x600000 + SA1_PICTURE * 2             # the view's address of the bitmap's first pixel
    c.op(STA_LX, view & 0xFF, view >> 8 & 0xFF, view >> 16, INX, DEY)
    c.rel8(BNE, "sa1_pixel")
    c.op(INC_D, 0x54, LDA_D, 0x54, CMP_I, 64)
    c.rel8(BNE, "sa1_row")
    c.op(RTS)

    # One tile from 64 pixels written to BRF (type 2), into I-RAM $0600: pixel (x, y) = x + y + t.
    c.label("sa1_tile")
    set_reg(c, 0x2230, 0xA0)
    set_reg(c, 0x2231, 0x01)                      # CDMA: 4 bits
    c.op(LDX_I, 0x00, 0x06, STX_A, 0x35, 0x22)
    c.op(STZ_D, 0x58)
    c.label("sa1_tile_row")
    c.op(LDX_I, 0, 0)
    c.label("sa1_tile_pixel")
    c.op(LDA_D, 0x58, LSR, TXA, ADC_D, 0x58, CLC, ADC_D, 0x56, AND_I, 0x0F, PHA, LDA_D, 0x58, LSR, PLA)
    c.rel8(BCS, "sa1_tile_odd")                   # the rows go to BRF's two halves in turn
    c.op(STA_AX, 0x40, 0x22)
    c.rel8(BRA, "sa1_tile_next")
    c.label("sa1_tile_odd")
    c.op(STA_AX, 0x48, 0x22)
    c.label("sa1_tile_next")
    c.op(INX, CPX_I, 8, 0)
    c.rel8(BNE, "sa1_tile_pixel")
    c.op(INC_D, 0x58, LDA_D, 0x58, CMP_I, 8)
    c.rel8(BNE, "sa1_tile_row")
    c.op(RTS)


def snes_sa1():
    dma_bytes = bytes((i * 37 + 11) & 0xFF for i in range(64))
    bit_bytes = bytes((0xB5, 0x2E, 0x97, 0x4C, 0xD3, 0x68))
    c = Code(0x8000)
    c.label("reset")
    boot(c)
    for dp in range(0x30, 0x37):                  # the seven checks' sprites: red until each has passed
        c.op(LDA_I, SA1_BAD, STA_D, dp)
    c.op(STZ_D, 0x50, STZ_D, 0x60, STZ_D, 0x62)
    # (7) BW-RAM's write protection: with SBWE clear a write changes nothing, with it set it lands
    stz(c, 0x2226)
    c.op(LDA_L, 0x10, 0x00, 0x40, EOR_I, 0xFF, STA_D, 0x12, STA_L, 0x10, 0x00, 0x40, CMP_L, 0x10, 0x00, 0x40)
    c.rel8(BEQ, "prot_done")
    set_reg(c, 0x2226, 0x80)
    c.op(LDA_D, 0x12, STA_L, 0x10, 0x00, 0x40, CMP_L, 0x10, 0x00, 0x40)
    c.rel8(BNE, "prot_done")
    c.op(LDA_I, SA1_OK, STA_D, 0x36)
    c.label("prot_done")
    set_reg(c, 0x2226, 0x80)
    # the boot counter in the battery BW-RAM, and its eight sprites' colours
    c.op(LDA_L, 0x00, 0x00, 0x40, INC, STA_L, 0x00, 0x00, 0x40, STA_D, 0x10)
    for i in range(8):
        c.op(LDA_D, 0x10, AND_I, 0x80 >> i, BEQ, 4, LDA_I, SA1_OK, BRA, 2, LDA_I, SA1_BAD, STA_D, 0x38 + i)
    # the SA-1: its vectors, block 1 at $C0-$CF for check 2, then let go of its reset
    c.abs16(LDX_I, "sa1_reset")
    c.op(STX_A, 0x03, 0x22)
    c.abs16(LDX_I, "sa1_irq")
    c.op(STX_A, 0x07, 0x22)
    set_reg(c, 0x2220, 0x01)
    stz(c, 0x2200)
    c.op(LDX_I, 0, 0)
    c.label("init_wait")                          # until its start-up is over (I-RAM $49), or a long time
    c.op(LDA_A, 0x49, 0x30, CMP_I, 0xFF)
    c.rel8(BEQ, "init_done")
    c.op(DEX)
    c.rel8(BNE, "init_wait")
    c.label("init_done")
    # (2) the bank switch: both processors read block 1's marker at $C0:7F00; block 0's again afterwards
    c.op(LDA_L, 0x00, 0x7F, 0xC0, CMP_I, 0xB1)
    c.rel8(BNE, "bank_done")
    expect(c, 0x3048, 0xB1, "bank_done")
    stz(c, 0x2220)
    c.op(LDA_L, 0x00, 0x7F, 0xC0, CMP_I, 0xB0)
    c.rel8(BNE, "bank_done")
    c.op(LDA_I, SA1_OK, STA_D, 0x31)
    c.label("bank_done")
    stz(c, 0x2220)
    # (3)-(5) the SA-1's own verdicts
    for k in (3, 4, 5):
        c.op(LDA_A, 0x40 + k, 0x30, CMP_I, SA1_OK, BNE, 2, STA_D, 0x2F + k)
    # (1) a message with an IRQ to the SA-1, its answer with an IRQ back
    set_reg(c, 0x2201, 0x80)
    c.op(CLI)
    set_reg(c, 0x2200, 0x85)
    c.op(LDX_I, 0, 0)
    c.label("irq_wait")
    c.op(LDA_D, 0x50)
    c.rel8(BNE, "irq_got")
    c.op(DEX)
    c.rel8(BNE, "irq_wait")
    c.label("irq_got")
    c.op(SEI)
    stz(c, 0x2201)
    c.op(LDA_D, 0x50, CMP_I, 0x86, BNE, 4, LDA_I, SA1_OK, STA_D, 0x30)
    # (6) the timer: what 60 frames of line IRQs should count, less 2 (262 lines a frame, 312 on a PAL console)
    c.op(LDX_I, (60 * 262 - 2) & 0xFF, (60 * 262 - 2) >> 8)
    c.op(LDA_A, 0x3F, 0x21, AND_I, 0x10, BEQ, 3, LDX_I, (60 * 312 - 2) & 0xFF, (60 * 312 - 2) >> 8)
    c.op(STX_D, 0x26)
    # the picture: mode 1, BG1's 64 picture tiles and the type-2 tile; the sprites' tile
    stz(c, 0x2121)
    dma(c, 0, 0x00, 0x22, "palette", 32)
    for index, colour in ((129, bgr(4, 28, 6)), (145, bgr(30, 4, 4))):
        set_reg(c, 0x2121, index)
        set_reg(c, 0x2122, colour[0])
        set_reg(c, 0x2122, colour[1])
    set_reg(c, 0x2115, 0x80)
    c.op(LDX_I, 0x00, 0x70, STX_A, 0x16, 0x21)
    dma(c, 0, 0x01, 0x18, "map", 2048)
    c.op(LDX_I, 0x00, 0x40, STX_A, 0x16, 0x21)    # the sprites' tile at word $4000: colour 1
    c.op(LDY_I, 8, 0)
    c.label("obj_tile")
    set_reg(c, 0x2118, 0xFF)
    stz(c, 0x2119)
    c.op(DEY)
    c.rel8(BNE, "obj_tile")
    c.op(LDY_I, 8, 0)
    c.label("obj_tile2")
    stz(c, 0x2118)
    stz(c, 0x2119)
    c.op(DEY)
    c.rel8(BNE, "obj_tile2")
    set_reg(c, 0x2101, 0x02)
    set_reg(c, 0x2105, 0x01)
    set_reg(c, 0x2107, 0x70)
    stz(c, 0x210B)
    set_reg(c, 0x212C, 0x11)
    stz(c, 0x2102)
    stz(c, 0x2103)
    c.op(LDY_I, 128, 0)                           # every sprite below the picture
    c.label("oam_all")
    stz(c, 0x2104)
    set_reg(c, 0x2104, 240)
    stz(c, 0x2104)
    stz(c, 0x2104)
    c.op(DEY)
    c.rel8(BNE, "oam_all")
    c.op(LDY_I, 32, 0)
    c.label("oam_high")
    stz(c, 0x2104)
    c.op(DEY)
    c.rel8(BNE, "oam_high")
    set_reg(c, 0x4200, 0x01)                      # the joypad is read every frame
    set_reg(c, 0x2100, 0x0F)
    set_reg(c, 0x2200, 0x81)                      # the first picture, please

    c.label("frame")
    c.label("vblank")
    c.op(LDA_A, 0x12, 0x42)
    c.rel8(BPL, "vblank")
    stz(c, 0x2102)                                # the 15 sprites: seven checks, eight bits of the counter
    stz(c, 0x2103)
    for i in range(15):
        set_reg(c, 0x2104, 16 + 16 * (i if i < 7 else i - 7))
        set_reg(c, 0x2104, 16 if i < 7 else 40)
        stz(c, 0x2104)
        c.op(LDA_D, 0x30 + i if i < 7 else 0x31 + i)
        sta(c, 0x2104)
    c.op(LDA_D, 0x60)                             # the busy scene: the picture stays
    c.op(BEQ, 3)
    c.rel16(BRL, "frame_end")
    expect(c, 0x2300, 0x01, "no_picture")         # SFR: the SA-1's message "ready"
    c.op(LDX_I, 0x00, 0x04, STX_A, 0x16, 0x21)    # tile 64: the type-2 tile, from I-RAM $0600
    dma_from(c, 0x18, 0x3600, 0x00, 32)
    set_reg(c, 0x2231, 0x0D)                      # CDMA: 4 bits, 8 characters a line
    c.op(LDX_I, SA1_PICTURE & 0xFF, SA1_PICTURE >> 8, STX_A, 0x32, 0x22)
    stz(c, 0x2234)
    c.op(LDX_I, 0x00, 0x07, STX_A, 0x35, 0x22)    # DDA: the buffer in I-RAM; the SA-1 answers "ready" (SFR bit 5)
    c.op(LDY_I, 0x00, 0x02)
    c.label("conv_wait")
    c.op(LDA_A, 0x00, 0x23, AND_I, 0x20)
    c.rel8(BNE, "conv_go")
    c.op(DEY)
    c.rel8(BNE, "conv_wait")
    c.rel8(BRA, "conv_end")
    c.label("conv_go")
    set_reg(c, 0x2202, 0x20)                      # SIC
    c.op(LDX_I, 0, 0, STX_A, 0x16, 0x21)
    dma_from(c, 0x18, SA1_PICTURE, 0x40, 2048)    # BW-RAM read as tiles
    c.label("conv_end")
    set_reg(c, 0x2231, 0x80)                      # CDMA: the conversion is over
    set_reg(c, 0x2200, 0x81)                      # the next picture, please
    c.label("no_picture")
    # (6) the timer's count now, at frame 0 and at frame 60
    c.op(LDA_D, 0x62, CMP_I, 61)
    c.rel8(BCS, "timer_done")
    c.label("timer_read")                         # the SA-1 may count between the two bytes: read until steady
    c.op(LDA_A, 0x53, 0x30, STA_D, 0x25, LDA_A, 0x52, 0x30, STA_D, 0x24, LDA_A, 0x53, 0x30, CMP_D, 0x25)
    c.rel8(BNE, "timer_read")
    c.op(LDA_D, 0x62)
    c.rel8(BNE, "timer_later")
    c.op(0xA6, 0x24, STX_D, 0x22)                 # LDX $24; STX $22: frame 0, the count to start from
    c.label("timer_later")
    c.op(LDA_D, 0x62, CMP_I, 60)
    c.rel8(BNE, "timer_count")
    c.op(REP, 0x20, LDA_D, 0x24, SEC, 0xE5, 0x22, SEC, 0xE5, 0x26, CMP_I, 5, 0, SEP, 0x20)  # SBC $22; SBC $26
    c.rel8(BCS, "timer_count")
    c.op(LDA_I, SA1_OK, STA_D, 0x35)
    c.label("timer_count")
    c.op(INC_D, 0x62)
    c.label("timer_done")
    c.op(LDA_A, 0x18, 0x42)                       # A held: tell the SA-1 to draw for ever
    c.rel8(BPL, "frame_end")
    set_reg(c, 0x2200, 0x8F)
    c.op(LDA_I, 1, STA_D, 0x60)
    c.label("frame_end")
    c.op(LDA_A, 0x12, 0x42)
    c.rel8(BMI, "frame_end")
    c.rel16(BRL, "frame")

    c.label("cpu_irq")                            # the SA-1's IRQ: SFR into $50
    c.op(PHA, LDA_A, 0x00, 0x23, STA_D, 0x50)
    set_reg(c, 0x2202, 0x80)
    c.op(PLA, RTI)

    sa1_program(c, dma_bytes, bit_bytes)
    c.label("dma_bytes")
    c.data += dma_bytes
    c.label("bit_bytes")
    c.data += bit_bytes
    c.label("palette")
    c.data += bgr(2, 2, 8)
    for i in range(1, 16):
        c.data += bgr(i * 2, 31 - i * 2, 8 + i)
    c.label("map")                                # the picture's 8 x 8 tiles in the middle, the type-2 tile beside it
    for row in range(32):
        for col in range(32):
            tile = 65                             # an empty tile
            if 8 <= row < 16 and 4 <= col < 12:
                tile = (row - 8) * 8 + col - 4
            elif 8 <= row < 10 and 14 <= col < 16:
                tile = 64
            c.data += tile.to_bytes(2, "little")
    code = c.done()
    assert len(code) < 0x7F00, len(code)
    rom = bytearray(0x200000)
    rom[0:len(code)] = code
    rom[0x7F00] = 0xB0                            # each 1 MiB block's marker, read at $Cx:7F00
    rom[0x107F00] = 0xB1
    header(rom, 0x7FC0, "DREAMBOY SNES SA1", 0x23, 0x35, 0x05,
           {RESET_EMU: c.labels["reset"], 0x0E: c.labels["cpu_irq"]})
    return bytes(rom)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, data in (("snes_demo.sfc", snes_demo()), ("snes_hirom.sfc", snes_hirom()),
                       ("snes_hires.sfc", snes_hires()), ("snes_dsp1.sfc", snes_dsp1()),
                       ("snes_superfx.sfc", snes_superfx()), ("snes_sa1.sfc", snes_sa1())):
        (OUT / name).write_bytes(data)
        print(f"wrote {OUT / name} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
