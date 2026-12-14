#!/usr/bin/env python3
"""Build our own Master System and Game Gear test ROMs from bytes, into tests/own_roms/:

- sms_demo.sms (64 KiB, the Sega mapper): mode 4; a still bar on the top 32 lines and stripes below it that scroll one
  pixel a frame (the split comes from a line interrupt at line 31 writing register 8); one sprite moving right; a
  tone that changes every second over a periodic-noise tick every quarter second; banks 1-3 paged into slot 2 in
  turn, each bank's colour byte shown as a block in the top right corner (a wrong bank gives a wrong colour); the
  cartridge RAM on, a seconds counter at $8000 (the save) shown as a block's colour; the region read through
  $3F / $DD shown as a block (overseas green, Japan red).
- sms_codemasters.sms / sms_korean.sms (64 KiB each; the Codemasters header / a $A000 write first): page banks 1-3
  through their mapper's registers and compare the bank-number bytes; the Codemasters one also writes its RAM at
  $A000 and reads it back. A green screen when everything matched, red with one block per failing step's number.
- gg_demo.gg (32 KiB): a 12-bit grey ramp across the window; a tone on the left, then the right, then both (one
  second each, through $06); port $00's region and Start bits as two blocks (region overseas: green; Start up: green).

Each ROM ends with a TMR SEGA header (region 4, or 7 for the Game Gear). Written as Z80 machine code with labels (no
assembler needed). Re-run after editing and commit the regenerated files.
"""
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "tests/own_roms"
NTSC_CPU_HZ = 3579545

# The tone's four notes (C4 E4 G4 C5) as PSG periods: f = CPU / (32 * period).
NOTES = [round(NTSC_CPU_HZ / (32 * f)) for f in (261.63, 329.63, 392.00, 523.25)]
GG_NOTE = round(NTSC_CPU_HZ / (32 * 440.0))  # A4


class Code:
    """Z80 machine code at an address, with labels for jumps, calls and tables."""

    def __init__(self, origin):
        self.origin, self.data, self.labels, self.fixups = origin, bytearray(), {}, []

    def label(self, name):
        assert name not in self.labels, name
        self.labels[name] = self.origin + len(self.data)

    def here(self):
        return self.origin + len(self.data)

    def op(self, *values):
        self.data += bytes(v & 0xFF for v in values)

    def abs(self, opcode, target):  # an opcode (one or two bytes) with a label's 16-bit address
        self.op(*opcode) if isinstance(opcode, tuple) else self.op(opcode)
        self.data += bytes(2)
        self.fixups.append(("abs", len(self.data) - 2, target))

    def rel(self, opcode, target):  # JR / JR cc / DJNZ
        self.op(opcode, 0)
        self.fixups.append(("rel", len(self.data) - 1, target))

    def pad_to(self, addr):
        assert self.here() <= addr, hex(self.here())
        self.data += bytes(addr - self.here())

    def done(self):
        for kind, at, target in self.fixups:
            addr = self.labels[target]
            if kind == "abs":
                self.data[at:at + 2] = addr.to_bytes(2, "little")
            else:
                offset = addr - (self.origin + at + 1)
                assert -128 <= offset <= 127, target
                self.data[at] = offset & 0xFF
        return bytes(self.data)


# Opcodes used below ("The Undocumented Z80 Documented" opcode tables).
DI, EI, HALT, NOP, RET, RETI, RETN, IM1 = 0xF3, 0xFB, 0x76, 0x00, 0xC9, (0xED, 0x4D), (0xED, 0x45), (0xED, 0x56)
LD_SP, LD_HL, LD_DE, LD_BC = 0x31, 0x21, 0x11, 0x01
LD_A, LD_B, LD_C, LD_D, LD_E = 0x3E, 0x06, 0x0E, 0x16, 0x1E
LD_A_MEM, LD_MEM_A, LD_A_HL, LD_HL_A, LD_HL_N = 0x3A, 0x32, 0x7E, 0x77, 0x36
LD_B_A, LD_C_A, LD_A_B, LD_A_C, LD_E_A, LD_A_E = 0x47, 0x4F, 0x78, 0x79, 0x5F, 0x7B
INC_HL, INC_A, DEC_A, INC_B, DEC_B, INC_E, DEC_E, INC_MEM_HL = 0x23, 0x3C, 0x3D, 0x04, 0x05, 0x1C, 0x1D, 0x34
OUT_N, IN_N, OTIR = 0xD3, 0xDB, (0xED, 0xB3)
JP, JP_Z, JP_NZ, JR, JR_Z, JR_NZ, JR_C, JR_NC, DJNZ, CALL = 0xC3, 0xCA, 0xC2, 0x18, 0x28, 0x20, 0x38, 0x30, 0x10, 0xCD
CP_N, AND_N, OR_N, XOR_A, ADD_N, SUB_N, CP_HL = 0xFE, 0xE6, 0xF6, 0xAF, 0xC6, 0xD6, 0xBE
PUSH_AF, POP_AF, PUSH_HL, POP_HL, PUSH_BC, POP_BC = 0xF5, 0xF1, 0xE5, 0xE1, 0xC5, 0xC1
RLCA, RRCA = 0x07, 0x0F

