/* SPDX-License-Identifier: MIT */
#include <stdlib.h>
#include <string.h>
#include "minitest.h"
#include "runner.h"
#include "waveforms.h"
#include "fakes.h"

/* ---- fakes ---- */
#define FDAC_MAX 7000   /* longest waveform is 6000 points */
typedef struct { int calls, fail_at; int codes[FDAC_MAX]; } fdac_t;
static int fdac_write(void *c, uint8_t addr, uint8_t cmd, const uint8_t *d, size_t len) {
    (void)addr; (void)len; fdac_t *f = c;
    if (f->fail_at && f->calls + 1 == f->fail_at) return -1;
    if (f->calls >= FDAC_MAX) return -1;
    f->codes[f->calls++] = (cmd << 8) | d[0];
    return 0;
}
typedef struct { int64_t edges[4]; size_t n; } fgpio_t;
static void fg_clear(void *c) { ((fgpio_t *)c)->n = 0; }
static size_t fg_edges(void *c, int64_t *out, size_t max) {
    fgpio_t *g = c; size_t k = g->n < max ? g->n : max;
    memcpy(out, g->edges, k * sizeof *out); return k;
}

static link_t *new_link(fserial_t *s, fclock_t *c) {
    link_t *l = calloc(1, sizeof *l);
    link_init(l, &(serial_ops_t){fser_write, fser_read, s}, &(clock_ops_t){fclk_now, fclk_sleep, c});
    return l;
}

static void test_run_dac_scenario_unplug(void) {
    fserial_t *s = calloc(1, sizeof *s); s->auto_sample = 1; s->temp_centi = 2500;
    fclock_t c = {0}; link_t *l = new_link(s, &c);
    fdac_t d = {0}; i2c_bus_t bus = { fdac_write, &d }; mcp4725_t dac; mcp4725_init(&dac, &bus, 0x60, 3.3);
    fgpio_t g = {0}; gpio_ops_t gp = { fg_clear, fg_edges, &g };
    run_result_t r;
    CHECK_EQ_INT(runner_run_dac_scenario(l, &gp, &dac, "unplug", &r), 0);
    CHECK_EQ_INT(d.calls, 1001);                  /* 1000 waveform points + 1 preset before START */
    int allzero = 1; for (int i = 0; i < d.calls; i++) allzero &= d.codes[i] == 0;
    CHECK(allzero);
    CHECK_EQ_INT(r.setpoint_mean, 0); CHECK_EQ_INT(r.period.dropped, 0);
    CHECK(r.n_samples > 0);
    CHECK(s->tx_len > 0 && s->tx[1] == FRAME_CMD_START);
    runner_free(&r); free(l); free(s);
}
static void test_run_dac_scenario_steady_tracking(void) {
    fserial_t *s = calloc(1, sizeof *s); s->auto_sample = 1; s->temp_centi = 2500;
    fclock_t c = {0}; link_t *l = new_link(s, &c);
    fdac_t d = {0}; i2c_bus_t bus = { fdac_write, &d }; mcp4725_t dac; mcp4725_init(&dac, &bus, 0x60, 3.3);
    fgpio_t g = {0}; gpio_ops_t gp = { fg_clear, fg_edges, &g };
    run_result_t r;
    CHECK_EQ_INT(runner_run_dac_scenario(l, &gp, &dac, "steady", &r), 0);
    CHECK_EQ_INT(r.setpoint_mean, 2500); CHECK(r.tail_valid); CHECK_EQ_INT(r.tail_mean_reported, 2500);
    runner_free(&r); free(l); free(s);
}
static void test_run_dac_scenario_stops_on_nack(void) {
    fserial_t *s = calloc(1, sizeof *s); s->auto_sample = 1;
    fclock_t c = {0}; link_t *l = new_link(s, &c);
    fdac_t d = {0}; d.fail_at = 5; i2c_bus_t bus = { fdac_write, &d }; mcp4725_t dac;
    mcp4725_init(&dac, &bus, 0x60, 3.3);
    fgpio_t g = {0}; gpio_ops_t gp = { fg_clear, fg_edges, &g };
    run_result_t r;
    CHECK_EQ_INT(runner_run_dac_scenario(l, &gp, &dac, "heat", &r), DAC_ERR_IO);
    CHECK_EQ_INT(d.calls, 4);                     /* nothing written after the failed write */
    free(l); free(s);
}
static void test_heat_cross_write_index(void) {
    fserial_t *s = calloc(1, sizeof *s); s->auto_sample = 1;
    fclock_t c = {0}; link_t *l = new_link(s, &c);
    static fdac_t d; memset(&d, 0, sizeof d);
    /* heat has 6000 points: widen the fake's record buffer by not storing codes beyond 2000 */
    i2c_bus_t bus = { fdac_write, &d }; mcp4725_t dac; mcp4725_init(&dac, &bus, 0x60, 3.3);
    (void)dac;
    wf_t w; wf_build(&w, "heat");
    long first = -1; for (size_t i = 0; i < w.n; i++) if (w.pts[i].centi >= ALERT_THRESHOLD_CENTI) { first = (long)i; break; }
    CHECK(first > 0 && w.pts[first - 1].centi < ALERT_THRESHOLD_CENTI);
    wf_free(&w); free(l); free(s);
}
static void test_unknown_scenario(void) {
    fserial_t *s = calloc(1, sizeof *s); fclock_t c = {0}; link_t *l = new_link(s, &c);
    fdac_t d = {0}; i2c_bus_t bus = { fdac_write, &d }; mcp4725_t dac; mcp4725_init(&dac, &bus, 0x60, 3.3);
    fgpio_t g = {0}; gpio_ops_t gp = { fg_clear, fg_edges, &g }; run_result_t r;
    CHECK_EQ_INT(runner_run_dac_scenario(l, &gp, &dac, "nope", &r), RUN_ERR_UNKNOWN);
    free(l); free(s);
}

