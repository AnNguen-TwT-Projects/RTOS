/* SPDX-License-Identifier: MIT */
#include "trace.h"
prof_t g_prof_switch, g_prof_tick_period;
volatile uint32_t g_trace_t_out, g_trace_t_tick;
