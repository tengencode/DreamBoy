#!/usr/bin/env python3
"""Writes core_sms/src/palette.c: the colours of the TMS9918's legacy picture modes as BGR555.

Our own colours, from published hardware documentation:
- sms_tms_palette (the SG-1000's TMS9918): Texas Instruments, "TMS9918A/TMS9928A/TMS9929A Video Display Processors"
  data manual, the table of each colour's luminance Y and colour-difference R-Y and B-Y output voltages. Normalised so
  black (colour 1) is 0 and white (colour 15) is 1, and the colour differences so grey's 0.47 is 0; then
  R = Y + (R-Y), B = Y + (B-Y), G = (Y - 0.299 R - 0.114 B) / 0.587, clipped to 0..1 and rounded to 5 bits.
- sms_legacy_palette (a Master System showing a legacy mode): Charles MacDonald, "Sega Master System VDP
  documentation" (SMS Power!), the fixed 6-bit colour (--BBGGRR) the 315-5124 / 315-5246 uses for each of the 16
  TMS9918 colours, through the mode 4 conversion (2 bits a channel as 0, 10, 21, 31).

    python tools/gen_sms_palette.py           # writes core_sms/src/palette.c
    python tools/gen_sms_palette.py --check   # exits 1 when palette.c is not what this script writes
"""
import pathlib
import sys

OUT = pathlib.Path(__file__).resolve().parent.parent / "core_sms" / "src" / "palette.c"

# TI's data manual, colour table: (Y, R-Y, B-Y) in its normalised volts. Colour 0 is transparent: shown as black.
TMS_YUV = (
    (0.00, 0.47, 0.47),  # 0 transparent
    (0.00, 0.47, 0.47),  # 1 black
    (0.53, 0.07, 0.20),  # 2 medium green
    (0.67, 0.17, 0.27),  # 3 light green
    (0.40, 0.40, 1.00),  # 4 dark blue
    (0.53, 0.43, 0.93),  # 5 light blue
    (0.47, 0.83, 0.30),  # 6 dark red
    (0.73, 0.00, 0.70),  # 7 cyan
    (0.53, 0.93, 0.27),  # 8 medium red
    (0.67, 0.93, 0.27),  # 9 light red
    (0.73, 0.57, 0.07),  # 10 dark yellow
    (0.80, 0.57, 0.17),  # 11 light yellow
    (0.47, 0.13, 0.23),  # 12 dark green
    (0.53, 0.73, 0.67),  # 13 magenta
    (0.80, 0.47, 0.47),  # 14 grey
    (1.00, 0.47, 0.47),  # 15 white
)
GREY = 0.47  # the colour-difference level of black, grey and white

# Charles MacDonald's VDP notes: the Master System's colour (--BBGGRR) for each TMS9918 colour in a legacy mode.
SMS_LEGACY = (0x00, 0x00, 0x08, 0x0C, 0x10, 0x30, 0x01, 0x3C, 0x02, 0x03, 0x05, 0x0F, 0x04, 0x33, 0x15, 0x3F)
SMS_LEVEL = (0, 10, 21, 31)  # a 2-bit channel in 5 bits (as vdp_draw.c's sms_bgr)


def five(x):
    return round(min(1.0, max(0.0, x)) * 31)


def tms_bgr(y, ry, by):
    ry, by = ry - GREY, by - GREY
    r, b = y + ry, y + by
    g = (y - 0.299 * r - 0.114 * b) / 0.587  # from the unclipped R and B
    return five(b) << 10 | five(g) << 5 | five(r)


def sms_bgr(c):
    return SMS_LEVEL[c >> 4 & 3] << 10 | SMS_LEVEL[c >> 2 & 3] << 5 | SMS_LEVEL[c & 3]


def table(name, values):
    rows = [", ".join(f"0x{v:04X}" for v in values[i:i + 8]) for i in range(0, 16, 8)]
    return f"const uint16_t {name}[16] = {{\n" + "".join(f"    {r},\n" for r in rows) + "};\n"


def text():
    return "\n".join([
        "/* Written by tools/gen_sms_palette.py from TI's TMS9918A data manual (each colour's Y, R-Y and B-Y) and",
        " * Charles MacDonald's VDP notes (the Master System's colours for the legacy modes). Do not edit: change the",
        " * script and run it again (CTest sms_palette_table checks this file matches). BGR555. */",
        '#include "sms_internal.h"',
        "",
        table("sms_tms_palette", [tms_bgr(*c) for c in TMS_YUV]),
        table("sms_legacy_palette", [sms_bgr(c) for c in SMS_LEGACY]),
    ]).rstrip("\n") + "\n"


def main():
    t = text()
    if sys.argv[1:] == ["--check"]:
        if not OUT.exists() or OUT.read_bytes() != t.encode():
            print(f"{OUT} is not what tools/gen_sms_palette.py writes: run it again")
            return 1
        return 0
    OUT.write_bytes(t.encode())
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
