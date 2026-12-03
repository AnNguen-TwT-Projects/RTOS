/* SPDX-License-Identifier: MIT */
#ifndef PI_LINK_H
#define PI_LINK_H
#include <stddef.h>
#include <stdint.h>
#include "clock.h"
#include "frame.h"      /* shared with the firmware: firmware/app/frame.h */

typedef struct {
    int (*write)(void *ctx, const uint8_t *buf, size_t len);                /* returns 0 on success */
    int (*read)(void *ctx, uint8_t *buf, size_t max, int timeout_ms);       /* bytes read, 0 = none */
    void *ctx;
} serial_ops_t;

typedef enum { ITEM_NONE = 0, ITEM_SAMPLE, ITEM_ALERT, ITEM_LOG, ITEM_ECHO } item_kind_t;

typedef struct {
    item_kind_t kind;
    uint32_t seq, t_us;              /* SAMPLE / LOG */
    int16_t temp_centi;
    uint8_t flags;
    uint32_t t_cross_us, t_alert_us; /* ALERT */
    int64_t rx_ns;                   /* Pi monotonic time the frame arrived */
    uint8_t echo[FRAME_MAX_PAYLOAD]; /* ECHO */
    uint8_t echo_len;
} item_t;

#define LINK_QMAX 1024

typedef struct {
    serial_ops_t ser;
    clock_ops_t clk;
    frame_parser_t parser;
    item_t q[LINK_QMAX];
    size_t head, count;
    uint32_t overflow;               /* items dropped because the queue was full (never silent) */
} link_t;

void link_init(link_t *l, const serial_ops_t *ser, const clock_ops_t *clk);
int  link_send(link_t *l, uint8_t type, const uint8_t *payload, uint8_t len);   /* 0 = ok */
/* Read what is available now; copy up to max parsed items into out; returns the count. */
size_t link_poll(link_t *l, item_t *out, size_t max);
/* Next parsed item within timeout_ms; 1 = got one, 0 = timeout. */
int  link_next(link_t *l, int timeout_ms, item_t *out);
/* Payload of the next ECHO reply (other frames discarded); 1 = got, 0 = timeout. */
int  link_wait_echo(link_t *l, int timeout_ms, uint8_t *buf, size_t *len);
uint32_t link_crc_errors(const link_t *l);

#endif
