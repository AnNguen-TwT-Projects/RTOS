/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include "platform.h"

static int fd = -1;

static int s_write(void *ctx, const uint8_t *buf, size_t n) {
    (void)ctx;
    while (n) {
        ssize_t w = write(fd, buf, n);
        if (w < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            return -1;
        }
        buf += w; n -= (size_t)w;
    }
    return 0;
}

static int s_read(void *ctx, uint8_t *buf, size_t max, int timeout_ms) {
    (void)ctx;
    struct pollfd p = { fd, POLLIN, 0 };
    if (poll(&p, 1, timeout_ms) <= 0) return 0;
    ssize_t n = read(fd, buf, max);
    return n < 0 ? 0 : (int)n;
}

int serial_linux_open(const char *port, serial_ops_t *out) {
    fd = open(port, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;
    struct termios t;
    if (tcgetattr(fd, &t)) return -1;
    cfmakeraw(&t);
    cfsetispeed(&t, B115200);
    cfsetospeed(&t, B115200);
    t.c_cflag |= CLOCAL | CREAD;
    t.c_cflag &= ~(tcflag_t)(CSTOPB | PARENB | CRTSCTS);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &t)) return -1;
    tcflush(fd, TCIOFLUSH);
    out->write = s_write; out->read = s_read; out->ctx = NULL;
    return 0;
}
