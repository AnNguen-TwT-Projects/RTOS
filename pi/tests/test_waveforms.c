/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "minitest.h"
#include "waveforms.h"

static void test_steady_length(void) {
    wf_t w; CHECK_EQ_INT(wf_steady(&w, 2500, 1.0, 0.01), 0);
    CHECK_EQ_INT(w.n, 100);
    int ok = 1; for (size_t i = 0; i < w.n; i++) ok &= w.pts[i].centi == 2500;
    CHECK(ok); wf_free(&w);
}
static void test_ramp_endpoints(void) {
    wf_t w; wf_ramp(&w, 2500, 6000, 1.0, 0.01);
    CHECK_EQ_INT(w.pts[0].centi, 2500); CHECK_EQ_INT(w.pts[w.n - 1].centi, 6000);
    int mono = 1; for (size_t i = 1; i < w.n; i++) mono &= w.pts[i].centi >= w.pts[i - 1].centi;
    CHECK(mono); wf_free(&w);
}
static void test_noisy_bounded_and_deterministic(void) {
    wf_t a, b, c;
    wf_noisy(&a, 5000, 100, 1.0, 1, 0.01); wf_noisy(&b, 5000, 100, 1.0, 1, 0.01);
    wf_noisy(&c, 5000, 100, 1.0, 2, 0.01);
    int in = 1; for (size_t i = 0; i < a.n; i++) in &= a.pts[i].centi >= 4900 && a.pts[i].centi <= 5100;
    CHECK(in);
    CHECK(a.n == b.n && memcmp(a.pts, b.pts, a.n * sizeof *a.pts) == 0);
    int differ = 0; for (size_t i = 0; i < a.n; i++) differ |= a.pts[i].centi != c.pts[i].centi;
    CHECK(differ);
    wf_free(&a); wf_free(&b); wf_free(&c);
}
static void test_spike_window(void) {
    wf_t w; wf_spike(&w, 2500, 9000, 0.10, 0.02, 0.5, 0.01);
    int hits = 0, ok = 1;
    for (size_t i = 0; i < w.n; i++) {
        if (w.pts[i].centi == 9000) { hits++; ok &= w.pts[i].t_s >= 0.10 - 1e-9 && w.pts[i].t_s < 0.12 - 1e-9; }
        else ok &= w.pts[i].centi == 2500;
    }
    CHECK_EQ_INT(hits, 2); CHECK(ok); wf_free(&w);
}
static void test_build_all_scenarios(void) {
    const char *names[] = {"steady", "heat", "cool", "hover", "disturb", "unplug"};
    for (int i = 0; i < 6; i++) { wf_t w; CHECK_EQ_INT(wf_build(&w, names[i]), 0); CHECK(w.n > 0); wf_free(&w); }
    wf_t w; wf_build(&w, "unplug");
    int zero = 1; for (size_t i = 0; i < w.n; i++) zero &= w.pts[i].centi == 0;
    CHECK(zero); wf_free(&w);
}
static void test_disturb_single_sample_above_threshold(void) {
    wf_t w; wf_build(&w, "disturb");
    int spikes = 0, base = 1;
    for (size_t i = 0; i < w.n; i++) { if (w.pts[i].centi == 9000) spikes++; else base &= w.pts[i].centi == 2500; }
    CHECK_EQ_INT(spikes, 1); CHECK(base); wf_free(&w);
}
static void test_unknown_name(void) { wf_t w; CHECK_EQ_INT(wf_build(&w, "nope"), -1); }
TEST_MAIN(RUN(test_steady_length); RUN(test_ramp_endpoints); RUN(test_noisy_bounded_and_deterministic);
          RUN(test_spike_window); RUN(test_build_all_scenarios);
          RUN(test_disturb_single_sample_above_threshold); RUN(test_unknown_name);)
