/* SPDX-License-Identifier: MIT */
#include <math.h>
#include "minitest.h"
#include "profile.h"

static void test_prof_stats(void) {
    prof_t p; prof_init(&p); CHECK_EQ_INT(prof_mean(&p), 0);
    prof_add(&p, 10); prof_add(&p, 30); prof_add(&p, 20);
    CHECK_EQ_INT(p.min, 10); CHECK_EQ_INT(p.max, 30); CHECK_EQ_INT(p.n, 3); CHECK_EQ_INT(prof_mean(&p), 20);
}
static void test_elapsed_wraps(void) { CHECK_EQ_INT(prof_elapsed(0xFFFFFFF0u, 0x10u), 0x20); }
static void test_bound_values(void) {
    CHECK(fabs(rma_bound(1) - 1.0) < 1e-9); CHECK(fabs(rma_bound(2) - 0.8284271) < 1e-6);
    CHECK(fabs(rma_bound(4) - 0.7568285) < 1e-6);
    for (unsigned n = 1; n <= 8; n++) CHECK(fabs(rma_bound(n) - n * (pow(2.0, 1.0 / n) - 1)) < 1e-8);
    CHECK(rma_bound(0) == 0 && rma_bound(9) == 0);
}
static void test_check_passes_and_fails(void) {
    rma_task_t t[4] = { {500, 10000, 0}, {1500, 10000, 0}, {2000, 100000, 300}, {5000, 100000, 0} };
    double s[4]; CHECK(rma_utilization(t, 4) < rma_bound(4)); CHECK(rma_check(t, 4, s));
    for (int i = 0; i < 4; i++) CHECK(s[i] > 0);
    t[1].c_us = 9000;                       /* overload */
    CHECK(!rma_check(t, 4, s)); CHECK(s[1] < 0);
}
static void test_blocking_can_break_task(void) {
    rma_task_t t[2] = { {2000, 10000, 0}, {4000, 10000, 3000} };   /* U=0.6 fine, +B pushes it over */
    double s[2]; CHECK(!rma_check(t, 2, s)); CHECK(s[0] > 0 && s[1] < 0);
    t[1].b_us = 0; CHECK(rma_check(t, 2, s));
}
TEST_MAIN(RUN(test_prof_stats); RUN(test_elapsed_wraps); RUN(test_bound_values);
          RUN(test_check_passes_and_fails); RUN(test_blocking_can_break_task);)
