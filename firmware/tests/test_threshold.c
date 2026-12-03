/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "threshold.h"

static void test_trips_at_high(void) {
    th_t t; th_init(&t, 5000, 200);
    CHECK(!th_update(&t, 4999));
    CHECK(th_update(&t, 5000));
}
static void test_stays_in_band(void) {
    th_t t; th_init(&t, 5000, 200);
    th_update(&t, 5100);
    CHECK(th_update(&t, 4900));
}
static void test_clears_at_low(void) {
    th_t t; th_init(&t, 5000, 200);
    th_update(&t, 5100);
    CHECK(!th_update(&t, 4800));
}
static void test_no_chatter(void) {
    th_t t; th_init(&t, 5000, 200);
    int16_t seq[] = {4990, 5010, 4990, 5010, 4990};
    int changes = 0; bool prev = false;
    for (int i = 0; i < 5; i++) {
        bool s = th_update(&t, seq[i]);
        if (s != prev) changes++;
        prev = s;
    }
    CHECK_EQ_INT(changes, 1);
    CHECK(prev);
}
TEST_MAIN(RUN(test_trips_at_high); RUN(test_stays_in_band);
          RUN(test_clears_at_low); RUN(test_no_chatter);)
