/* SPDX-License-Identifier: MIT */
#include "profile.h"

void prof_init(prof_t *p) { p->min = 0xFFFFFFFFu; p->max = 0; p->n = 0; p->sum = 0; }
void prof_add(prof_t *p, uint32_t c) {
    if (c < p->min) p->min = c;
    if (c > p->max) p->max = c;
    p->n++; p->sum += c;
}
uint32_t prof_mean(const prof_t *p) { return p->n ? (uint32_t)(p->sum / p->n) : 0; }

/* n(2^(1/n)-1), precomputed so the target needs no libm */
static const double BOUND[RMA_MAX_TASKS + 1] = {
    0, 1.0, 0.8284271247, 0.7797631497, 0.7568284600, 0.7434917750, 0.7347722899, 0.7286265957, 0.7240618613
};
double rma_bound(unsigned n) { return (n >= 1 && n <= RMA_MAX_TASKS) ? BOUND[n] : 0.0; }
double rma_utilization(const rma_task_t *t, unsigned n) {
    double u = 0; for (unsigned i = 0; i < n; i++) u += (double)t[i].c_us / t[i].t_us; return u;
}
bool rma_check(const rma_task_t *t, unsigned n, double *slack) {
    bool ok = true; double u = 0;
    for (unsigned i = 0; i < n && i < RMA_MAX_TASKS; i++) {
        u += (double)t[i].c_us / t[i].t_us;
        double s = rma_bound(i + 1) - (u + (double)t[i].b_us / t[i].t_us);
        if (slack) slack[i] = s;
        if (s < 0) ok = false;
    }
    return ok;
}
