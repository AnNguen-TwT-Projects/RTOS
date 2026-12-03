/* SPDX-License-Identifier: MIT */
#ifndef PI_CLOCK_H
#define PI_CLOCK_H
#include <stdint.h>

/* Injectable clock so scenarios and timeouts can be tested without real time. */
typedef struct {
    int64_t (*now_ns)(void *ctx);
    void (*sleep_ms)(void *ctx, int ms);
    void *ctx;
} clock_ops_t;

static inline int64_t clk_now(const clock_ops_t *c) { return c->now_ns(c->ctx); }

#endif