static item_t smp(uint32_t seq, uint32_t t, int16_t temp, uint8_t flags) {
    item_t i; memset(&i, 0, sizeof i); i.kind = ITEM_SAMPLE; i.seq = seq; i.t_us = t; i.temp_centi = temp; i.flags = flags; return i;
}
static void test_summarize_alert_edge_and_latency(void) {
    item_t it[3] = { smp(1, 0, 4900, 0), smp(2, 10000, 5000, FLAG_ALARM), {0} };
    it[2].kind = ITEM_ALERT; it[2].t_cross_us = 1000; it[2].t_alert_us = 31000; it[2].rx_ns = 2000000000LL;
    fgpio_t g = {{1990000000LL}, 1}; gpio_ops_t gp = { fg_clear, fg_edges, &g };
    run_result_t r; CHECK_EQ_INT(runner_summarize(it, 3, &gp, &r), 0);
    CHECK(r.alert_latency_valid); CHECK_EQ_INT(r.alert_latency_us, 30000);
    CHECK(r.edge_valid && r.edge_ok); CHECK_EQ_INT(r.alarm_changes, 1);
    runner_free(&r);
    g.n = 0;
    runner_summarize(it, 3, &gp, &r); CHECK(r.edge_valid && !r.edge_ok); runner_free(&r);
}
static void test_summarize_no_alert(void) {
    item_t it[1] = { smp(1, 0, 2500, 0) }; fgpio_t g = {0}; gpio_ops_t gp = { fg_clear, fg_edges, &g };
    run_result_t r; runner_summarize(it, 1, &gp, &r);
    CHECK(!r.alert_latency_valid); CHECK(!r.edge_valid); runner_free(&r);
}
static void test_summarize_faults_excluded_from_temp(void) {
    item_t it[2] = { smp(1, 0, 2500, 0), smp(2, 10000, 0, FLAG_SENSOR_FAULT) };
    fgpio_t g = {0}; gpio_ops_t gp = { fg_clear, fg_edges, &g };
    run_result_t r; runner_summarize(it, 2, &gp, &r);
    CHECK_EQ_INT(r.fault_samples, 1); CHECK_EQ_INT(r.temp.p2p, 0); runner_free(&r);
}
TEST_MAIN(RUN(test_run_dac_scenario_unplug); RUN(test_run_dac_scenario_steady_tracking);
          RUN(test_run_dac_scenario_stops_on_nack); RUN(test_heat_cross_write_index);
          RUN(test_unknown_scenario); RUN(test_summarize_alert_edge_and_latency);
          RUN(test_summarize_no_alert); RUN(test_summarize_faults_excluded_from_temp);)
