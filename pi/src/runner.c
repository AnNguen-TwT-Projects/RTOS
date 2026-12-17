/* SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runner.h"
#include "scenarios.h"
#include "waveforms.h"

#define SETTLE_MS 500
#define PRESET_MS 200
#define UNPLUG_MARGIN_S 5   /* LM35 mode: time to pull the sensor out before recording starts */   /* DAC parked on the first waveform value before START (flushes the STM32 filter) */

void runner_free(run_result_t *r) { free(r->samples); r->samples = NULL; r->n_samples = 0; }

typedef struct { item_t *v; size_t n, cap; } items_t;

static int items_add(items_t *a, const item_t *src, size_t k) {
    if (a->n + k > a->cap) {
        size_t nc = a->cap ? a->cap * 2 : 1024;
        while (nc < a->n + k) nc *= 2;
        item_t *p = realloc(a->v, nc * sizeof *p);
        if (!p) return -1;
        a->v = p; a->cap = nc;
    }
    memcpy(a->v + a->n, src, k * sizeof *src);
    a->n += k;
    return 0;
}

static int drain(link_t *l, items_t *a) {
    item_t buf[64];
    size_t k;
    do {                                   /* a full batch means more may be queued */
        k = link_poll(l, buf, 64);
        if (k && items_add(a, buf, k)) return -1;
    } while (k == 64);
    return 0;
}

int runner_summarize(const item_t *items, size_t n, const gpio_ops_t *gpio, run_result_t *out) {
    memset(out, 0, sizeof *out);
    out->cross_write_index = -1;
    size_t ns = 0;
    for (size_t i = 0; i < n; i++) ns += items[i].kind == ITEM_SAMPLE;
    out->samples = calloc(ns ? ns : 1, sizeof *out->samples);
    uint32_t *t = malloc((ns ? ns : 1) * sizeof *t), *seq = malloc((ns ? ns : 1) * sizeof *seq);
    int *valid = malloc((ns ? ns : 1) * sizeof *valid);
    if (!out->samples || !t || !seq || !valid) { free(t); free(seq); free(valid); runner_free(out); return RUN_ERR_NOMEM; }
    size_t k = 0, nv = 0; int have_alert = 0; item_t alert;
    for (size_t i = 0; i < n; i++) {
        const item_t *it = &items[i];
        if (it->kind == ITEM_SAMPLE) {
            out->samples[k] = (sample_rec_t){ it->seq, it->t_us, it->temp_centi, it->flags };
            t[k] = it->t_us; seq[k] = it->seq;
            if (!(it->flags & FLAG_SENSOR_FAULT)) valid[nv++] = it->temp_centi;
            if (k && ((out->samples[k - 1].flags ^ it->flags) & FLAG_ALARM)) out->alarm_changes++;
            k++;
        } else if (it->kind == ITEM_ALERT) {
            if (!have_alert) { alert = *it; have_alert = 1; }
            out->alerts++;
        }
    }
    out->n_samples = k;
    out->fault_samples = k - nv;
    period_stats(t, seq, k, &out->period);
    temp_stats(valid, nv, &out->temp);
    if (have_alert) {
        out->alert_latency_valid = 1;
        out->alert_latency_us = alert_latency_us(alert.t_cross_us, alert.t_alert_us);
        int64_t edges[16];
        size_t ne = gpio->rising_edges(gpio->ctx, edges, 16);
        out->edge_valid = 1;
        out->edge_ok = ne ? edge_after_alert_ok(edges[0], alert.rx_ns, 100) : 0;
        out->edge_count = ne;
        if (ne) out->edge_delta_us = (long)((alert.rx_ns - edges[0]) / 1000);
    }
    free(t); free(seq); free(valid);
    return 0;
}

int runner_run_scenario(link_t *l, const gpio_ops_t *gpio, const char *name, run_result_t *out) {
    const scenario_t *sc = scenario_find(name);
    if (!sc) return RUN_ERR_UNKNOWN;
    printf("[%s] %s (%d s). Kiểm: %s\n", sc->name, sc->thao_tac, sc->duration_s, sc->kiem);
    if (!strcmp(name, "unplug")) {
        /* Operator margin: the unplug is done by hand, so give time to pull the sensor out before recording. */
        printf("[unplug] RÚT LM35 NGAY BÂY GIỜ — bắt đầu ghi sau %d giây, giữ rút đến khi có dòng KẾT QUẢ.\n", UNPLUG_MARGIN_S);
        fflush(stdout);
        l->clk.sleep_ms(l->clk.ctx, UNPLUG_MARGIN_S * 1000);
    }
    gpio->clear(gpio->ctx);
    link_send(l, FRAME_CMD_START, NULL, 0);
    items_t a = {0};
    int64_t end = clk_now(&l->clk) + (int64_t)sc->duration_s * 1000000000LL;
    int rc = 0;
    while (clk_now(&l->clk) < end) {
        item_t it;
        if (link_next(l, 20, &it) && items_add(&a, &it, 1)) { rc = RUN_ERR_NOMEM; break; }
    }
    link_send(l, FRAME_CMD_STOP, NULL, 0);
    if (!rc) rc = drain(l, &a) ? RUN_ERR_NOMEM : runner_summarize(a.v, a.n, gpio, out);
    free(a.v);
    return rc;
}

