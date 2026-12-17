#ifndef SMS_DEBUG_H
#define SMS_DEBUG_H

#include "sms.h"

#ifdef __cplusplus
extern "C" {
#endif

/* For tests and tools. */

enum { SMS_REG_AF, SMS_REG_BC, SMS_REG_DE, SMS_REG_HL, SMS_REG_IX, SMS_REG_IY, SMS_REG_SP, SMS_REG_PC, SMS_REG_AF2,
       SMS_REG_BC2, SMS_REG_DE2, SMS_REG_HL2, SMS_REG_I, SMS_REG_R, SMS_REG_WZ, SMS_REG_IFF1, SMS_REG_IFF2,
       SMS_REG_IM };
uint16_t sms_debug_reg(const sms_t *s, int which);
void sms_debug_set_reg(sms_t *s, int which, uint16_t v);
/* A byte of the CPU's address space as mapped, without side effects. */
uint8_t sms_debug_peek(const sms_t *s, uint16_t addr);
void sms_debug_step(sms_t *s);             /* one instruction, one interrupt entry, or one HALT cycle (4 T-states) */
uint64_t sms_debug_cycles(const sms_t *s); /* T-states since power-on */
/* A port access at the current T-state, with its side effects (for tests). */
uint8_t sms_debug_in(sms_t *s, uint8_t port);
void sms_debug_out(sms_t *s, uint8_t port, uint8_t v);
enum { SMS_MAPPER_NONE, SMS_MAPPER_SEGA, SMS_MAPPER_CODEMASTERS, SMS_MAPPER_KOREAN };
int sms_debug_mapper(const sms_t *s); /* SMS_MAPPER_*: the cartridge type picked so far */
/* The picture chip: its line (0-261 / 0-312) and the CPU cycle within it (0-227). */
void sms_debug_vdp_pos(const sms_t *s, int *line, int *cycle);
uint64_t sms_debug_frames(const sms_t *s); /* frames finished (sms_run_frame's end point reached) since power-on */
const uint8_t *sms_debug_vram(const sms_t *s); /* 16 KiB */
const uint8_t *sms_debug_cram(const sms_t *s); /* 32 bytes (Game Gear 64) */
uint8_t sms_debug_vdp_reg(const sms_t *s, int r);

#ifdef __cplusplus
}
#endif

#endif
