/* SPDX-License-Identifier: MIT */
#ifndef PI_MEASURE_H
#define PI_MEASURE_H
#include <stddef.h>
#include <stdint.h>

/* Times are microseconds from the STM32's own 1 MHz counter. */
#define NOMINAL_PERIOD_US 10000

typedef struct { long mean_us, max_jitter_us, dropped; } period_stats_t;
typedef struct { long mean, p2p; } temp_stats_t;

/* dropped = missing samples from seq gaps; jitter = max |interval - 10000| over consecutive samples */
void period_stats(const uint32_t *t_us, const uint32_t *seq, size_t n, period_stats_t *out);
void temp_stats(const int *temps, size_t n, temp_stats_t *out);
long ref_error(long mean_centi, long ref_centi);
long alert_latency_us(uint32_t t_cross_us, uint32_t t_alert_us);
/* ALERT_OUT rising edge must come before the ALERT frame, within max_ms. */
int  edge_after_alert_ok(int64_t t_edge_ns, int64_t t_frame_ns, int max_ms);

#endif
