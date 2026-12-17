/* SPDX-License-Identifier: MIT */
#ifndef PI_RUNNER_H
#define PI_RUNNER_H
#include <stddef.h>
#include <stdint.h>
#include "clock.h"
#include "dac.h"
#include "link.h"
#include "measure.h"
#include "report.h"

#define ALERT_THRESHOLD_CENTI 5000
#define RUN_ERR_UNKNOWN   (-100)     /* unknown scenario name */
#define RUN_ERR_NOMEM     (-101)

/* ALERT_OUT edge source (real: platform/gpio_linux.c). Times are CLOCK_MONOTONIC ns. */
typedef struct {
    void   (*clear)(void *ctx);
    size_t (*rising_edges)(void *ctx, int64_t *out, size_t max);
    void *ctx;
} gpio_ops_t;

typedef struct {
    sample_rec_t *samples; size_t n_samples;         /* heap, free with runner_free */
    period_stats_t period;
    temp_stats_t temp;
    size_t alerts, alarm_changes, fault_samples;
    int alert_latency_valid; long alert_latency_us;
    int edge_valid, edge_ok;                         /* edge_valid = an ALERT frame was seen */
    size_t edge_count; long edge_delta_us;           /* diagnostics: GPIO edges seen; frame_rx - first edge */
    /* DAC runs only */
    int setpoint_mean;                               /* mean setpoint of the last 20 % of points */
    int tail_valid; int tail_mean_reported;          /* mean reported over the same tail */
    long cross_write_index;                          /* index of the first write >= threshold, -1 none */
} run_result_t;

void runner_free(run_result_t *r);

/* Pure summary of collected items (testable without hardware). 0 = ok. */
int runner_summarize(const item_t *items, size_t n, const gpio_ops_t *gpio, run_result_t *out);

/* lm35 mode: prints the operator instruction, records for the scenario duration. */
int runner_run_scenario(link_t *l, const gpio_ops_t *gpio, const char *name, run_result_t *out);

/* DAC mode: plays waveform `name` at 100 Hz. A failed DAC write stops the scenario at once and its
 * (negative) DAC_ERR_* code is returned; no blind continuation with a stale voltage. */
int runner_run_dac_scenario(link_t *l, const gpio_ops_t *gpio, mcp4725_t *dac, const char *name,
                            run_result_t *out);

#endif
