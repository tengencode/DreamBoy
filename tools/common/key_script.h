#ifndef GBA_TOOLS_KEY_SCRIPT_H
#define GBA_TOOLS_KEY_SCRIPT_H

#include <stdbool.h>
#include <stdint.h>

/* Button scripts for the PC tools (testrunner --keys, gbabench's scenes, the game check): "10:DOWN,12:-,14:A+B". */

/* Bits 0-9 are GBA_KEY_*, 14-15 the SNES's X and Y (SNES_KEY_X / SNES_KEY_Y); the tools pass keys & 0xC3FF to
 * machine_set_keys. The sensors sit above the buttons. */
#define KEY_X (1u << 14)
#define KEY_Y (1u << 15)
#define KEY_CW (1u << 16) /* not buttons: the rotation sensor turned while held */
#define KEY_CCW (1u << 17)
#define SPIN_RATE 16000
#define KEY_TILT_LEFT (1u << 18) /* nor these: the cartridge's tilt sensor, tipped that way while held */
#define KEY_TILT_RIGHT (1u << 19)
#define KEY_TILT_UP (1u << 20)
#define KEY_TILT_DOWN (1u << 21)
#define KEY_TILT_ANY (KEY_TILT_LEFT | KEY_TILT_RIGHT | KEY_TILT_UP | KEY_TILT_DOWN)
#define TILT_HELD 24000 /* as the viewer's I / J / K / L keys */

typedef struct {
    long frame;
    uint32_t keys; /* GBA_KEY_*, KEY_X / KEY_Y (and KEY_CW / KEY_CCW, KEY_TILT_*) held from this frame on */
} key_event_t;

typedef struct {
    key_event_t *ev; /* grown by key_script_add; free() */
    int count, cap;
} key_script_t;

/* Appends one event; false when out of memory. */
bool key_script_add(key_script_t *ks, long frame, uint32_t keys);
/* "10:DOWN,12:-,14:A+B" → events in frame order; false for a bad entry or frames that do not increase. */
bool key_script_parse(const char *list, key_script_t *ks);
/* The keys held during a frame: those of the last event at or before it. */
uint32_t key_script_at(const key_script_t *ks, long frame);

#endif
