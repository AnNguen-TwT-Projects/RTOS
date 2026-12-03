/* SPDX-License-Identifier: MIT */
#ifndef PI_REPORT_H
#define PI_REPORT_H
#include <stddef.h>
#include <stdint.h>
#include "bert.h"
#include "measure.h"

/* Each has_* flag says "this measurement is present" and produces check rows; *_valid says the value
 * exists (e.g. an alert was seen). Missing values give a "bỏ qua" (skipped) row that does not fail. */
typedef struct {
    int has_period;        period_stats_t period;
    int has_temp;          temp_stats_t temp;
    int has_alert_latency; int alert_latency_valid; long alert_latency_us;
    int has_ref_error;     int ref_error_valid;     long ref_error;
    int has_log_match;     int log_match_valid;     int log_match;
    int has_bert;          bert_stats_t bert;
    int has_stm;           long stm_rx_ok, stm_crc_err;       /* needs has_bert */
    int has_dac_tracking;  long mean_reported, setpoint;
    int has_la;            int la_valid; double la_latency_s;
} results_t;

typedef struct { char name[48]; int pass; char detail[200]; } check_t;

#define REPORT_MIN_BITS 1000000u

/* Fills out[] (max rows) and returns the row count. */
size_t report_evaluate(const results_t *r, check_t *out, size_t max);
int    report_overall_pass(const check_t *c, size_t n);

typedef struct { uint32_t seq, t_us; int16_t temp_centi; uint8_t flags; } sample_rec_t;

/* Writes <prefix>.txt (pass/fail) and <prefix>.csv (samples). 0 = ok. */
int report_write(const char *prefix, const check_t *c, size_t n, const sample_rec_t *s, size_t ns);

#endif
