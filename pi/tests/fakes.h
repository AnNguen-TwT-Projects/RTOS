/* SPDX-License-Identifier: MIT */
#ifndef PI_FAKES_H
#define PI_FAKES_H
#include <string.h>
#include "clock.h"
#include "frame.h"
#include "link.h"

/* ---- virtual clock: sleep just advances time ---- */
typedef struct { int64_t now; } fclock_t;
static inline int64_t fclk_now(void *c) { return ((fclock_t *)c)->now; }
static inline void fclk_sleep(void *c, int ms) { ((fclock_t *)c)->now += (int64_t)ms * 1000000; }
static inline clock_ops_t fclk_ops(fclock_t *c) {
    clock_ops_t o = { fclk_now, fclk_sleep, c };
    return o;
}

/* ---- fake serial: preloaded rx bytes, or one fresh SAMPLE frame per read when auto_sample ---- */
typedef struct {
    uint8_t rx[8192]; size_t rx_len, rx_pos;
    uint8_t tx[8192]; size_t tx_len;
    int auto_sample; uint32_t seq; int16_t temp_centi;
} fserial_t;

static inline void fser_put(fserial_t *s, const uint8_t *b, size_t n) {
    memcpy(s->rx + s->rx_len, b, n); s->rx_len += n;
}
static inline void fser_put_frame(fserial_t *s, uint8_t type, const uint8_t *p, uint8_t len) {
    uint8_t f[FRAME_MAX_PAYLOAD + 4];
    size_t n = frame_encode(type, p, len, f);
    fser_put(s, f, n);
}
static inline int fser_write(void *c, const uint8_t *b, size_t n) {
    fserial_t *s = c; memcpy(s->tx + s->tx_len, b, n); s->tx_len += n; return 0;
}
static inline int fser_read(void *c, uint8_t *buf, size_t max, int timeout_ms) {
    (void)timeout_ms;
    fserial_t *s = c;
    if (s->auto_sample) {
        uint8_t p[11], f[16];
        s->seq++;
        uint32_t t = s->seq * 10000u;
        for (int i = 0; i < 4; i++) { p[i] = (uint8_t)(s->seq >> (8 * i)); p[4 + i] = (uint8_t)(t >> (8 * i)); }
        p[8] = (uint8_t)((uint16_t)s->temp_centi & 0xFF); p[9] = (uint8_t)((uint16_t)s->temp_centi >> 8);
        p[10] = 0;
        size_t n = frame_encode(FRAME_SAMPLE, p, 11, f);
        if (n > max) n = max;
        memcpy(buf, f, n);
        return (int)n;
    }
    size_t n = s->rx_len - s->rx_pos;
    if (n > max) n = max;
    memcpy(buf, s->rx + s->rx_pos, n);
    s->rx_pos += n;
    return (int)n;
}
static inline serial_ops_t fser_ops(fserial_t *s) {
    serial_ops_t o = { fser_write, fser_read, s };
    return o;
}

#endif
