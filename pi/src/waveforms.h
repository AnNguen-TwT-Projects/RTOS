/* SPDX-License-Identifier: MIT */
#ifndef PI_WAVEFORMS_H
#define PI_WAVEFORMS_H
#include <stddef.h>
#include <stdint.h>

/* Temperature waveforms in centi-degC, one point per dt_s (default 0.01 s = 100 Hz). */
typedef struct { double t_s; int centi; } wf_point_t;
typedef struct { wf_point_t *pts; size_t n; } wf_t;

#define WF_DT_S 0.01

int  wf_steady(wf_t *w, int centi, double duration_s, double dt_s);
int  wf_ramp(wf_t *w, int c0, int c1, double duration_s, double dt_s);   /* first = c0, last = c1 */
int  wf_noisy(wf_t *w, int centi, int amp, double duration_s, uint32_t seed, double dt_s);
int  wf_spike(wf_t *w, int centi, int spike_centi, double at_s, double width_s,
              double duration_s, double dt_s);
/* steady heat cool hover disturb unplug; returns 0, or -1 for an unknown name / allocation failure */
int  wf_build(wf_t *w, const char *name);
void wf_free(wf_t *w);

#endif
