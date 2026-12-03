/* SPDX-License-Identifier: MIT */
#include <time.h>
#include "platform.h"

static int64_t now_ns(void *ctx) {
    (void)ctx;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void sleep_ms(void *ctx, int ms) {
    (void)ctx;
    if (ms <= 0) return;
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

void clock_linux_ops(clock_ops_t *out) {
    out->now_ns = now_ns;
    out->sleep_ms = sleep_ms;
    out->ctx = NULL;
}
