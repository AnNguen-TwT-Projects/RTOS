/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "frame.h"

uint8_t crc8(const uint8_t *data, size_t n) {
    uint8_t c = 0;
    for (size_t i = 0; i < n; i++) {
        c ^= data[i];
        for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

size_t frame_encode(uint8_t type, const uint8_t *payload, uint8_t len, uint8_t *out) {
    if (len > FRAME_MAX_PAYLOAD) return 0;
    out[0] = FRAME_SYNC; out[1] = type; out[2] = len;
    if (len) memcpy(out + 3, payload, len);
    out[3 + len] = crc8(out + 1, (size_t)len + 2);
    return (size_t)len + 4;
}

void frame_parser_init(frame_parser_t *p) {
    memset(p, 0, sizeof *p);
    p->state = FP_SYNC;
}

/* Returns 1 = frame done, 0 = continue, -1 = candidate failed (needs replay). */
static int step(frame_parser_t *p, uint8_t byte, frame_t *out) {
    if (p->state == FP_SYNC) {
        if (byte == FRAME_SYNC) { p->raw[0] = byte; p->rawlen = 1; p->state = FP_TYPE; }
        return 0;
    }
    p->raw[p->rawlen++] = byte;
    switch (p->state) {
    case FP_TYPE: p->type = byte; p->state = FP_LEN; return 0;
    case FP_LEN:
        if (byte > FRAME_MAX_PAYLOAD) return -1;
        p->len = byte; p->idx = 0;
        p->state = byte ? FP_PAYLOAD : FP_CRC;
        return 0;
    case FP_PAYLOAD:
        p->buf[p->idx++] = byte;
        if (p->idx == p->len) p->state = FP_CRC;
        return 0;
    default: { /* FP_CRC */
        uint8_t tmp[FRAME_MAX_PAYLOAD + 2];
        tmp[0] = p->type; tmp[1] = p->len;
        memcpy(tmp + 2, p->buf, p->len);
        if (crc8(tmp, (size_t)p->len + 2) != byte) {
            if (!p->replay) p->crc_errors++;
            return -1;
        }
        out->type = p->type; out->len = p->len;
        memcpy(out->payload, p->buf, p->len);
        p->state = FP_SYNC; p->rawlen = 0;
        return 1;
    }
    }
}

bool frame_feed(frame_parser_t *p, uint8_t byte, frame_t *out) {
    int r = step(p, byte, out);
    if (r >= 0) return r == 1;
    /* Candidate failed: drop its sync byte and replay the rest to find a real frame. */
    uint8_t tmp[FRAME_RAW_MAX];
    uint8_t n = (uint8_t)(p->rawlen - 1);
    memcpy(tmp, p->raw + 1, n);
    p->state = FP_SYNC; p->rawlen = 0;
    p->replay++;
    bool got = false;
    for (uint8_t i = 0; i < n && !got; i++) got = frame_feed(p, tmp[i], out);
    p->replay--;
    return got;
}
