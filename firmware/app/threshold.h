/* SPDX-License-Identifier: MIT */
#ifndef THRESHOLD_H
#define THRESHOLD_H
#include <stdint.h>
#include <stdbool.h>

typedef struct { int16_t high, low; bool alarm; } th_t;

void th_init(th_t *t, int16_t high_centi, int16_t hyst_centi); /* low = high - hyst */
bool th_update(th_t *t, int16_t centi);  /* on at >= high, off at <= low, hold between */

#endif