VDP_DATA, VDP_CTRL, PSG = 0xBE, 0xBF, 0x7F
# RAM ($C000-$DFFF): the variables.
FRAMES, SECONDS_SEEN, VBL, SCROLL, SPRITE_X, BANK, STEP_FAIL, TICK = 0xC000, 0xC001, 0xC002, 0xC003, 0xC004, 0xC005, \
    0xC006, 0xC007


def mem(c, opcode, addr):
    c.op(opcode, addr & 0xFF, addr >> 8)


def vdp_reg(c, reg, value):
    c.op(LD_A, value, OUT_N, VDP_CTRL, LD_A, 0x80 | reg, OUT_N, VDP_CTRL)


def vdp_addr(c, addr, code):
    """The control port: the address and the code (1 VRAM write, 3 CRAM write)."""
    c.op(LD_A, addr & 0xFF, OUT_N, VDP_CTRL, LD_A, (addr >> 8) | code << 6, OUT_N, VDP_CTRL)


def copy_out(c, table, count):
    """count (1-256) bytes from a label's table to the VDP's data port."""
    c.abs(LD_HL, table)
    c.op(LD_B, count & 0xFF, LD_C, VDP_DATA, *OTIR)


def tile(rows):
    """A mode 4 tile from eight rows of eight hex digits (the colour), left pixel first."""
    out = bytearray()
    for r in rows:
        planes = [0, 0, 0, 0]
        for ch in r:
            v = int(ch, 16)
            for p in range(4):
                planes[p] = planes[p] << 1 | (v >> p & 1)
        out += bytes(planes)
    return bytes(out)


def solid(colour):
    return tile([f"{colour:x}" * 8] * 8)


def header(rom, region):
    """TMR SEGA at $7FF0: the checksum left 0, region nibble and size nibble (32 KiB: $C, 64 KiB: $E)."""
    size = {0x8000: 0xC, 0x10000: 0xE}[len(rom)]
    rom[0x7FF0:0x7FF8] = b"TMR SEGA"
    rom[0x7FFF] = region << 4 | size


def start(c, handler="irq"):
    """$0000: interrupts off, mode 1, the stack; $0038 the interrupt, $0066 the Pause button's NMI."""
    c.op(DI, *IM1)
    c.op(LD_SP, 0xF0, 0xDF)
    c.abs(JP, "main")
    c.pad_to(0x38)
    c.abs(JP, handler)
    c.pad_to(0x66)
    c.op(*RETN)
    c.pad_to(0x80)


def vdp_init(c, regs):
    for r, v in enumerate(regs):
        vdp_reg(c, r, v)


