/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "minitest.h"
#include "report.h"

static results_t good(void) {
    results_t r; memset(&r, 0, sizeof r);
    r.has_period = 1; r.period = (period_stats_t){10000, 200, 0};
    r.has_temp = 1; r.temp = (temp_stats_t){2500, 20};
    r.has_alert_latency = 1; r.alert_latency_valid = 1; r.alert_latency_us = 30000;
    r.has_ref_error = 1; r.ref_error_valid = 1; r.ref_error = 30;
    r.has_log_match = 1; r.log_match_valid = 1; r.log_match = 1;
    r.has_bert = 1; r.bert = (bert_stats_t){4000, 0, 1024000, 0, 0.0};
    r.has_stm = 1; r.stm_rx_ok = 4000; r.stm_crc_err = 0;
    r.has_dac_tracking = 1; r.mean_reported = 2520; r.setpoint = 2500;
    r.has_la = 1; r.la_valid = 1; r.la_latency_s = 0.04;
    return r;
}

/* Returns the failed check names joined by ','; "" if none. */
static const char *failed(const results_t *r) {
    static char buf[512]; check_t c[32];
    size_t n = report_evaluate(r, c, 32);
    buf[0] = 0;
    for (size_t i = 0; i < n; i++) if (!c[i].pass) { if (buf[0]) strcat(buf, ","); strcat(buf, c[i].name); }
    return buf;
}

static void test_evaluate_pass(void) {
    results_t r = good(); check_t c[32]; size_t n = report_evaluate(&r, c, 32);
    CHECK(n >= 10); CHECK(report_overall_pass(c, n)); CHECK_EQ_INT(strlen(failed(&r)), 0);
}
static void test_evaluate_fail_each(void) {
    results_t r;
    r = good(); r.period.max_jitter_us = 1000;       CHECK(!strcmp(failed(&r), "period_jitter"));
    r = good(); r.period.dropped = 1;                CHECK(!strcmp(failed(&r), "dropped_samples"));
    r = good(); r.temp.p2p = 50;                     CHECK(!strcmp(failed(&r), "noise_p2p"));
    r = good(); r.alert_latency_us = 50000;          CHECK(!strcmp(failed(&r), "alert_latency_stm"));
    r = good(); r.ref_error = 100;                   CHECK(!strcmp(failed(&r), "ref_error"));
    r = good(); r.log_match = 0;                     CHECK(!strcmp(failed(&r), "flash_log_match"));
    r = good(); r.bert.bit_errors = 1;               CHECK(!strcmp(failed(&r), "bit_errors"));
    r = good(); r.bert.frames_lost = 1;              CHECK(!strcmp(failed(&r), "bit_errors"));
    r = good(); r.bert.bits_compared = 999999;       CHECK(!strcmp(failed(&r), "bit_errors"));
    r = good(); r.stm_rx_ok = 3999;                  CHECK(!strcmp(failed(&r), "stm_counters_match"));
    r = good(); r.setpoint = 2400;                   CHECK(!strcmp(failed(&r), "dac_tracking_error"));
    r = good(); r.la_latency_s = 0.06;               CHECK(!strcmp(failed(&r), "alert_latency_la"));
}
static void test_evaluate_bit_errors_boundary(void) {
    results_t r = good(); r.bert.bits_compared = 1000000;
    CHECK_EQ_INT(strlen(failed(&r)), 0);
}
static void test_evaluate_stm_counters(void) {
    results_t r = good(); r.stm_rx_ok = 3990; r.stm_crc_err = 10;
    CHECK_EQ_INT(strlen(failed(&r)), 0);
    r.stm_crc_err = 11; CHECK(!strcmp(failed(&r), "stm_counters_match"));
}
static void test_evaluate_dac_tracking_boundary(void) {
    results_t r = good(); r.mean_reported = 2599; CHECK_EQ_INT(strlen(failed(&r)), 0);
    r.mean_reported = 2600; CHECK(!strcmp(failed(&r), "dac_tracking_error"));
}
static void test_evaluate_la_latency_none_skipped(void) {
    results_t r = good(); r.la_valid = 0;
    check_t c[32]; size_t n = report_evaluate(&r, c, 32), found = 0;
    for (size_t i = 0; i < n; i++)
        if (!strcmp(c[i].name, "alert_latency_la")) {
            found = 1; CHECK(strncmp(c[i].detail, "bỏ qua", strlen("bỏ qua")) == 0);
        }
    CHECK(found); CHECK(report_overall_pass(c, n));
}
static void test_write_report_roundtrip(void) {
    const char *d = getenv("TMPDIR"); if (!d) d = getenv("TEMP"); if (!d) d = "/tmp";
    char prefix[300], path[320];
    snprintf(prefix, sizeof prefix, "%s/pi_report_test", d);
    sample_rec_t s[5]; for (int i = 0; i < 5; i++) s[i] = (sample_rec_t){ (uint32_t)i, (uint32_t)i * 10000, 2500, 0 };
    results_t r = good(); check_t c[32]; size_t n = report_evaluate(&r, c, 32);
    CHECK_EQ_INT(report_write(prefix, c, n, s, 5), 0);
    snprintf(path, sizeof path, "%s.csv", prefix);
    FILE *f = fopen(path, "r"); int lines = 0; char l[128];
    CHECK(f != NULL);
    if (f) { while (fgets(l, sizeof l, f)) lines++; fclose(f); }
    CHECK_EQ_INT(lines, 6);
    snprintf(path, sizeof path, "%s.txt", prefix);
    f = fopen(path, "r"); int ok = 0;
    if (f) { while (fgets(l, sizeof l, f)) if (strstr(l, "ĐẠT")) ok = 1; fclose(f); }
    CHECK(ok);
}
TEST_MAIN(RUN(test_evaluate_pass); RUN(test_evaluate_fail_each); RUN(test_evaluate_bit_errors_boundary);
          RUN(test_evaluate_stm_counters); RUN(test_evaluate_dac_tracking_boundary);
          RUN(test_evaluate_la_latency_none_skipped); RUN(test_write_report_roundtrip);)
