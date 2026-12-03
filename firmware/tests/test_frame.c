/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "minitest.h"
#include "frame.h"

static void test_crc8_check(void) {
    CHECK_EQ_INT(crc8((const uint8_t *)"123456789", 9), 0xF4);
}
static void test_encode_vector(void) {
    uint8_t p[] = {0x12, 0x34}, out[40];
    const uint8_t exp[] = {0xA5, 0x01, 0x02, 0x12, 0x34, 0x31};
    CHECK_EQ_INT(frame_encode(0x01, p, 2, out), 6);
    CHECK(memcmp(out, exp, 6) == 0);
}
static void test_roundtrip(void) {
    uint8_t p[] = {1, 2, 3, 4, 5}, out[40];
    size_t n = frame_encode(0x02, p, 5, out);
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f; int got = 0;
    for (size_t i = 0; i < n; i++) if (frame_feed(&ps, out[i], &f)) got++;
    CHECK_EQ_INT(got, 1);
    CHECK_EQ_INT(f.type, 0x02); CHECK_EQ_INT(f.len, 5);
    CHECK(memcmp(f.payload, p, 5) == 0);
}
static void test_resync_after_garbage(void) {
    uint8_t good[40], p[] = {0x12, 0x34};
    size_t n = frame_encode(0x01, p, 2, good);
    /* garbage incl. a fake 0xA5 whose bogus length would swallow the real frame */
    uint8_t junk[] = {0x00, 0x13, 0xA5, 0x01, 0x05, 0x77, 0x99, 0xFE, 0x01, 0x02,
                      0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C};
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f; int got = 0;
    for (size_t i = 0; i < sizeof junk; i++) if (frame_feed(&ps, junk[i], &f)) got++;
    for (size_t i = 0; i < n; i++) if (frame_feed(&ps, good[i], &f)) got++;
    CHECK_EQ_INT(got, 1);
    CHECK_EQ_INT(f.type, 0x01);
    CHECK(f.len == 2 && f.payload[0] == 0x12 && f.payload[1] == 0x34);
}
static void test_fake_sync_swallowing_real_frame(void) {
    uint8_t good[40], p[] = {0x12, 0x34};
    size_t n = frame_encode(0x01, p, 2, good);
    uint8_t fake[] = {0xA5, 0x01, 0x05};   /* claims 5 payload bytes */
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f; int got = 0;
    for (size_t i = 0; i < sizeof fake; i++) frame_feed(&ps, fake[i], &f);
    for (size_t i = 0; i < n; i++) if (frame_feed(&ps, good[i], &f)) got++;
    CHECK_EQ_INT(got, 1);
}
static void test_bad_crc_dropped_next_ok(void) {
    uint8_t a[40], b[40], p[] = {9, 8};
    size_t na = frame_encode(0x01, p, 2, a), nb = frame_encode(0x02, p, 2, b);
    a[na - 1] ^= 0xFF;
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f; int got = 0, last = -1;
    for (size_t i = 0; i < na; i++) if (frame_feed(&ps, a[i], &f)) got++;
    CHECK_EQ_INT(got, 0);
    for (size_t i = 0; i < nb; i++) if (frame_feed(&ps, b[i], &f)) { got++; last = f.type; }
    CHECK_EQ_INT(got, 1); CHECK_EQ_INT(last, 0x02);
}
static void test_oversize_len_rejected(void) {
    frame_parser_t ps; frame_parser_init(&ps);
    frame_t f;
    CHECK(!frame_feed(&ps, 0xA5, &f));
    CHECK(!frame_feed(&ps, 0x01, &f));
    CHECK(!frame_feed(&ps, 0xFF, &f));
    CHECK_EQ_INT(ps.state, 0);
    uint8_t good[40]; size_t n = frame_encode(0x03, NULL, 0, good);
    int got = 0;
    for (size_t i = 0; i < n; i++) if (frame_feed(&ps, good[i], &f)) got++;
    CHECK_EQ_INT(got, 1);
}
static void test_encode_oversize_returns_zero(void) {
    uint8_t p[33] = {0}, out[64];
    CHECK_EQ_INT(frame_encode(0x01, p, 33, out), 0);
}
TEST_MAIN(RUN(test_crc8_check); RUN(test_encode_vector); RUN(test_roundtrip);
          RUN(test_resync_after_garbage); RUN(test_fake_sync_swallowing_real_frame);
          RUN(test_bad_crc_dropped_next_ok); RUN(test_oversize_len_rejected);
          RUN(test_encode_oversize_returns_zero);)
