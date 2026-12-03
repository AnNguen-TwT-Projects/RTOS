/* SPDX-License-Identifier: MIT */
#ifndef ADC_CONV_H
#define ADC_CONV_H
#include <stdint.h>

typedef enum { ADC_OK = 0, ADC_FAULT = 1 } adc_status_t;

/* raw: 12-bit ADC, Vref 3.3 V, LM35 10 mV/degC. centi = 0.01 degC units.
 * Valid raw range 2..1861; outside -> ADC_FAULT and *centi_out untouched. */
adc_status_t adc_to_centi(uint16_t raw, int16_t *centi_out);

#endif
