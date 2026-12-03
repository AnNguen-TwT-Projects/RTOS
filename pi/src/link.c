/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "echo.h"
#include "link.h"

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static int16_t le16s(const uint8_t *p) { return (int16_t)(uint16_t)(p[0] | p[1] << 8); }

void link_init(link_t *l, const serial_ops_t *ser, const clock_ops_t *clk) {
    memset(l, 0, sizeof *l);
    l->ser = *ser;
    l->clk = *clk;
    frame_parser_init(&l->parser);
}

static void push(link_t *l, const item_t *it) {
    if (l->count == LINK_QMAX) { l->overflow++; return; }
    l->q[(l->head + l->count) % LINK_QMAX] = *it;
    l->count++;
}

static int pop(link_t *l, item_t *out) {
    if (!l->count) return 0;
    *out = l->q[l->head];
    l->head = (l->head + 1) % LINK_QMAX;
    l->count--;
    return 1;
}

static void decode(link_t *l, const frame_t *f) {
    item_t it;
    memset(&it, 0, sizeof it);
    it.rx_ns = clk_now(&l->clk);
    if ((f->type == FRAME_SAMPLE || f->type == FRAME_LOG_RECORD) && f->len == 11) {
        it.kind = f->type == FRAME_SAMPLE ? ITEM_SAMPLE : ITEM_LOG;
        it.seq = le32(f->payload); it.t_us = le32(f->payload + 4);
        it.temp_centi = le16s(f->payload + 8); it.flags = f->payload[10];
    } else if (f->type == FRAME_ALERT && f->len == 10) {
        it.kind = ITEM_ALERT;
        it.t_cross_us = le32(f->payload); it.t_alert_us = le32(f->payload + 4);
        it.temp_centi = le16s(f->payload + 8);
    } else if (f->type == FRAME_ECHO_REPLY) {
        it.kind = ITEM_ECHO;
        it.echo_len = f->len;
        memcpy(it.echo, f->payload, f->len);
    } else {
        return;
    }
    push(l, &it);
}

static size_t fill(link_t *l, int timeout_ms) {
    uint8_t buf[64];
    int n = l->ser.read(l->ser.ctx, buf, sizeof buf, timeout_ms);
    if (n <= 0) return 0;
    for (int i = 0; i < n; i++) {
        frame_t f;
        if (frame_feed(&l->parser, buf[i], &f)) decode(l, &f);
    }
    return (size_t)n;
}

int link_send(link_t *l, uint8_t type, const uint8_t *payload, uint8_t len) {
    uint8_t out[FRAME_MAX_PAYLOAD + 4];
    size_t n = frame_encode(type, payload, len, out);
    if (!n) return -1;
    return l->ser.write(l->ser.ctx, out, n);
}

size_t link_poll(link_t *l, item_t *out, size_t max) {
    fill(l, 0);
    size_t k = 0;
    while (k < max && pop(l, &out[k])) k++;
    return k;
}

int link_next(link_t *l, int timeout_ms, item_t *out) {
    int64_t deadline = clk_now(&l->clk) + (int64_t)timeout_ms * 1000000;
    for (;;) {
        if (pop(l, out)) return 1;
        if (clk_now(&l->clk) >= deadline) return 0;
        if (fill(l, 1) == 0) l->clk.sleep_ms(l->clk.ctx, 1);
    }
}

int link_wait_echo(link_t *l, int timeout_ms, uint8_t *buf, size_t *len) {
    int64_t deadline = clk_now(&l->clk) + (int64_t)timeout_ms * 1000000;
    for (;;) {
        int64_t left = (deadline - clk_now(&l->clk)) / 1000000;
        if (left <= 0) return 0;
        item_t it;
        if (!link_next(l, (int)left, &it)) return 0;
        if (it.kind == ITEM_ECHO) {
            memcpy(buf, it.echo, it.echo_len);
            *len = it.echo_len;
            return 1;
        }
    }
}

uint32_t link_crc_errors(const link_t *l) { return l->parser.crc_errors; }
