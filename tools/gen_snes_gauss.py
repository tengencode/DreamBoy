#!/usr/bin/env python3
"""Writes core_snes/src/gauss.c: the S-DSP's 512 interpolation weights (milestone 21a Task 14).

The weights are part of the chip. nocash's fullsnes lists them ("SNES APU DSP BRR Pitch", "4-Point Gaussian
Interpolation"). They are made here by the closed-form formula published in the ares emulator's source
(ares/sfc/dsp/gaussian.cpp, ISC licence; third_party/README.md lists it): a sine window with two cosine terms,
normalised so that each phase's four weights sum to 2,048. It reproduces all 512 of fullsnes's values.

usage: gen_snes_gauss.py [--check]   (--check: exit 1 when core_snes/src/gauss.c differs from what this writes)
"""
import math
import pathlib
import sys

OUT = pathlib.Path(__file__).resolve().parent.parent / "core_snes" / "src" / "gauss.c"


def weights():
    raw = [0.0] * 512
    for n in range(512):
        k = 0.5 + n
        s = math.sin(math.pi * k * 1.280 / 1024)
        t = (math.cos(math.pi * k * 2.000 / 1023) - 1) * 0.50
        u = (math.cos(math.pi * k * 4.000 / 1023) - 1) * 0.08
        raw[511 - n] = s * (t + u + 1.0) / k
    out = [0] * 512
    for phase in range(128):
        idx = (phase, phase + 256, 511 - phase, 255 - phase)
        scale = 2048.0 / sum(raw[i] for i in idx)
        for i in idx:
            out[i] = int(raw[i] * scale + 0.5)  # all positive: rounds half up
    return out


def text():
    w = weights()
    lines = ["/* Written by tools/gen_snes_gauss.py: do not edit. The S-DSP's 4-point Gaussian interpolation weights",
             " * (fullsnes, \"4-Point Gaussian Interpolation\"), from the formula in the ares emulator's source (ISC). */",
             '#include "snes_internal.h"', "", "const int16_t snes_gauss[512] = {"]
    for r in range(0, 512, 16):
        lines.append("    " + ", ".join("0x%03X" % v for v in w[r:r + 16]) + ",")
    lines.append("};")
    return "\n".join(lines) + "\n"


def main():
    t = text()
    if "--check" in sys.argv[1:]:
        same = OUT.exists() and OUT.read_text(encoding="utf-8") == t
        print("same" if same else f"{OUT} differs: run tools/gen_snes_gauss.py")
        return 0 if same else 1
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(t)
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
