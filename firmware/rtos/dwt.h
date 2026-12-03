/* SPDX-License-Identifier: MIT */
#ifndef DWT_H
#define DWT_H
#include <stdint.h>
/* Cortex-M4 cycle counter (168 MHz): 1 us = 168 cycles. Target only. */
static inline void dwt_init(void) {
    *(volatile uint32_t *)0xE000EDFC |= 0x01000000u;   /* DEMCR.TRCENA */
    *(volatile uint32_t *)0xE0001004 = 0;              /* DWT_CYCCNT */
    *(volatile uint32_t *)0xE0001000 |= 1u;           /* DWT_CTRL.CYCCNTENA */
}
static inline uint32_t dwt_cycles(void) { return *(volatile uint32_t *)0xE0001004; }
#endif
