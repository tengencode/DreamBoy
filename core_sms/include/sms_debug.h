#ifndef SMS_DEBUG_H
#define SMS_DEBUG_H

#include "sms.h"

#ifdef __cplusplus
extern "C" {
#endif

/* For tests and tools. */

/* A byte of the CPU's address space as mapped, without side effects. */
uint8_t sms_debug_peek(const sms_t *s, uint16_t addr);

#ifdef __cplusplus
}
#endif

#endif
