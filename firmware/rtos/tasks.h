/* SPDX-License-Identifier: MIT */
#ifndef TASKS_H
#define TASKS_H
#include <stdint.h>
#include "echo.h"

#define SAMPLE_PERIOD_US     10000u
#define MAX_ALERT_LATENCY_US 50000u
#define LOG_SECTORS          64u

extern echo_stats_t g_echo_stats;
void app_start(void);   /* call from main() after HAL/CubeMX init, before osKernelStart() */
#endif
