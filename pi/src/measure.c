/* SPDX-License-Identifier: MIT */
#include <stdlib.h>
#include "measure.h"

void period_stats(const uint32_t *t_us, const uint32_t *seq, size_t n, period_stats_t *out) {
    long long sum = 0, cnt = 0;
    out->max_jitter_us = 0; out->dropped = 0; out->mean_us = 0;
    for (size_t i = 1; i < n; i++) {
        long long gap = (long long)seq[i] - (long long)seq[i - 1];
        if (gap > 1) {
            out->dropped += (long)(gap - 1);
        } else if (gap == 1) {
            /* t_us is a free-running 32-bit counter that wraps every 71.6 min: subtract in uint32_t so the
             * difference stays correct across the wrap. */
            long long d = (long long)(uint32_t)(t_us[i] - t_us[i - 1]);
            sum += d; cnt++;
            long long j = llabs(d - NOMINAL_PERIOD_US);
            if (j > out->max_jitter_us) out->max_jitter_us = (long)j;
        }
    }
    if (cnt) out->mean_us = (long)((sum + cnt / 2) / cnt);
}

void temp_stats(const int *temps, size_t n, temp_stats_t *out) {
    out->mean = 0; out->p2p = 0;
    if (!n) return;
    long long sum = 0; int lo = temps[0], hi = temps[0];
    for (size_t i = 0; i < n; i++) {
        sum += temps[i];
        if (temps[i] < lo) lo = temps[i];
        if (temps[i] > hi) hi = temps[i];
    }
    out->mean = (long)(sum >= 0 ? (sum + (long long)n / 2) / (long long)n
                                : (sum - (long long)n / 2) / (long long)n);
    out->p2p = hi - lo;
}

long ref_error(long mean_centi, long ref_centi) { return labs(mean_centi - ref_centi); }

long alert_latency_us(uint32_t t_cross_us, uint32_t t_alert_us) {
    /* Same 32-bit counter as period_stats: subtract in uint32_t so a wrap between the two stamps still
     * gives the true latency; the int32_t cast keeps a (bogus) alert-before-cross negative. */
    return (long)(int32_t)(t_alert_us - t_cross_us);
}

int edge_after_alert_ok(int64_t t_edge_ns, int64_t t_frame_ns, int max_ms) {
    int64_t delta = t_frame_ns - t_edge_ns;
    return delta >= 0 && delta <= (int64_t)max_ms * 1000000;
}
