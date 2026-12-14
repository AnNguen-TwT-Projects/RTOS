/* SPDX-License-Identifier: MIT */
#ifndef PIPELINE_H
#define PIPELINE_H
#include <stdint.h>
#include <stdbool.h>
#include "adc_conv.h"
#include "temp_filter.h"
#include "threshold.h"
#include "sample_log.h"
#include "frame.h"

#define PIPE_HIGH_CENTI 5000
#define PIPE_HYST_CENTI 200
#define PIPE_WINDOW     4   /* 4-sample average: ~15 ms lag on a ramp (was 8 = ~35 ms; alert latency target 50 ms) */

typedef struct { uint32_t seq, t_us; uint16_t raw; } raw_sample_t;

typedef struct {
    sample_t s;            /* filtered sample, flags filled in */
    bool alert_rise;       /* alarm just turned on: caller sets the pin, stamps t_alert_us */
    bool alert_fall;       /* alarm just turned off */
    uint32_t t_cross_us;   /* valid when alert_rise */
} pipe_out_t;

typedef struct {
    tf_t f; th_t th;
    bool cross_latched; uint32_t t_cross_us;
    bool overflow_pending; uint32_t dropped;
} pipe_t;

void pipe_init(pipe_t *p);
void pipe_note_drop(pipe_t *p);                       /* raw queue was full: count it, flag the next sample */
void pipe_process(pipe_t *p, const raw_sample_t *in, pipe_out_t *out);

#endif
