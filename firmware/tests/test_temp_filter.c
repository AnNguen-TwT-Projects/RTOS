/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "temp_filter.h"

static void test_first_sample_is_itself(void) {
    tf_t f; tf_init(&f, 4);
    CHECK_EQ_INT(tf_push(&f, 2000), 2000);
}
static void test_average_of_window(void) {
    tf_t f; tf_init(&f, 4);
    tf_push(&f, 1000); tf_push(&f, 2000); tf_push(&f, 3000);
    CHECK_EQ_INT(tf_push(&f, 4000), 2500);
}
static void test_window_slides(void) {
    tf_t f; tf_init(&f, 4);
    tf_push(&f, 1000); tf_push(&f, 2000); tf_push(&f, 3000); tf_push(&f, 4000);
    CHECK_EQ_INT(tf_push(&f, 5000), 3500);
}
static void test_step_error_bounded(void) {
    tf_t f; tf_init(&f, 8);
    int16_t r = 0;
    for (int i = 0; i < 40; i++) r = tf_push(&f, (int16_t)(2500 + ((i & 1) ? 40 : -40)));
    CHECK(r - 2500 < 50 && 2500 - r < 50);
}
static void test_reset_restarts(void) {
    tf_t f; tf_init(&f, 4);
    tf_push(&f, 1000); tf_push(&f, 3000);
    tf_reset(&f);
    CHECK_EQ_INT(tf_push(&f, 4200), 4200);
}
static void test_negative_rounding(void) {
    tf_t f; tf_init(&f, 2);
    tf_push(&f, -1);
    CHECK_EQ_INT(tf_push(&f, -2), -2); /* -1.5 rounds away from zero */
}
TEST_MAIN(RUN(test_first_sample_is_itself); RUN(test_average_of_window);
          RUN(test_window_slides); RUN(test_step_error_bounded);
          RUN(test_reset_restarts); RUN(test_negative_rounding);)