def sms_demo():
    c = Code(0x0000)
    start(c)
    c.label("main")
    # mode 4, the line interrupt; the display off while loading; names $3800, sprites $3F00 with patterns from $0000
    vdp_init(c, [0x14, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFB, 0x00, 0x00, 0x00, 31])
    vdp_addr(c, 0x0000, 1)
    copy_out(c, "tiles", 7 * 32)
    vdp_addr(c, 0x3800, 1)                   # the bar: 4 rows of tile 1; the corner blocks in row 0
    c.op(LD_B, 4 * 32)
    c.label("bar")
    c.op(LD_A, 1, OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    c.rel(DJNZ, "bar")
    c.op(LD_E, 24)                           # 24 rows of stripes (tile 2), then 4 hidden rows
    c.label("rows")
    c.op(LD_B, 32)
    c.label("cols")
    c.op(LD_A, 2, OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    c.rel(DJNZ, "cols")
    c.op(DEC_E)
    c.rel(JR_NZ, "rows")
    vdp_addr(c, 0x3800 + 29 * 2, 1)          # row 0, columns 29-31: the counter, the region, the bank's colour
    c.op(LD_A, 6, OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    c.op(LD_A, 5, OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    c.op(LD_A, 4, OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    vdp_addr(c, 0x3F00, 1)                   # sprite 0 at line 101, then the end of the list
    c.op(LD_A, 100, OUT_N, VDP_DATA, LD_A, 0xD0, OUT_N, VDP_DATA)
    vdp_addr(c, 0x0000, 3)                   # the colours
    copy_out(c, "colours", 32)
    # the region: TH lines as outputs, high; an overseas console reads them back high on $DD, a Japanese one low
    c.op(LD_A, 0xF5, OUT_N, 0x3F, IN_N, 0xDD, AND_N, 0xC0)
    c.op(LD_A, 0x0C)
    c.rel(JR_NZ, "overseas")
    c.op(LD_A, 0x03)
    c.label("overseas")
    c.op(LD_B_A)
    c.op(LD_A, 0xFF, OUT_N, 0x3F)
    vdp_addr(c, 0x0005, 3)
    c.op(LD_A_B, OUT_N, VDP_DATA)
    # the cartridge RAM: on at $8000 for the counter
    c.op(LD_A, 0x08)
    mem(c, LD_MEM_A, 0xFFFC)
    # sound: tone 0 at volume 2, the noise periodic at rate 2, off until its tick
    c.op(LD_A, 0x92, OUT_N, PSG, LD_A, 0xE2, OUT_N, PSG, LD_A, 0xFF, OUT_N, PSG)
    c.abs(CALL, "note")
    c.op(XOR_A)
    for v in (FRAMES, SCROLL, SPRITE_X, VBL, TICK):
        mem(c, LD_MEM_A, v)
    c.op(LD_A, 1)
    mem(c, LD_MEM_A, BANK)
    vdp_reg(c, 1, 0x60)                      # the display on, the frame interrupt on
    c.op(EI)

    c.label("loop")
    c.op(HALT)
    mem(c, LD_A_MEM, VBL)
    c.op(0xB7)                               # OR A
    c.rel(JR_Z, "loop")
    c.op(XOR_A)
    mem(c, LD_MEM_A, VBL)
    mem(c, LD_A_MEM, SPRITE_X)               # the sprite moves right
    c.op(INC_A)
    mem(c, LD_MEM_A, SPRITE_X)
    c.op(LD_B_A)
    vdp_addr(c, 0x3F80, 1)
    c.op(LD_A_B, OUT_N, VDP_DATA, LD_A, 3, OUT_N, VDP_DATA)
    mem(c, LD_A_MEM, SCROLL)                 # the stripes scroll
    c.op(INC_A)
    mem(c, LD_MEM_A, SCROLL)
    mem(c, LD_A_MEM, TICK)                   # the noise tick: on for 3 frames of every 15
    c.op(INC_A, CP_N, 15)
    c.rel(JR_C, "tick_keep")
    c.op(XOR_A)
    c.label("tick_keep")
    mem(c, LD_MEM_A, TICK)
    c.op(CP_N, 3, LD_A, 0xF4)
    c.rel(JR_C, "tick_on")
    c.op(LD_A, 0xFF)
    c.label("tick_on")
    c.op(OUT_N, PSG)
    mem(c, LD_A_MEM, FRAMES)                 # a second?
    c.op(INC_A)
    mem(c, LD_MEM_A, FRAMES)
    c.op(CP_N, 60)
    c.rel(JR_NZ, "loop")
    c.op(XOR_A)
    mem(c, LD_MEM_A, FRAMES)
    c.op(LD_A, 0x08)                         # the counter in the cartridge RAM
    mem(c, LD_MEM_A, 0xFFFC)
    mem(c, LD_A_MEM, 0x8000)
    c.op(INC_A)
    mem(c, LD_MEM_A, 0x8000)
    c.op(LD_B_A)
    vdp_addr(c, 0x0006, 3)                   # shown as colour 6
    c.op(LD_A_B, AND_N, 0x3F, OUT_N, VDP_DATA)
    c.abs(CALL, "note")
    c.op(XOR_A)                              # the RAM off: the next bank into slot 2
    mem(c, LD_MEM_A, 0xFFFC)
    mem(c, LD_A_MEM, BANK)
    mem(c, LD_MEM_A, 0xFFFF)
    c.op(INC_A, CP_N, 4)
    c.rel(JR_C, "bank_keep")
    c.op(LD_A, 1)
    c.label("bank_keep")
    mem(c, LD_MEM_A, BANK)
    mem(c, LD_A_MEM, 0xA000)                 # the bank's colour byte, shown as colour 4
    c.op(LD_B_A)
    vdp_addr(c, 0x0004, 3)
    c.op(LD_A_B, OUT_N, VDP_DATA)
    c.op(LD_A, 0x08)
    mem(c, LD_MEM_A, 0xFFFC)
    c.abs(JP, "loop")

    c.label("note")                          # the tone for this second: NOTES[counter & 3], two bytes each
    mem(c, LD_A_MEM, 0x8000)
    c.op(AND_N, 3, RLCA)
    c.abs(LD_HL, "notes")
    c.op(0x85, 0x6F, 0x7C, 0xCE, 0x00, 0x67)  # ADD A,L; LD L,A; LD A,H; ADC A,0; LD H,A
    c.op(LD_A_HL, OR_N, 0x80, OUT_N, PSG)    # the latch byte: tone 0, the period's low 4 bits
    c.op(INC_HL, LD_A_HL, OUT_N, PSG, RET)   # the data byte: its high 6 bits

    c.label("irq")                           # the frame interrupt sets VBL; the line interrupt the scroll
    c.op(PUSH_AF, IN_N, VDP_CTRL, AND_N, 0x80)
    c.rel(JR_Z, "line")
    c.op(XOR_A, OUT_N, VDP_CTRL, LD_A, 0x88, OUT_N, VDP_CTRL)  # the bar does not scroll
    c.op(LD_A, 1)
    mem(c, LD_MEM_A, VBL)
    c.op(POP_AF, EI, *RETI)
    c.label("line")
    mem(c, LD_A_MEM, SCROLL)
    c.op(OUT_N, VDP_CTRL, LD_A, 0x88, OUT_N, VDP_CTRL)
    c.op(POP_AF, EI, *RETI)

    c.label("notes")
    for n in NOTES:
        c.op(n & 0x0F, n >> 4)
    c.label("colours")  # background: black, white bar, the stripes' two blues, then the blocks; sprites: orange
    c.op(0x00, 0x3F, 0x10, 0x34, 0x00, 0x00, 0x00, 0x00, 0, 0, 0, 0, 0, 0, 0, 0)
    c.op(0x00, 0x0B, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    c.label("tiles")
    c.data += bytes(32)                                     # 0: clear
    c.data += solid(1)                                      # 1: the bar
    c.data += tile(["22223333"] * 8)                        # 2: the stripes
    c.data += tile(["01111110"] + ["11111111"] * 6 + ["01111110"])  # 3: the sprite (sprite colour 1)
    c.data += solid(4) + solid(5) + solid(6)                # 4-6: the bank, region and counter blocks
    rom = bytearray(c.done()) + bytearray(0x10000 - len(c.data))
    for bank, colour in ((1, 0x30), (2, 0x0F), (3, 0x33)):  # each bank's colour byte at its $2000 (slot 2: $A000)
        rom[bank * 0x4000 + 0x2000] = colour
    header(rom, 4)
    return bytes(rom)


def checker(kind):
    """sms_codemasters.sms / sms_korean.sms: banks 1-3 through the mapper, compared with their bank-number bytes."""
    c = Code(0x0000)
    start(c)
    c.label("main")
    if kind == "korean":
        c.op(XOR_A)                          # the first write: $A000, which picks the Korean mapper
        mem(c, LD_MEM_A, 0xA000)
    c.op(XOR_A)
    mem(c, LD_MEM_A, STEP_FAIL)
    step = 0
    for bank in (1, 2, 3):                   # slot 2: the bank's number byte at its $2000 (= $A000)
        step += 1
        c.op(LD_A, bank)
        mem(c, LD_MEM_A, 0x8000 if kind == "codemasters" else 0xA000)
        mem(c, LD_A_MEM, 0xA000)
        c.op(CP_N, bank)
        c.abs(CALL, f"check{step}")
    if kind == "codemasters":
        for bank in (2, 3):                  # slot 1 through $4000: the byte at $6000
            step += 1
            c.op(LD_A, bank)
            mem(c, LD_MEM_A, 0x4000)
            mem(c, LD_A_MEM, 0x6000)
            c.op(CP_N, bank)
            c.abs(CALL, f"check{step}")
        step += 1                            # its RAM at $A000: written and read back
        c.op(LD_A, 0x80 | 1)
        mem(c, LD_MEM_A, 0x4000)
        c.op(LD_A, 0x5A)
        mem(c, LD_MEM_A, 0xA000)
        c.op(XOR_A)
        mem(c, LD_A_MEM, 0xA000)
        c.op(CP_N, 0x5A)
        c.abs(CALL, f"check{step}")
        step += 1                            # and off again: slot 2's bank (3) shows through
        c.op(LD_A, 1)
        mem(c, LD_MEM_A, 0x4000)
        mem(c, LD_A_MEM, 0xA000)
        c.op(CP_N, 3)
        c.abs(CALL, f"check{step}")
    # the result: green, or red with one block per failed step's number (the first failing step)
    vdp_init(c, [0x04, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFB, 0x00, 0x00, 0x00, 0xFF])
    vdp_addr(c, 0x0020, 1)
    copy_out(c, "block", 32)
    vdp_addr(c, 0x3F00, 1)
    c.op(LD_A, 0xD0, OUT_N, VDP_DATA)
    mem(c, LD_A_MEM, STEP_FAIL)
    c.op(0xB7)                               # OR A
    c.rel(JR_NZ, "failed")
    vdp_addr(c, 0x0000, 3)
    c.op(LD_A, 0x0C, OUT_N, VDP_DATA)
    vdp_addr(c, 0x0010, 3)
    c.op(LD_A, 0x0C, OUT_N, VDP_DATA)
    c.abs(JP, "show")
    c.label("failed")
    c.op(LD_B_A)
    vdp_addr(c, 0x3800, 1)
    c.label("blocks")
    c.op(LD_A, 1, OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    c.rel(DJNZ, "blocks")
    vdp_addr(c, 0x0000, 3)
    c.op(LD_A, 0x03, OUT_N, VDP_DATA, LD_A, 0x3F, OUT_N, VDP_DATA)
    vdp_addr(c, 0x0010, 3)
    c.op(LD_A, 0x03, OUT_N, VDP_DATA)
    c.label("show")
    vdp_reg(c, 1, 0x40)
    c.label("forever")
    c.rel(JR, "forever")
    for s in range(1, step + 1):             # check<s>: Z set when the compare matched, else note the first failure
        c.label(f"check{s}")
        c.rel(JR_Z, f"ok{s}")
        mem(c, LD_A_MEM, STEP_FAIL)
        c.op(0xB7)
        c.rel(JR_NZ, f"ok{s}")
        c.op(LD_A, s)
        mem(c, LD_MEM_A, STEP_FAIL)
        c.label(f"ok{s}")
        c.op(RET)
    c.label("irq")
    c.op(EI, *RETI)
    c.label("block")
    c.data += solid(1)
    rom = bytearray(c.done()) + bytearray(0x10000 - len(c.data))
    for bank in range(4):
        rom[bank * 0x4000 + 0x2000] = bank
    if kind == "codemasters":                # the Codemasters header: a checksum and $10000 minus it at $7FE6
        rom[0x7FE6:0x7FE8] = (0x1234).to_bytes(2, "little")
        rom[0x7FE8:0x7FEA] = (0x10000 - 0x1234).to_bytes(2, "little")
    header(rom, 4)
    return bytes(rom)


def gg_demo():
    c = Code(0x0000)
    start(c)
    c.label("main")
    vdp_init(c, [0x04, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFB, 0x00, 0x00, 0x00, 0xFF])
    vdp_addr(c, 0x0000, 1)                   # tiles 0-15: solid colours 0-15
    copy_out(c, "tiles", 0)                  # (B = 0: 256 bytes, tiles 0-7) ...
    copy_out(c, "tiles_hi", 0)               # ... tiles 8-15
    vdp_addr(c, 0x3800, 1)                   # every row the same: the window's 20 columns, colours 0-15 left to right
    c.op(LD_E, 28)
    c.label("rows")
    copy_out(c, "row", 64)
    c.op(DEC_E)
    c.rel(JR_NZ, "rows")
    vdp_addr(c, 0x3800 + 4 * 64 + 6 * 2, 1)  # row 4, the window's left: Start (colour 17), the region (colour 18)
    c.op(LD_A, 1, OUT_N, VDP_DATA, LD_A, 0x08, OUT_N, VDP_DATA)
    c.op(LD_A, 2, OUT_N, VDP_DATA, LD_A, 0x08, OUT_N, VDP_DATA)
    vdp_addr(c, 0x0000, 3)                   # the colours: 12-bit greys 0-15, two bytes each (----BBBB GGGGRRRR)
    c.op(LD_B, 16, LD_E, 0)
    c.label("greys")
    c.op(LD_A_E, RLCA, RLCA, RLCA, RLCA, 0xB3, OUT_N, VDP_DATA)  # OR E
    c.op(LD_A_E, OUT_N, VDP_DATA, INC_E)
    c.rel(DJNZ, "greys")
    c.op(LD_A, 0x92, OUT_N, PSG)             # the tone at volume 2
    c.op(LD_A, 0x80 | (GG_NOTE & 0x0F), OUT_N, PSG, LD_A, GG_NOTE >> 4, OUT_N, PSG)
    c.op(LD_A, 0x10, OUT_N, 0x06)            # left only
    c.op(XOR_A)
    mem(c, LD_MEM_A, FRAMES)
    mem(c, LD_MEM_A, SECONDS_SEEN)
    vdp_reg(c, 1, 0x60)
    c.op(EI)
    c.label("loop")
    c.op(HALT)
    c.op(IN_N, 0x00, LD_B_A)                 # port $00: Start (bit 7, 0 = pressed) and the region (bit 6)
    vdp_addr(c, 0x0022, 3)                   # colours 17 and 18: green when up / overseas, red when down / Japan
    c.op(LD_A_B, AND_N, 0x80, LD_A, 0x0F)
    c.rel(JR_Z, "start_down")
    c.op(LD_A, 0xF0)
    c.label("start_down")
    c.op(OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    c.op(LD_A_B, AND_N, 0x40, LD_A, 0x0F)
    c.rel(JR_Z, "japan")
    c.op(LD_A, 0xF0)
    c.label("japan")
    c.op(OUT_N, VDP_DATA, XOR_A, OUT_N, VDP_DATA)
    mem(c, LD_A_MEM, FRAMES)
    c.op(INC_A)
    mem(c, LD_MEM_A, FRAMES)
    c.op(CP_N, 60)
    c.rel(JR_NZ, "loop")
    c.op(XOR_A)
    mem(c, LD_MEM_A, FRAMES)
    mem(c, LD_A_MEM, SECONDS_SEEN)           # left, right, both, then round again
    c.op(INC_A, CP_N, 3)
    c.rel(JR_C, "pan_keep")
    c.op(XOR_A)
    c.label("pan_keep")
    mem(c, LD_MEM_A, SECONDS_SEEN)
    c.abs(LD_HL, "pans")
    c.op(0x85, 0x6F, 0x7C, 0xCE, 0x00, 0x67)  # ADD A,L; LD L,A; LD A,H; ADC A,0; LD H,A
    c.op(LD_A_HL, OUT_N, 0x06)
    c.abs(JP, "loop")
    c.label("irq")
    c.op(PUSH_AF, IN_N, VDP_CTRL, POP_AF, EI, *RETI)
    c.label("pans")
    c.op(0x10, 0x01, 0x11)
    c.label("row")                           # 32 names: columns 6-25 (the window) colours 0-15, then 15
    for col in range(32):
        c.op(max(0, min(15, (col - 6) * 16 // 20)), 0)
    c.label("tiles")
    for k in range(8):
        c.data += solid(k)
    c.label("tiles_hi")
    for k in range(8, 16):
        c.data += solid(k)
    rom = bytearray(c.done()) + bytearray(0x8000 - len(c.data))
    header(rom, 7)
    return bytes(rom)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, data in (("sms_demo.sms", sms_demo()), ("sms_codemasters.sms", checker("codemasters")),
                       ("sms_korean.sms", checker("korean")), ("gg_demo.gg", gg_demo())):
        (OUT / name).write_bytes(data)
        print(f"wrote {OUT / name} ({len(data)} bytes)")


if __name__ == "__main__":
    main()
