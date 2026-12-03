/* SPDX-License-Identifier: MIT */
#ifndef PROFILE_H
#define PROFILE_H
#include <stdint.h>
#include <stdbool.h>

/* Execution-time statistics in CPU cycles (DWT CYCCNT). */
typedef struct { uint32_t min, max, n; uint64_t sum; } prof_t;
void     prof_init(prof_t *p);
void     prof_add(prof_t *p, uint32_t cycles);     /* wrap-safe differences are the caller's job */
uint32_t prof_mean(const prof_t *p);
static inline uint32_t prof_elapsed(uint32_t start, uint32_t end) { return end - start; } /* wrap-safe */

/* Rate-monotonic analysis. Tasks must be ordered highest priority (shortest period) first. */
typedef struct { uint32_t c_us, t_us, b_us; } rma_task_t;   /* worst-case exec, period, blocking */
#define RMA_MAX_TASKS 8
double rma_bound(unsigned n);                                /* n(2^(1/n)-1), n in 1..8 else 0 */
double rma_utilization(const rma_task_t *t, unsigned n);     /* sum C/T */
/* Extended test: for each i, sum_{j<=i} Cj/Tj + Bi/Ti <= i(2^(1/i)-1). Returns true if all pass;
 * if slack != NULL, slack[i] = bound - lhs (negative = violated). */
bool rma_check(const rma_task_t *t, unsigned n, double *slack);

#endif
