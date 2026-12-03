/* SPDX-License-Identifier: MIT */
#include "pipeline.h"

void pipe_init(pipe_t *p) {
    tf_init(&p->f, PIPE_WINDOW);
    th_init(&p->th, PIPE_HIGH_CENTI, PIPE_HYST_CENTI);
    p->cross_latched = false; p->t_cross_us = 0; p->overflow_pending = false; p->dropped = 0;
}

void pipe_note_drop(pipe_t *p) { p->dropped++; p->overflow_pending = true; }

void pipe_process(pipe_t *p, const raw_sample_t *in, pipe_out_t *out) {
    int16_t centi = 0;
    bool was = p->th.alarm;
    out->alert_rise = out->alert_fall = false; out->t_cross_us = 0;
    out->s.seq = in->seq; out->s.t_us = in->t_us; out->s.flags = 0;

    if (adc_to_centi(in->raw, &centi) == ADC_FAULT) {
        tf_reset(&p->f);                       /* alarm state is held on a fault */
        p->cross_latched = false;
        out->s.temp_centi = 0; out->s.flags |= FLAG_SENSOR_FAULT;
    } else {
        /* t_cross: first valid raw sample at/above the on-threshold of this excursion */
        if (centi >= p->th.high) {
            if (!p->cross_latched) { p->cross_latched = true; p->t_cross_us = in->t_us; }
        } else if (!p->th.alarm) {
            p->cross_latched = false;          /* excursion ended without an alarm */
        }
        out->s.temp_centi = tf_push(&p->f, centi);
        th_update(&p->th, out->s.temp_centi);
    }
    if (p->th.alarm) out->s.flags |= FLAG_ALARM;
    if (p->overflow_pending) { out->s.flags |= FLAG_QUEUE_OVERFLOW; p->overflow_pending = false; }
    if (p->th.alarm && !was) { out->alert_rise = true; out->t_cross_us = p->t_cross_us; }
    if (!p->th.alarm && was) { out->alert_fall = true; p->cross_latched = false; }
}
