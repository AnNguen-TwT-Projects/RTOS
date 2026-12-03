/* SPDX-License-Identifier: MIT */
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/gpio.h>
#include "platform.h"

#define MAX_EDGES 256

static int line_fd = -1;
static int64_t edges[MAX_EDGES];
static size_t n_edges;

/* Move pending kernel events into edges[]. Event timestamps are CLOCK_MONOTONIC, the same clock
 * as clock_linux.c, so they compare directly with link rx_ns. */
static void pump(void) {
    struct gpio_v2_line_event ev;
    while (read(line_fd, &ev, sizeof ev) == (ssize_t)sizeof ev)
        if (ev.id == GPIO_V2_LINE_EVENT_RISING_EDGE && n_edges < MAX_EDGES)
            edges[n_edges++] = (int64_t)ev.timestamp_ns;
}

static void g_clear(void *ctx) { (void)ctx; pump(); n_edges = 0; }

static size_t g_edges(void *ctx, int64_t *out, size_t max) {
    (void)ctx;
    pump();
    size_t k = n_edges < max ? n_edges : max;
    memcpy(out, edges, k * sizeof *out);
    return k;
}

int gpio_linux_open(const char *chip, unsigned pin, gpio_ops_t *out) {
    int cfd = open(chip, O_RDONLY | O_CLOEXEC);
    if (cfd < 0) return -1;
    struct gpio_v2_line_request req;
    memset(&req, 0, sizeof req);
    req.offsets[0] = pin;
    req.num_lines = 1;
    strncpy(req.consumer, "hil-alert", sizeof req.consumer - 1);
    req.config.flags = GPIO_V2_LINE_FLAG_INPUT | GPIO_V2_LINE_FLAG_EDGE_RISING;
    int rc = ioctl(cfd, GPIO_V2_GET_LINE_IOCTL, &req);
    close(cfd);
    if (rc < 0) return -1;
    line_fd = req.fd;
    fcntl(line_fd, F_SETFL, fcntl(line_fd, F_GETFL) | O_NONBLOCK);
    out->clear = g_clear; out->rising_edges = g_edges; out->ctx = NULL;
    return 0;
}
