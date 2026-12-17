/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "measure.h"

static void test_period_stats_ideal(void) {
    uint32_t t[100], s[100];
    for (uint32_t i = 0; i < 100; i++) { t[i] = i * 10000; s[i] = i; }
    period_stats_t p; period_stats(t, s, 100, &p);
    CHECK_EQ_INT(p.max_jitter_us, 0); CHECK_EQ_INT(p.dropped, 0); CHECK_EQ_INT(p.mean_us, 10000);
}
static void test_period_stats_jitter(void) {
    uint32_t t[] = {0, 10000, 20800, 30800}, s[] = {0, 1, 2, 3};
    period_stats_t p; period_stats(t, s, 4, &p);
    CHECK_EQ_INT(p.max_jitter_us, 800);
}
static void test_period_stats_counter_wrap(void) {
    /* t_us wraps 2^32 -> 0 in the middle of a run: the period must stay 10000 us, not -4.29e9. */
    uint32_t t[] = {4294937296u, 4294947296u, 4294957296u, 0u, 10000u, 20000u}, s[] = {0, 1, 2, 3, 4, 5};
    period_stats_t p; period_stats(t, s, 6, &p);
    CHECK_EQ_INT(p.max_jitter_us, 0); CHECK_EQ_INT(p.mean_us, 10000);
}
static void test_dropped_from_seq_gap(void) {
    uint32_t t[] = {0, 10000, 30000}, s[] = {5, 6, 8};
    period_stats_t p; period_stats(t, s, 3, &p);
    CHECK_EQ_INT(p.dropped, 1);
}
static void test_temp_stats(void) {
    int v[] = {2500, 2530, 2480};
    temp_stats_t t; temp_stats(v, 3, &t);
    CHECK_EQ_INT(t.p2p, 50); CHECK_EQ_INT(t.mean, 2503);
    temp_stats(v, 0, &t); CHECK_EQ_INT(t.p2p, 0);
}
static void test_ref_error(void) { CHECK_EQ_INT(ref_error(2530, 2500), 30); CHECK_EQ_INT(ref_error(2470, 2500), 30); }
static void test_alert_latency(void) { CHECK_EQ_INT(alert_latency_us(1000, 31000), 30000); }
static void test_alert_latency_counter_wrap(void) {
    /* cross just before the 2^32 wrap, alert just after: 30 ms, not -4.29e9 us. */
    CHECK_EQ_INT(alert_latency_us(4294957296u, 20000u), 30000);
    CHECK_EQ_INT(alert_latency_us(31000, 1000), -30000);
}
static void test_edge_after_alert(void) {
    CHECK(edge_after_alert_ok(1000000000LL, 1020000000LL, 100));
    CHECK(!edge_after_alert_ok(1020000000LL, 1000000000LL, 100));
    CHECK(!edge_after_alert_ok(1000000000LL, 1150000000LL, 100));
}
TEST_MAIN(RUN(test_period_stats_ideal); RUN(test_period_stats_jitter); RUN(test_period_stats_counter_wrap); RUN(test_dropped_from_seq_gap);
          RUN(test_temp_stats); RUN(test_ref_error); RUN(test_alert_latency); RUN(test_alert_latency_counter_wrap);
          RUN(test_edge_after_alert);)