int runner_run_dac_scenario(link_t *l, const gpio_ops_t *gpio, mcp4725_t *dac, const char *name,
                            run_result_t *out) {
    wf_t w;
    if (wf_build(&w, name)) return RUN_ERR_UNKNOWN;
    /* The STM32 filters continuously, even before START. Park the DAC on the scenario's first value and
     * let the moving average and the RC input settle, otherwise the first samples still carry whatever
     * level the DAC was left at by the previous scenario/run. */
    if (w.n) {
        int p_rc = mcp4725_write_centi(dac, w.pts[0].centi);
        if (p_rc != DAC_OK) { wf_free(&w); return p_rc; }
        l->clk.sleep_ms(l->clk.ctx, PRESET_MS);
        /* Frames still in flight when the previous scenario sent STOP are sitting in the serial buffer;
         * read and discard them so they are not mistaken for a gap in this run's sequence numbers. */
        items_t stale = {0};
        (void)drain(l, &stale);
        free(stale.v);
    }
    gpio->clear(gpio->ctx);
    link_send(l, FRAME_CMD_START, NULL, 0);
    items_t a = {0};
    long cross = -1; int rc = 0;
    int64_t t0 = clk_now(&l->clk);
    for (size_t i = 0; i < w.n && !rc; i++) {
        int64_t target = t0 + llround(w.pts[i].t_s * 1e9);
        while (clk_now(&l->clk) < target) {              /* keep reading while waiting for the next point */
            if (drain(l, &a)) { rc = RUN_ERR_NOMEM; break; }
            if (target - clk_now(&l->clk) >= 1000000) l->clk.sleep_ms(l->clk.ctx, 1);
            else l->clk.sleep_ms(l->clk.ctx, 0);       /* final sub-ms stretch: spin on the clock */
        }
        if (rc) break;
        int w_rc = mcp4725_write_centi(dac, w.pts[i].centi);
        if (w_rc != DAC_OK) { rc = w_rc; break; }          /* stop: never continue with a stale voltage */
        if (cross < 0 && w.pts[i].centi >= ALERT_THRESHOLD_CENTI) cross = (long)i;
    }
    if (!rc) {
        int64_t end = clk_now(&l->clk) + (int64_t)SETTLE_MS * 1000000;
        while (clk_now(&l->clk) < end) {
            if (drain(l, &a)) { rc = RUN_ERR_NOMEM; break; }
            l->clk.sleep_ms(l->clk.ctx, 10);
        }
    }
    link_send(l, FRAME_CMD_STOP, NULL, 0);
    if (!rc) rc = runner_summarize(a.v, a.n, gpio, out);
    if (!rc) {
        size_t tail = w.n / 5 ? w.n / 5 : 1;
        long sum = 0;
        for (size_t i = w.n - tail; i < w.n; i++) sum += w.pts[i].centi;
        out->setpoint_mean = (int)(sum >= 0 ? (sum + (long)tail / 2) / (long)tail : (sum - (long)tail / 2) / (long)tail);
        size_t ts = out->n_samples / 5 ? out->n_samples / 5 : 1, cnt = 0; long ssum = 0;
        for (size_t i = out->n_samples > ts ? out->n_samples - ts : 0; i < out->n_samples; i++)
            if (!(out->samples[i].flags & FLAG_SENSOR_FAULT)) { ssum += out->samples[i].temp_centi; cnt++; }
        out->tail_valid = cnt > 0;
        if (cnt) out->tail_mean_reported = (int)(ssum >= 0 ? (ssum + (long)cnt / 2) / (long)cnt : (ssum - (long)cnt / 2) / (long)cnt);
        out->cross_write_index = cross;
    }
    free(a.v);
    wf_free(&w);
    return rc;
}
