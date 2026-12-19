#!/usr/bin/env python3
"""Writes core_snes/src/dsp1_tables.c: the tables our DSP-1 commands use (milestone 21a Task 16).

Nothing here is copied from the chip: each table is computed from its formula, with the rounding stated.
- snes_dsp1_sine[257]: a quarter turn of sine in 256 steps, Q15 with 1.0 = 32,767 (the largest a 16-bit fraction
  holds): round(32767 * sin(k * pi / 512)), halves up. dsp1.c reads the other quarters from it by symmetry and
  interpolates linearly between entries (the angle is 16 bits: 64 steps between two entries).
- snes_dsp1_recip[128]: the first guess of 1 / y for a mantissa y in [0.5, 1), Q14: bucket k holds the mantissas
  0x4000 + 128k ... 0x4000 + 128k + 127, and its guess is round(2^29 / (0x4000 + 128k + 64)), the reciprocal at the
  bucket's middle. Two Newton steps (the method the DSP-1 write-ups describe for command 10h) make it exact to the
  last bits.

usage: gen_snes_dsp1_tables.py [--check]   (--check: exit 1 when core_snes/src/dsp1_tables.c differs)
"""
import math
import pathlib
import sys

OUT = pathlib.Path(__file__).resolve().parent.parent / "core_snes" / "src" / "dsp1_tables.c"


def sine():
    return [int(32767 * math.sin(k * math.pi / 512) + 0.5) for k in range(257)]


def recip():
    return [int(2 ** 29 / (0x4000 + 128 * k + 64) + 0.5) for k in range(128)]


def rows(values, per):
    return ["    " + ", ".join(str(v) for v in values[r:r + per]) + "," for r in range(0, len(values), per)]


def text():
    lines = ["/* Written by tools/gen_snes_dsp1_tables.py: do not edit. The DSP-1 commands' tables, computed from their",
             " * formulas (that script says which and how they are rounded); nothing is copied from the chip. */",
             '#include "snes_internal.h"', "",
             "const int16_t snes_dsp1_sine[257] = {"]
    lines += rows(sine(), 16)
    lines += ["};", "", "const int16_t snes_dsp1_recip[128] = {"]
    lines += rows(recip(), 16)
    lines.append("};")
    return "\n".join(lines) + "\n"


def main():
    t = text()
    if "--check" in sys.argv[1:]:
        same = OUT.exists() and OUT.read_text(encoding="utf-8") == t
        print("same" if same else f"{OUT} differs: run tools/gen_snes_dsp1_tables.py")
        return 0 if same else 1
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(t)
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
