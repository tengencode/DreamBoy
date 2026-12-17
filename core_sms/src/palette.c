/* Written by tools/gen_sms_palette.py from TI's TMS9918A data manual (each colour's Y, R-Y and B-Y) and
 * Charles MacDonald's VDP notes (the Master System's colours for the legacy modes). Do not edit: change the
 * script and run it again (CTest sms_palette_table checks this file matches). BGR555. */
#include "sms_internal.h"

const uint16_t sms_tms_palette[16] = {
    0x0000, 0x0000, 0x2304, 0x3F6B, 0x754A, 0x7DCF, 0x255A, 0x7BA8,
    0x295F, 0x3DFF, 0x2AFA, 0x433C, 0x1EA4, 0x5D78, 0x6739, 0x7FFF,
};

const uint16_t sms_legacy_palette[16] = {
    0x0000, 0x0000, 0x02A0, 0x03E0, 0x2800, 0x7C00, 0x000A, 0x7FE0,
    0x0015, 0x001F, 0x014A, 0x03FF, 0x0140, 0x7C1F, 0x294A, 0x7FFF,
};
