/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "sample_log.h"
#include "fake_flash.h"

static sample_t mk(uint32_t i) {
    sample_t s = { i, i * 10, (int16_t)(2000 + (int)i), (uint8_t)(i & 7) };
    return s;
}
static int same(const sample_t *a, const sample_t *b) {
    return a->seq == b->seq && a->t_us == b->t_us &&
           a->temp_centi == b->temp_centi && a->flags == b->flags;
}

static void test_append_and_read(void) {
    fake_flash_reset();
    sl_t l; CHECK_EQ_INT(sl_init(&l, fake_flash_ops(), 2), 0);
    for (uint32_t i = 0; i < 10; i++) { sample_t s = mk(i); CHECK_EQ_INT(sl_append(&l, &s), 0); }
    CHECK_EQ_INT(sl_count(&l), 10);
    for (uint32_t i = 0; i < 10; i++) {
        sample_t o, e = mk(i);
        CHECK_EQ_INT(sl_read(&l, i, &o), 0); CHECK(same(&o, &e));
    }
    sample_t o; CHECK(sl_read(&l, 10, &o) != 0);
}
static void test_reinit_recovers(void) {
    fake_flash_reset();
    sl_t l; sl_init(&l, fake_flash_ops(), 2);
    for (uint32_t i = 0; i < 10; i++) { sample_t s = mk(i); sl_append(&l, &s); }
    sl_t l2; CHECK_EQ_INT(sl_init(&l2, fake_flash_ops(), 2), 0);
    CHECK_EQ_INT(sl_count(&l2), 10);
    CHECK_EQ_INT(l2.next_seq, 10);
    sample_t o, e = mk(9);
    sl_read(&l2, 9, &o); CHECK(same(&o, &e));
}
static void test_power_loss_mid_write(void) {
    fake_flash_reset();
    sl_t l; sl_init(&l, fake_flash_ops(), 2);
    for (uint32_t i = 0; i < 5; i++) { sample_t s = mk(i); sl_append(&l, &s); }
    fake_flash_fail_after(8);
    sample_t bad = mk(5);
    CHECK(sl_append(&l, &bad) != 0);
    sl_t l2; sl_init(&l2, fake_flash_ops(), 2);
    CHECK_EQ_INT(sl_count(&l2), 5);
    for (uint32_t i = 0; i < 5; i++) {
        sample_t o, e = mk(i); sl_read(&l2, i, &o); CHECK(same(&o, &e));
    }
    sample_t nxt = mk(5);
    CHECK_EQ_INT(sl_append(&l2, &nxt), 0);   /* must not reuse the torn slot */
    CHECK_EQ_INT(sl_count(&l2), 6);
    sample_t o; sl_read(&l2, 5, &o); CHECK(same(&o, &nxt));
}
static void test_wrap_overwrites_oldest(void) {
    fake_flash_reset();
    sl_t l; sl_init(&l, fake_flash_ops(), 2);
    for (uint32_t i = 0; i < 600; i++) { sample_t s = mk(i); CHECK_EQ_INT(sl_append(&l, &s), 0); }
    CHECK(sl_count(&l) <= 512);
    sample_t first, last, e = mk(599);
    sl_read(&l, 0, &first);
    sl_read(&l, sl_count(&l) - 1, &last);
    CHECK(first.seq > 0);
    CHECK(same(&last, &e));
    uint32_t prev = first.seq;
    for (uint32_t i = 1; i < sl_count(&l); i++) {
        sample_t o; sl_read(&l, i, &o); CHECK(o.seq > prev); prev = o.seq;
    }
}
static void test_corrupt_record_skipped(void) {
    fake_flash_reset();
    sl_t l; sl_init(&l, fake_flash_ops(), 2);
    for (uint32_t i = 0; i < 10; i++) { sample_t s = mk(i); sl_append(&l, &s); }
    fake_flash_data()[4 * 16 + 5] ^= 0x01;
    sl_t l2; sl_init(&l2, fake_flash_ops(), 2);
    CHECK_EQ_INT(sl_count(&l2), 9);
    for (uint32_t i = 0; i < 9; i++) {
        sample_t o, e = mk(i < 4 ? i : i + 1);
        sl_read(&l2, i, &o); CHECK(same(&o, &e));
    }
}
static void test_uninitialised_log_refuses(void) {   /* flash init failed at boot */
    sl_t l = {0}; sample_t s = mk(1), o;
    CHECK(sl_append(&l, &s) != 0);
    CHECK(sl_read(&l, 0, &o) != 0);
    CHECK_EQ_INT(sl_count(&l), 0);
}

TEST_MAIN(RUN(test_append_and_read); RUN(test_reinit_recovers); RUN(test_uninitialised_log_refuses);
          RUN(test_power_loss_mid_write); RUN(test_wrap_overwrites_oldest);
          RUN(test_corrupt_record_skipped);)
