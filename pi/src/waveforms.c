/* SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "waveforms.h"

static size_t count_for(double duration_s, double dt_s) {
    long n = lround(duration_s / dt_s);
    return n < 1 ? 1 : (size_t)n;
}

static int alloc(wf_t *w, size_t n) {
    w->pts = calloc(n, sizeof *w->pts);
    w->n = w->pts ? n : 0;
    return w->pts ? 0 : -1;
}

void wf_free(wf_t *w) { free(w->pts); w->pts = NULL; w->n = 0; }

int wf_steady(wf_t *w, int centi, double duration_s, double dt_s) {
    if (alloc(w, count_for(duration_s, dt_s))) return -1;
    for (size_t i = 0; i < w->n; i++) { w->pts[i].t_s = i * dt_s; w->pts[i].centi = centi; }
    return 0;
}

int wf_ramp(wf_t *w, int c0, int c1, double duration_s, double dt_s) {
    if (alloc(w, count_for(duration_s, dt_s))) return -1;
    for (size_t i = 0; i < w->n; i++) {
        w->pts[i].t_s = i * dt_s;
        w->pts[i].centi = w->n == 1 ? c0 : (int)lround(c0 + (double)(c1 - c0) * i / (w->n - 1));
    }
    return 0;
}

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

int wf_noisy(wf_t *w, int centi, int amp, double duration_s, uint32_t seed, double dt_s) {
    if (amp < 0 || alloc(w, count_for(duration_s, dt_s))) return -1;
    uint32_t s = seed * 2654435761u + 0x9E3779B9u;
    if (s == 0) s = 1;
    for (size_t i = 0; i < w->n; i++) {
        w->pts[i].t_s = i * dt_s;
        w->pts[i].centi = centi + (int)(xorshift(&s) % (uint32_t)(2 * amp + 1)) - amp;
    }
    return 0;
}

int wf_spike(wf_t *w, int centi, int spike_centi, double at_s, double width_s,
             double duration_s, double dt_s) {
    if (alloc(w, count_for(duration_s, dt_s))) return -1;
    size_t lo = (size_t)lround(at_s / dt_s);
    long wn = lround(width_s / dt_s);
    size_t hi = lo + (wn < 1 ? 1 : (size_t)wn);
    for (size_t i = 0; i < w->n; i++) {
        w->pts[i].t_s = i * dt_s;
        w->pts[i].centi = (i >= lo && i < hi) ? spike_centi : centi;
    }
    return 0;
}

int wf_build(wf_t *w, const char *name) {
    w->pts = NULL; w->n = 0;
    if (!strcmp(name, "steady"))  return wf_steady(w, 2500, 60, WF_DT_S);
    if (!strcmp(name, "heat"))    return wf_ramp(w, 2500, 6000, 60, WF_DT_S);
    if (!strcmp(name, "cool"))    return wf_ramp(w, 6000, 4000, 60, WF_DT_S);
    if (!strcmp(name, "hover"))   return wf_noisy(w, 5000, 100, 60, 1, WF_DT_S);
    /* exactly one ADC sample above the alarm threshold; the 8-sample average stays ~33 degC */
    if (!strcmp(name, "disturb")) return wf_spike(w, 2500, 9000, 10, 0.01, 30, WF_DT_S);
    if (!strcmp(name, "unplug"))  return wf_steady(w, 0, 10, WF_DT_S);   /* 0 V = sensor fault */
    return -1;
}
