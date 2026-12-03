/* SPDX-License-Identifier: MIT */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/i2c-dev.h>
#include "platform.h"

static int fd = -1;

/* SMBus-style block write: [cmd, data...] to a 7-bit address. A NACK makes write() fail. */
static int write_block(void *ctx, uint8_t addr, uint8_t cmd, const uint8_t *data, size_t len) {
    (void)ctx;
    uint8_t buf[33];
    if (len > 32) return -1;
    if (ioctl(fd, I2C_SLAVE, addr) < 0) return -1;
    buf[0] = cmd;
    memcpy(buf + 1, data, len);
    return write(fd, buf, len + 1) == (ssize_t)(len + 1) ? 0 : -1;
}

int i2c_linux_open(int bus_number, i2c_bus_t *out) {
    char path[32];
    snprintf(path, sizeof path, "/dev/i2c-%d", bus_number);
    fd = open(path, O_RDWR);
    if (fd < 0) return -1;
    out->write_block = write_block;
    out->ctx = NULL;
    return 0;
}
