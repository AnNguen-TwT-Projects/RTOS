/* SPDX-License-Identifier: MIT */
#ifndef PI_BERT_H
#define PI_BERT_H
#include <stddef.h>
#include <stdint.h>

/* Bit-error-rate test: Pi sends known patterns, the STM32 echoes them back. */
#define BERT_MAX_SIZE 32

typedef struct {
    size_t frames_sent, frames_lost;
    uint64_t bits_compared, bit_errors;
    double ber;
} bert_stats_t;

/* out = count patterns of `size` bytes each; deterministic per seed; pattern 0 starts with 0xA5.
 * Returns 0, or -1 when size is not 1..32. */
int bert_make_patterns(uint8_t *out, uint32_t seed, size_t count, size_t size);

/* recv_len[i] < 0 means the frame was lost (not counted as bit errors). A short reply counts the
 * missing bytes as errors. */
void bert_stats(const uint8_t *sent, size_t count, size_t size,
                const uint8_t *recv, const int *recv_len, bert_stats_t *out);

typedef struct {
    int (*send_echo)(void *ctx, const uint8_t *payload, size_t len);                /* 0 = ok */
    int (*wait_echo)(void *ctx, int timeout_ms, uint8_t *buf, size_t *len);         /* 1 = got, 0 = timeout */
    void *ctx;
} bert_io_t;

/* sent/recv: count*size bytes; recv_len: count ints. Returns 0, or -1 on bad size or send error. */
int bert_run(const bert_io_t *io, size_t count, size_t size, uint32_t seed, int timeout_ms,
             uint8_t *sent, uint8_t *recv, int *recv_len);

#endif
