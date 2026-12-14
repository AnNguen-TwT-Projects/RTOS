/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "adc_conv.h"

static void test_valid_25c(void) {
    int16_t c = 0;
    CHECK_EQ_INT(adc_to_centi(310, &c), ADC_OK);
    CHECK(c >= 2490 && c <= 2510);
}
static void test_low_fault(void) {
    int16_t c = 0;
    CHECK_EQ_INT(adc_to_centi(0, &c), ADC_FAULT);
    CHECK_EQ_INT(adc_to_centi(1, &c), ADC_FAULT);
    CHECK_EQ_INT(adc_to_centi(2, &c), ADC_FAULT);   /* 0 V DAC / unplugged input reads a few counts */
    CHECK_EQ_INT(adc_to_centi(15, &c), ADC_FAULT);  /* floating input with 100 k pull-down */
    CHECK_EQ_INT(adc_to_centi(19, &c), ADC_FAULT);
}
static void test_high_fault(void) {
    int16_t c = 0;
    CHECK_EQ_INT(adc_to_centi(1862, &c), ADC_FAULT);
    CHECK_EQ_INT(adc_to_centi(4095, &c), ADC_FAULT);
}
static void test_out_untouched_on_fault(void) {
    int16_t c = 1234;
    adc_to_centi(0, &c);
    CHECK_EQ_INT(c, 1234);
    adc_to_centi(4095, &c);
    CHECK_EQ_INT(c, 1234);
}
static void test_range_edges_ok(void) {
    int16_t c = 0;
    CHECK_EQ_INT(adc_to_centi(20, &c), ADC_OK);
    CHECK_EQ_INT(adc_to_centi(1861, &c), ADC_OK);
}
TEST_MAIN(RUN(test_valid_25c); RUN(test_low_fault); RUN(test_high_fault);
          RUN(test_out_untouched_on_fault); RUN(test_range_edges_ok);)
