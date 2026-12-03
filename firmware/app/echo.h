/* SPDX-License-Identifier: MIT */
#ifndef ECHO_H
#define ECHO_H
#include <stdint.h>
#include <stdbool.h>
#include "frame.h"

#define FRAME_CMD_ECHO   0x16
#define FRAME_ECHO_REPLY 0x17

typedef struct { uint32_t rx_ok, crc_errors, echoed; } echo_stats_t;

/* true when in->type == FRAME_CMD_ECHO: fills reply with the same payload. */
bool echo_handle(const frame_t *in, frame_t *reply, echo_stats_t *st);

#endif
