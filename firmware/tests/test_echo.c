/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "minitest.h"
#include "echo.h"
#include "frame.h"

static void test_echo_reply_same_payload(void) {
    frame_t in = { FRAME_CMD_ECHO, 3, {0xA5, 0x00, 0xFF} }, rep;
    echo_stats_t st = {0};
    CHECK(echo_handle(&in, &rep, &st));
    CHECK_EQ_INT(rep.type, FRAME_ECHO_REPLY);
    CHECK_EQ_INT(rep.len, 3);
    CHECK(memcmp(rep.payload, in.payload, 3) == 0);
    CHECK_EQ_INT(st.echoed, 1); CHECK_EQ_INT(st.rx_ok, 1);
}
static void test_echo_ignores_other_types(void) {
    frame_t in = { 0x10, 0, {0} }, rep;
    echo_stats_t st = {0};
    CHECK(!echo_handle(&in, &rep, &st));
    CHECK_EQ_INT(st.echoed, 0); CHECK_EQ_INT(st.rx_ok, 0); CHECK_EQ_INT(st.crc_errors, 0);
}
static void test_echo_payload_contains_sync_byte(void) {
    uint8_t p[] = {0xA5, 0xA5, 0xA5}, buf[40];
    size_t n = frame_encode(FRAME_CMD_ECHO, p, 3, buf);
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f; int got = 0;
    for (size_t i = 0; i < n; i++) if (frame_feed(&ps, buf[i], &f)) got++;
    CHECK_EQ_INT(got, 1);
    CHECK(f.len == 3 && memcmp(f.payload, p, 3) == 0);
}
static void test_crc_error_counted(void) {
    uint8_t p[] = {1, 2}, bad[40], good[40];
    size_t nb = frame_encode(FRAME_CMD_ECHO, p, 2, bad);
    size_t ng = frame_encode(FRAME_CMD_ECHO, p, 2, good);
    bad[nb - 1] ^= 0x55;
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f; int got = 0;
    for (size_t i = 0; i < nb; i++) if (frame_feed(&ps, bad[i], &f)) got++;
    CHECK_EQ_INT(got, 0); CHECK_EQ_INT(ps.crc_errors, 1);
    for (size_t i = 0; i < ng; i++) if (frame_feed(&ps, good[i], &f)) got++;
    CHECK_EQ_INT(got, 1); CHECK_EQ_INT(ps.crc_errors, 1);
}
static void test_garbage_not_counted_as_crc_error(void) {
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f;
    uint8_t junk[] = {0x00, 0x13, 0x77, 0xFE};
    for (size_t i = 0; i < sizeof junk; i++) frame_feed(&ps, junk[i], &f);
    CHECK_EQ_INT(ps.crc_errors, 0);
}
TEST_MAIN(RUN(test_echo_reply_same_payload); RUN(test_echo_ignores_other_types);
          RUN(test_echo_payload_contains_sync_byte); RUN(test_crc_error_counted);
          RUN(test_garbage_not_counted_as_crc_error);)
