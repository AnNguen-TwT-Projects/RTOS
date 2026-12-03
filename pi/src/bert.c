/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "bert.h"

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

int bert_make_patterns(uint8_t *out, uint32_t seed, size_t count, size_t size) {
    if (size < 1 || size > BERT_MAX_SIZE) return -1;
    uint32_t s = seed * 2654435761u + 0x9E3779B9u;
    if (s == 0) s = 1;
    for (size_t i = 0; i < count * size; i++) out[i] = (uint8_t)(xorshift(&s) >> 8);
    if (count) out[0] = 0xA5;     /* always put the sync byte inside a payload */
    return 0;
}

static unsigned popcount8(uint8_t v) {
    unsigned c = 0;
    while (v) { c += v & 1u; v >>= 1; }
    return c;
}

void bert_stats(const uint8_t *sent, size_t count, size_t size,
                const uint8_t *recv, const int *recv_len, bert_stats_t *out) {
    memset(out, 0, sizeof *out);
    out->frames_sent = count;
    for (size_t i = 0; i < count; i++) {
        if (recv_len[i] < 0) { out->frames_lost++; continue; }
        size_t n = (size_t)recv_len[i] < size ? (size_t)recv_len[i] : size;
        out->bits_compared += 8u * size;
        for (size_t k = 0; k < n; k++)
            out->bit_errors += popcount8((uint8_t)(sent[i * size + k] ^ recv[i * size + k]));
        out->bit_errors += 8u * (size - n);
    }
    out->ber = out->bits_compared ? (double)out->bit_errors / (double)out->bits_compared : 0.0;
}

int bert_run(const bert_io_t *io, size_t count, size_t size, uint32_t seed, int timeout_ms,
             uint8_t *sent, uint8_t *recv, int *recv_len) {
    if (bert_make_patterns(sent, seed, count, size)) return -1;
    for (size_t i = 0; i < count; i++) {
        uint8_t buf[BERT_MAX_SIZE]; size_t len = 0;
        if (io->send_echo(io->ctx, sent + i * size, size)) return -1;
        if (io->wait_echo(io->ctx, timeout_ms, buf, &len)) {
            if (len > size) len = size;
            memset(recv + i * size, 0, size);
            memcpy(recv + i * size, buf, len);
            recv_len[i] = (int)len;
        } else {
            recv_len[i] = -1;
        }
    }
    return 0;
}
