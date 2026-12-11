#!/usr/bin/env python3
"""Writes core_nes/src/palette.c: the NES picture chip's 64 colours x 8 emphasis combinations as BGR555.

Our own palette, computed from the NTSC video signal the 2C02 sends, as the NESdev wiki documents it:
- "NTSC video" (https://www.nesdev.org/wiki/NTSC_video): the signal levels, the square wave of each colour, the
  colour burst's phase, the emphasis rules and the decoder's carrier reference.
- "PPU palettes" (https://www.nesdev.org/wiki/PPU_palettes): the colour index and the emphasis bits.

Each colour is a square wave between a low and a high level, 12 samples to one colour cycle. Its average is the
brightness Y; multiplied by the colour carrier's cosine and sine it gives U and V (the decoder locks to the colour
burst, which has colour 8's phase). U and V are turned 33 degrees into I and Q, and the FCC YIQ matrix gives RGB,
clipped to 0..1 (no gamma) and rounded to 5 bits.

    python tools/gen_nes_palette.py           # writes core_nes/src/palette.c
    python tools/gen_nes_palette.py --check   # exits 1 when palette.c is not what this script writes
"""
import math
import pathlib
import sys

OUT = pathlib.Path(__file__).resolve().parent.parent / "core_nes" / "src" / "palette.c"

# "NTSC video", the sample code's terminated voltage levels (volts) for the four luma rows ($0x .. $3x):
LOW = (0.228, 0.312, 0.552, 0.880)       # the low level ($0D, $1D, $2D, $3D)
HIGH = (0.616, 0.840, 1.100, 1.100)      # the high level ($00, $10, $20, $30)
LOW_EM = (0.192, 0.256, 0.448, 0.712)    # the same while an emphasis bit attenuates the signal
HIGH_EM = (0.500, 0.676, 0.896, 0.896)
# "NTSC video": black is $0F's level (the 2C02 has no 7.5 IRE setup), white is $20's.
BLACK = 0.312
WHITE = 1.100
# "NTSC video", "Color Tint Bits": the phase each emphasis bit attenuates ($2001 bit 5, 6, 7 on NTSC).
EMPHASIS_PHASE = (0xC, 0x4, 0x8)
# "NTSC video", the sample decoder: the carrier reference is off by 90 degrees (+3 samples) and by another 15 (-0.5),
# which puts colour 8, the colour burst's phase, on -U; x2 corrects the saturation (the mean of sin^2 is 1/2).
CARRIER_OFFSET = 3 - 0.5
SATURATION = 2.0
# The FCC YIQ axes: I and Q are U and V turned by 33 degrees; then R, G, B from Y, I, Q.
IQ_ANGLE = math.radians(33)
FCC = ((1.0, 0.956, 0.621), (1.0, -0.272, -0.647), (1.0, -1.106, 1.703))


def in_phase(color, p):
    """"NTSC video": a colour's wave is high during 6 of the 12 samples."""
    return (color + p) % 12 < 6


def signal(index, p):
    """The voltage at sample p (0-11) of palette index 'eeellcccc' (the sample code's NTSCsignal)."""
    color, level, emphasis = index & 0x0F, index >> 4 & 3, index >> 6 & 7
    if color > 13:
        level = 1  # "$xE/$xF output the same voltage as $1D"
    attenuated = color < 14 and any(emphasis >> b & 1 and in_phase(EMPHASIS_PHASE[b], p) for b in range(3))
    low = (LOW_EM if attenuated else LOW)[level]
    high = (HIGH_EM if attenuated else HIGH)[level]
    if color == 0:
        low = high  # colour 0: only the high level
    if color > 12:
        high = low  # colours 13-15: only the low level
    return high if in_phase(color, p) else low


def rgb(index):
    y = u = v = 0.0
    for p in range(12):
        level = (signal(index, p) - BLACK) / (WHITE - BLACK) / 12
        angle = math.pi * (p + CARRIER_OFFSET) / 6
        y += level
        u += level * math.sin(angle) * SATURATION
        v += level * math.cos(angle) * SATURATION
    i = -u * math.sin(IQ_ANGLE) + v * math.cos(IQ_ANGLE)
    q = u * math.cos(IQ_ANGLE) + v * math.sin(IQ_ANGLE)
    return tuple(min(max(row[0] * y + row[1] * i + row[2] * q, 0.0), 1.0) for row in FCC)


def bgr555(index):
    r, g, b = (round(c * 31) for c in rgb(index))
    return b << 10 | g << 5 | r


def source():
    lines = [
        "/* Written by tools/gen_nes_palette.py from the NTSC video signal (NESdev wiki: \"NTSC video\", \"PPU palettes\").",
        " * Do not edit: change the script and run it again (CTest nes_palette_table checks this file matches).",
        " * Index: the emphasis bits ($2001 bits 5-7) << 6 | the colour (0-63). BGR555. */",
        '#include "nes_internal.h"',
        "",
        "const uint16_t nes_palette[512] = {",
    ]
    for row in range(0, 512, 8):
        lines.append("    " + ", ".join(f"0x{bgr555(i):04X}" for i in range(row, row + 8)) + ",")
    lines.append("};")
    return "\n".join(lines) + "\n"


def main():
    text = source()
    if sys.argv[1:] == ["--check"]:
        if not OUT.exists() or OUT.read_bytes() != text.encode():
            print(f"{OUT} is not what tools/gen_nes_palette.py writes: run it again")
            return 1
        print("palette.c matches")
        return 0
    OUT.write_bytes(text.encode())
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
