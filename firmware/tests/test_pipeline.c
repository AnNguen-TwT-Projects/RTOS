/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "pipeline.h"

/* raw for a temperature in centi-degC: raw = centi/100*10mV /3.3V*4095 ~= centi*0.12409 */
static uint16_t raw_of(int centi) { return (uint16_t)((centi * 4095L + 16500) / 33000); }
static raw_sample_t rs(uint32_t seq, int centi) { raw_sample_t r = { seq, seq * 10000u, raw_of(centi) }; return r; }

static void test_steady_no_alarm(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o;
    for (uint32_t i = 0; i < 20; i++) { raw_sample_t r = rs(i, 2500); pipe_process(&p, &r, &o); }
    CHECK(!o.alert_rise); CHECK_EQ_INT(o.s.flags, 0);
    CHECK(o.s.temp_centi > 2450 && o.s.temp_centi < 2550);
}
static void test_alert_rise_once_with_t_cross(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o; int rises = 0; uint32_t tc = 0, seq = 0;
    for (int i = 0; i < 10; i++) { raw_sample_t r = rs(seq++, 2500); pipe_process(&p, &r, &o); }
    uint32_t first_hot = seq;
    for (int i = 0; i < 20; i++) {
        raw_sample_t r = rs(seq++, 6000); pipe_process(&p, &r, &o);
        if (o.alert_rise) { rises++; tc = o.t_cross_us; CHECK(o.s.flags & FLAG_ALARM); }
    }
    CHECK_EQ_INT(rises, 1);
    CHECK_EQ_INT(tc, first_hot * 10000u);               /* crossing is stamped on the first hot raw sample */
    CHECK(p.th.alarm);
}
static void test_alert_fall_with_hysteresis(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o; uint32_t seq = 0; int falls = 0;
    for (int i = 0; i < 20; i++) { raw_sample_t r = rs(seq++, 6000); pipe_process(&p, &r, &o); }
    for (int i = 0; i < 20; i++) { raw_sample_t r = rs(seq++, 4900); pipe_process(&p, &r, &o); falls += o.alert_fall; }
    CHECK_EQ_INT(falls, 0); CHECK(p.th.alarm);          /* 49 C is inside the hysteresis band */
    for (int i = 0; i < 20; i++) { raw_sample_t r = rs(seq++, 4000); pipe_process(&p, &r, &o); falls += o.alert_fall; }
    CHECK_EQ_INT(falls, 1); CHECK(!p.th.alarm);
}
static void test_single_spike_no_alarm_no_stale_cross(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o; uint32_t seq = 0;
    for (int i = 0; i < 10; i++) { raw_sample_t r = rs(seq++, 2500); pipe_process(&p, &r, &o); }
    raw_sample_t sp = rs(seq++, 9000); pipe_process(&p, &sp, &o); CHECK(!o.alert_rise);
    for (int i = 0; i < 12; i++) { raw_sample_t r = rs(seq++, 2500); pipe_process(&p, &r, &o); }
    uint32_t hot = seq; int rises = 0; uint32_t tc = 0;
    for (int i = 0; i < 20; i++) { raw_sample_t r = rs(seq++, 6000); pipe_process(&p, &r, &o); if (o.alert_rise) { rises++; tc = o.t_cross_us; } }
    CHECK_EQ_INT(rises, 1); CHECK_EQ_INT(tc, hot * 10000u);
}
static void test_fault_flags_and_holds_alarm(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o; uint32_t seq = 0;
    for (int i = 0; i < 20; i++) { raw_sample_t r = rs(seq++, 6000); pipe_process(&p, &r, &o); }
    raw_sample_t f = { seq, seq * 10000u, 0 }; pipe_process(&p, &f, &o);
    CHECK(o.s.flags & FLAG_SENSOR_FAULT); CHECK(o.s.flags & FLAG_ALARM); CHECK_EQ_INT(o.s.temp_centi, 0);
    CHECK(!o.alert_rise && !o.alert_fall);
}
static void test_fault_resets_filter(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o; uint32_t seq = 0;
    for (int i = 0; i < 10; i++) { raw_sample_t r = rs(seq++, 2500); pipe_process(&p, &r, &o); }
    raw_sample_t f = { seq, 0, 4095 }; pipe_process(&p, &f, &o); seq++;
    raw_sample_t r = rs(seq++, 3000); pipe_process(&p, &r, &o);
    CHECK(o.s.temp_centi > 2950 && o.s.temp_centi < 3050);   /* no memory of pre-fault samples */
}
static void test_overflow_flag_once(void) {
    pipe_t p; pipe_init(&p); pipe_out_t o; raw_sample_t r = rs(1, 2500);
    pipe_note_drop(&p); pipe_note_drop(&p);
    pipe_process(&p, &r, &o); CHECK(o.s.flags & FLAG_QUEUE_OVERFLOW); CHECK_EQ_INT(p.dropped, 2);
    pipe_process(&p, &r, &o); CHECK(!(o.s.flags & FLAG_QUEUE_OVERFLOW));
}
TEST_MAIN(RUN(test_steady_no_alarm); RUN(test_alert_rise_once_with_t_cross); RUN(test_alert_fall_with_hysteresis);
          RUN(test_single_spike_no_alarm_no_stale_cross); RUN(test_fault_flags_and_holds_alarm);
          RUN(test_fault_resets_filter); RUN(test_overflow_flag_once);)
