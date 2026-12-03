/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "echo.h"

bool echo_handle(const frame_t *in, frame_t *reply, echo_stats_t *st) {
    if (in->type != FRAME_CMD_ECHO) return false;
    reply->type = FRAME_ECHO_REPLY;
    reply->len = in->len;
    memcpy(reply->payload, in->payload, in->len);
    st->rx_ok++;
    st->echoed++;
    return true;
}
