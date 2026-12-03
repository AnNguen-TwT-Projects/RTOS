/* SPDX-License-Identifier: MIT */
#include "adc_conv.h"

#define ADC_MIN_VALID 2u
#define ADC_MAX_VALID 1861u

adc_status_t adc_to_centi(uint16_t raw, int16_t *centi_out) {
    if (raw < ADC_MIN_VALID || raw > ADC_MAX_VALID) return ADC_FAULT;
    uint32_t mv = ((uint32_t)raw * 3300u + 2047u) / 4095u; /* round to nearest */
    *centi_out = (int16_t)(mv * 10u);
    return ADC_OK;
}
