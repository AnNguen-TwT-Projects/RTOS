/* SPDX-License-Identifier: MIT */
#ifndef TEMP_FILTER_H
#define TEMP_FILTER_H
#include <stdint.h>

#define TF_MAX_WINDOW 16

typedef struct { int16_t buf[TF_MAX_WINDOW]; int32_t sum; uint8_t win, count, head; } tf_t;

void    tf_init(tf_t *f, uint8_t window);   /* window 1..TF_MAX_WINDOW (clamped) */
int16_t tf_push(tf_t *f, int16_t centi);    /* returns current moving average */
void    tf_reset(tf_t *f);                  /* clear window (after a sensor fault) */

#endif
