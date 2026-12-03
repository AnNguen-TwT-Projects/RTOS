/* SPDX-License-Identifier: MIT */
#ifndef PI_PLATFORM_H
#define PI_PLATFORM_H
/* Linux-only back ends for the injectable interfaces. Built on the Pi, not by the host tests. */
#include <stdint.h>
#include "clock.h"
#include "dac.h"
#include "link.h"
#include "runner.h"

void clock_linux_ops(clock_ops_t *out);                           /* CLOCK_MONOTONIC */
int  serial_linux_open(const char *port, serial_ops_t *out);      /* 115200 8N1 raw; 0 = ok */
int  i2c_linux_open(int bus_number, i2c_bus_t *out);              /* /dev/i2c-N; 0 = ok */
/* ALERT_OUT rising edges via the GPIO character device (uapi v2). chip e.g. "/dev/gpiochip0". */
int  gpio_linux_open(const char *chip, unsigned pin, gpio_ops_t *out);

#endif
