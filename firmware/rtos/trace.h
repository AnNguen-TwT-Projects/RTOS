/* SPDX-License-Identifier: MIT */
#ifndef TRACE_H
#define TRACE_H
#include <stdint.h>
#include "profile.h"
#include "dwt.h"

/* Add to FreeRTOSConfig.h (CubeMX "USER CODE" section):
 *   #include "trace.h"
 *   #define configUSE_TRACE_FACILITY 1
 *   #define traceTASK_SWITCHED_OUT() trace_switch_out()
 *   #define traceTASK_SWITCHED_IN()  trace_switch_in()
 *   #define configUSE_TICK_HOOK 1      (and define vApplicationTickHook -> trace_tick())
 * Costs are CPU cycles at 168 MHz (168 cycles = 1 us). */
extern prof_t g_prof_switch, g_prof_tick_period;
extern volatile uint32_t g_trace_t_out, g_trace_t_tick;
static inline void trace_switch_out(void) { g_trace_t_out = dwt_cycles(); }
static inline void trace_switch_in(void) {
    if (g_trace_t_out) prof_add(&g_prof_switch, prof_elapsed(g_trace_t_out, dwt_cycles()));
}
static inline void trace_tick(void) {
    uint32_t n = dwt_cycles();
    if (g_trace_t_tick) prof_add(&g_prof_tick_period, prof_elapsed(g_trace_t_tick, n));
    g_trace_t_tick = n;
}
#endif
