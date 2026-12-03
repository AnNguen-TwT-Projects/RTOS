/* SPDX-License-Identifier: MIT */
#include <stdlib.h>
#include <string.h>
#include "minitest.h"
#include "bert.h"
#include "echo.h"
#include "fakes.h"

static void test_patterns_deterministic(void) {
    uint8_t a[80], b[80], c[80];
    CHECK_EQ_INT(bert_make_patterns(a, 1, 10, 8), 0);
    bert_make_patterns(b, 1, 10, 8); bert_make_patterns(c, 2, 10, 8);
    CHECK(memcmp(a, b, 80) == 0); CHECK(memcmp(a, c, 80) != 0);
    CHECK_EQ_INT(a[0], 0xA5);
    CHECK(bert_make_patterns(a, 1, 1, 0) != 0); CHECK(bert_make_patterns(a, 1, 1, 33) != 0);
}
static void test_stats_clean(void) {
    uint8_t s[] = {1, 2, 0xFF}; int len[] = {2, 1};   /* two frames of size... use size 3 below */
    (void)len;
    uint8_t sent[6] = {1, 2, 3, 4, 5, 6}; int rl[2] = {3, 3};
    bert_stats_t st; bert_stats(sent, 2, 3, sent, rl, &st);
    CHECK_EQ_INT(st.bit_errors, 0); CHECK(st.ber == 0.0); CHECK_EQ_INT(st.bits_compared, 48);
    (void)s;
}
static void test_stats_bit_flip(void) {
    uint8_t sent[1] = {0x00}, recv[1] = {0x03}; int rl[1] = {1};
    bert_stats_t st; bert_stats(sent, 1, 1, recv, rl, &st);
    CHECK_EQ_INT(st.bit_errors, 2);
}
static void test_stats_lost_not_counted_as_bit_errors(void) {
    uint8_t sent[2] = {0, 0}, recv[2] = {0, 0}; int rl[2] = {-1, 1};
    bert_stats_t st; bert_stats(sent, 2, 1, recv, rl, &st);
    CHECK_EQ_INT(st.frames_lost, 1); CHECK_EQ_INT(st.bit_errors, 0); CHECK_EQ_INT(st.bits_compared, 8);
}
static void test_stats_short_reply_counts_missing_bytes(void) {
    uint8_t sent[2] = {0x11, 0x22}, recv[2] = {0x11, 0}; int rl[1] = {1};
    bert_stats_t st; bert_stats(sent, 1, 2, recv, rl, &st);
    CHECK_EQ_INT(st.bit_errors, 8);
}
static void test_stats_empty(void) {
    bert_stats_t st; bert_stats(NULL, 0, 8, NULL, NULL, &st);
    CHECK(st.ber == 0.0); CHECK_EQ_INT(st.frames_sent, 0);
}

typedef struct { uint8_t last[32]; size_t len; int silent; } echo_ctx_t;
static int io_send(void *c, const uint8_t *p, size_t n) { echo_ctx_t *e = c; memcpy(e->last, p, n); e->len = n; return 0; }
static int io_wait(void *c, int t, uint8_t *buf, size_t *len) {
    (void)t; echo_ctx_t *e = c;
    if (e->silent) return 0;
    memcpy(buf, e->last, e->len); *len = e->len; return 1;
}
static void test_run_bert_with_fake_io(void) {
    uint8_t sent[40], recv[40]; int rl[5];
    echo_ctx_t e = {{0}, 0, 0}; bert_io_t io = { io_send, io_wait, &e };
    CHECK_EQ_INT(bert_run(&io, 5, 8, 3, 100, sent, recv, rl), 0);
    CHECK(memcmp(sent, recv, 40) == 0);
    e.silent = 1;
    CHECK_EQ_INT(bert_run(&io, 5, 8, 3, 100, sent, recv, rl), 0);
    for (int i = 0; i < 5; i++) CHECK_EQ_INT(rl[i], -1);
}

/* ---- link: echo and SAMPLE decoding through the real frame parser ---- */
static void test_link_wait_echo_and_sample(void) {
    fserial_t s; memset(&s, 0, sizeof s);
    uint8_t sample[11] = {7, 0, 0, 0, 0x70, 0x11, 0x01, 0, 0xCE, 0x09, 1};  /* seq 7, t 70000, 2510, flags 1 */
    uint8_t echo[2] = {0xA5, 0x00};
    fser_put_frame(&s, FRAME_SAMPLE, sample, 11);
    fser_put_frame(&s, FRAME_ECHO_REPLY, echo, 2);
    fclock_t c = {0}; link_t *l = calloc(1, sizeof *l);
    link_init(l, &(serial_ops_t){fser_write, fser_read, &s}, &(clock_ops_t){fclk_now, fclk_sleep, &c});
    uint8_t buf[32]; size_t len = 0;
    CHECK(link_wait_echo(l, 500, buf, &len));
    CHECK_EQ_INT(len, 2); CHECK_EQ_INT(buf[0], 0xA5);
    free(l);

    fserial_t s2; memset(&s2, 0, sizeof s2);
    fser_put_frame(&s2, FRAME_SAMPLE, sample, 11);
    l = calloc(1, sizeof *l);
    link_init(l, &(serial_ops_t){fser_write, fser_read, &s2}, &(clock_ops_t){fclk_now, fclk_sleep, &c});
    item_t it;
    CHECK(link_next(l, 500, &it));
    CHECK_EQ_INT(it.kind, ITEM_SAMPLE); CHECK_EQ_INT(it.seq, 7); CHECK_EQ_INT(it.t_us, 70000);
    CHECK_EQ_INT(it.temp_centi, 2510); CHECK_EQ_INT(it.flags, 1);
    free(l);
}
static void test_link_timeout_and_send(void) {
    fserial_t s; memset(&s, 0, sizeof s);
    fclock_t c = {0}; link_t *l = calloc(1, sizeof *l);
    link_init(l, &(serial_ops_t){fser_write, fser_read, &s}, &(clock_ops_t){fclk_now, fclk_sleep, &c});
    CHECK_EQ_INT(link_send(l, FRAME_CMD_START, NULL, 0), 0);
    uint8_t exp[8]; size_t n = frame_encode(FRAME_CMD_START, NULL, 0, exp);
    CHECK(s.tx_len == n && memcmp(s.tx, exp, n) == 0);
    uint8_t buf[32]; size_t len;
    CHECK(!link_wait_echo(l, 20, buf, &len));
    CHECK(c.now >= 20 * 1000000LL);
    free(l);
}
TEST_MAIN(RUN(test_patterns_deterministic); RUN(test_stats_clean); RUN(test_stats_bit_flip);
          RUN(test_stats_lost_not_counted_as_bit_errors); RUN(test_stats_short_reply_counts_missing_bytes);
          RUN(test_stats_empty); RUN(test_run_bert_with_fake_io);
          RUN(test_link_wait_echo_and_sample); RUN(test_link_timeout_and_send);)
