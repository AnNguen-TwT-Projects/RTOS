/* SPDX-License-Identifier: MIT */
#include "adc_conv.h"

/* 20 counts (~16 mV, ~1.6 degC). With the 100 k pull-down (R2) an unplugged LM35 leaves the input
 * reading ~8..15 counts (ADC leakage + offset), and a 0 V DAC reads a few counts, so thresholds of 2
 * and 8 never flagged a real unplug reliably. Below 1.6 degC is outside the project's range anyway. */
#define ADC_MIN_VALID 20u
#define ADC_MAX_VALID 1861u

adc_status_t adc_to_centi(uint16_t raw, int16_t *centi_out) {
    if (raw < ADC_MIN_VALID || raw > ADC_MAX_VALID) return ADC_FAULT;
    uint32_t mv = ((uint32_t)raw * 3300u + 2047u) / 4095u; /* round to nearest */
    *centi_out = (int16_t)(mv * 10u);
    return ADC_OK;
}
