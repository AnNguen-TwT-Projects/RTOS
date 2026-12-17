/* SPDX-License-Identifier: MIT */
/* HIL runner for the Raspberry Pi.
 *   ./hil --mode dac --out docs/results/2026-12-10 --la-csv capture.vcd --stm-rx-ok N --stm-crc-err M
 *   ./hil --mode lm35 --ref 25.0
 * Linux only (needs the files in platform/); the logic lives in the other files of src/ and is
 * host-tested. */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "bert.h"
#include "echo.h"
#include "la_analyze.h"
#include "platform.h"
#include "report.h"
#include "runner.h"
#include "scenarios.h"

typedef struct {
    int dac_mode;
    const char *out_dir, *port, *gpiochip, *la_csv, *scenarios;
    int has_ref; double ref_c;
    unsigned alert_pin; int i2c_bus; int dac_addr;
    int has_stm; long stm_rx_ok, stm_crc_err;
    size_t bert_frames, bert_size; unsigned bert_seed;
} args_t;

static int parse_args(int argc, char **argv, args_t *a) {
    memset(a, 0, sizeof *a);
    a->dac_mode = 1; a->out_dir = "hil-results"; a->port = "/dev/serial0"; a->gpiochip = "/dev/gpiochip0";
    a->alert_pin = 17; a->i2c_bus = 1; a->dac_addr = 0x60;
    a->bert_frames = 4000; a->bert_size = 32; a->bert_seed = 1;
    a->scenarios = NULL;   /* default depends on --mode, chosen after parsing */
    long rx = -1, crc = -1;
    for (int i = 1; i < argc; i++) {
        const char *k = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!v) { fprintf(stderr, "thiếu giá trị cho %s\n", k); return -1; }
        if (!strcmp(k, "--mode")) a->dac_mode = !strcmp(v, "dac");
        else if (!strcmp(k, "--out")) a->out_dir = v;
        else if (!strcmp(k, "--port")) a->port = v;
        else if (!strcmp(k, "--gpiochip")) a->gpiochip = v;
        else if (!strcmp(k, "--alert-pin")) a->alert_pin = (unsigned)atoi(v);
        else if (!strcmp(k, "--i2c-bus")) a->i2c_bus = atoi(v);
        else if (!strcmp(k, "--dac-addr")) a->dac_addr = (int)strtol(v, NULL, 0);
        else if (!strcmp(k, "--ref")) { a->has_ref = 1; a->ref_c = atof(v); }
        else if (!strcmp(k, "--la-csv")) a->la_csv = v;
        else if (!strcmp(k, "--stm-rx-ok")) rx = atol(v);
        else if (!strcmp(k, "--stm-crc-err")) crc = atol(v);
        else if (!strcmp(k, "--bert-frames")) a->bert_frames = (size_t)atol(v);
        else if (!strcmp(k, "--bert-size")) a->bert_size = (size_t)atol(v);
        else if (!strcmp(k, "--bert-seed")) a->bert_seed = (unsigned)atol(v);
        else if (!strcmp(k, "--scenarios")) a->scenarios = v;
        else { fprintf(stderr, "tham số lạ: %s\n", k); return -1; }
        i++;
    }
    /* DAC mode runs every scenario; with a real LM35, heat/cool/hover need heating the sensor, so they are DAC-only. */
    if (!a->scenarios)
        a->scenarios = a->dac_mode ? "steady,heat,cool,hover,disturb,unplug" : "steady,disturb,unplug";
    if (rx >= 0 && crc >= 0) { a->has_stm = 1; a->stm_rx_ok = rx; a->stm_crc_err = crc; }
    return 0;
}

static void make_dirs(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++)
        if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    mkdir(tmp, 0755);
}

#define MAX_CHECKS 256
static check_t checks[MAX_CHECKS];
static size_t n_checks;
static sample_rec_t *all_samples; static size_t n_all, cap_all;
static link_t link_storage;

static void add_checks(const char *prefix, const results_t *r) {
    check_t tmp[32];
    size_t n = report_evaluate(r, tmp, 32);
    for (size_t i = 0; i < n && n_checks < MAX_CHECKS; i++) {
        checks[n_checks] = tmp[i];
        snprintf(checks[n_checks].name, sizeof checks[n_checks].name, "%s:%s", prefix, tmp[i].name);
        n_checks++;
    }
}

static void add_check(const char *scn, const char *nm, int pass, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));
static void add_check(const char *scn, const char *nm, int pass, const char *fmt, ...) {
    if (n_checks >= MAX_CHECKS) return;
    check_t *c = &checks[n_checks++];
    snprintf(c->name, sizeof c->name, "%s:%s", scn, nm);
    c->pass = pass;
    va_list ap; va_start(ap, fmt);
    vsnprintf(c->detail, sizeof c->detail, fmt, ap);
    va_end(ap);
}

/* Per-scenario criteria from the plan ("Sáu kịch bản nhiệt độ"). noise_p2p and the alert latency are
 * not generic: they only mean something for a steady signal and for the heat ramp respectively. */
static void scenario_checks(const char *name, const run_result_t *rr) {
    if (strcmp(name, "unplug")) {
        /* Without a real signal every statistic above is vacuous (noise of an empty set is 0), so the
         * run must actually contain mostly valid samples. */
        size_t valid = rr->n_samples >= rr->fault_samples ? rr->n_samples - rr->fault_samples : 0;
        add_check(name, "valid_samples", rr->n_samples > 0 && valid * 100 >= rr->n_samples * 95,
                  "%zu / %zu mẫu hợp lệ (cần ≥ 95%%)", valid, rr->n_samples);
    }
    if (!strcmp(name, "steady")) {
        add_check(name, "no_alert", rr->alerts == 0, "%zu cảnh báo (phải 0)", rr->alerts);
    } else if (!strcmp(name, "heat")) {
        add_check(name, "alert_present", rr->alerts >= 1, "%zu khung ALERT (cần ≥ 1)", rr->alerts);
    } else if (!strcmp(name, "cool")) {
        int off = rr->n_samples && !(rr->samples[rr->n_samples - 1].flags & FLAG_ALARM);
        add_check(name, "alarm_off_at_end", off, "cảnh báo %s ở mẫu cuối; %zu lần đổi trạng thái",
                  off ? "đã tắt" : "còn bật", rr->alarm_changes);
    } else if (!strcmp(name, "hover")) {
        add_check(name, "no_flicker", rr->alarm_changes <= 2, "%zu lần đổi trạng thái cảnh báo (≤ 2)",
                  rr->alarm_changes);
    } else if (!strcmp(name, "disturb")) {
        add_check(name, "no_false_alert", rr->alerts == 0, "%zu cảnh báo giả (phải 0)", rr->alerts);
    } else if (!strcmp(name, "unplug")) {
        int ok = rr->n_samples && rr->fault_samples * 100 >= rr->n_samples * 95;
        add_check(name, "fault_flagged", ok, "%zu / %zu mẫu có cờ lỗi (cần ≥ 95%%)",
                  rr->fault_samples, rr->n_samples);
    }
}

static void add_samples(const run_result_t *r) {
    if (n_all + r->n_samples > cap_all) {
        cap_all = (n_all + r->n_samples) * 2;
        all_samples = realloc(all_samples, cap_all * sizeof *all_samples);
        if (!all_samples) { fprintf(stderr, "hết bộ nhớ\n"); exit(2); }
    }
    memcpy(all_samples + n_all, r->samples, r->n_samples * sizeof *r->samples);
    n_all += r->n_samples;
}

/* ---- adapters for bert_run ---- */
static int io_send(void *ctx, const uint8_t *p, size_t n) { return link_send(ctx, FRAME_CMD_ECHO, p, (uint8_t)n); }
static int io_wait(void *ctx, int t, uint8_t *buf, size_t *len) { return link_wait_echo(ctx, t, buf, len); }

int main(int argc, char **argv) {
    args_t a;
    if (parse_args(argc, argv, &a)) return 64;

    serial_ops_t ser; clock_ops_t clk; gpio_ops_t gpio;
    clock_linux_ops(&clk);
    if (serial_linux_open(a.port, &ser)) { perror("serial"); return 2; }
    if (gpio_linux_open(a.gpiochip, a.alert_pin, &gpio)) { perror("gpio"); return 2; }
    link_init(&link_storage, &ser, &clk);

    /* 1. bit-error test (needs the echo firmware) */
    size_t cnt = a.bert_frames, sz = a.bert_size;
    uint8_t *sent = malloc(cnt * sz), *recv = malloc(cnt * sz); int *rl = malloc(cnt * sizeof *rl);
    if (!sent || !recv || !rl) { fprintf(stderr, "hết bộ nhớ\n"); return 2; }
    bert_io_t io = { io_send, io_wait, &link_storage };
    if (bert_run(&io, cnt, sz, a.bert_seed, 1000, sent, recv, rl)) { fprintf(stderr, "bert: kích thước không hợp lệ\n"); return 64; }
    results_t br; memset(&br, 0, sizeof br);
    br.has_bert = 1; bert_stats(sent, cnt, sz, recv, rl, &br.bert);
    if (a.has_stm) { br.has_stm = 1; br.stm_rx_ok = a.stm_rx_ok; br.stm_crc_err = a.stm_crc_err; }
    add_checks("bert", &br);
    free(sent); free(recv); free(rl);

    /* 2. temperature scenarios */
    i2c_bus_t bus; mcp4725_t dac;
    if (a.dac_mode) {
        if (i2c_linux_open(a.i2c_bus, &bus)) { perror("i2c"); return 2; }
        mcp4725_init(&dac, &bus, (uint8_t)a.dac_addr, 3.3);
    }
    char list[256]; snprintf(list, sizeof list, "%s", a.scenarios);
    for (char *name = strtok(list, ","); name; name = strtok(NULL, ",")) {
        run_result_t rr;
        int rc = a.dac_mode ? runner_run_dac_scenario(&link_storage, &gpio, &dac, name, &rr)
                            : runner_run_scenario(&link_storage, &gpio, name, &rr);
        if (rc == DAC_ERR_IO || rc == DAC_ERR_RANGE) {
            fprintf(stderr, "GHI DAC THẤT BẠI ở kịch bản %s (mã %d): dừng, không chạy tiếp\n", name, rc);
            return 2;
        }
        if (rc) { fprintf(stderr, "kịch bản %s lỗi (mã %d)\n", name, rc); return 2; }
        results_t r; memset(&r, 0, sizeof r);
        r.has_period = 1; r.period = rr.period;
        r.has_temp = !strcmp(name, "steady"); r.temp = rr.temp;          /* noise only when the input is steady */
        r.has_alert_latency = !strcmp(name, "heat");                       /* latency is defined for the heat ramp */
        r.alert_latency_valid = rr.alert_latency_valid; r.alert_latency_us = rr.alert_latency_us;
        if (!strcmp(name, "steady")) {
            if (a.has_ref) {
                r.has_ref_error = 1; r.ref_error_valid = 1;
                r.ref_error = ref_error(rr.temp.mean, (long)(a.ref_c * 100.0 + (a.ref_c >= 0 ? 0.5 : -0.5)));
            }
            if (a.dac_mode && rr.tail_valid) {
                r.has_dac_tracking = 1; r.mean_reported = rr.tail_mean_reported; r.setpoint = rr.setpoint_mean;
            }
        }
        if (!strcmp(name, "heat") && a.la_csv) {
            la_capture_t cap;
            r.has_la = 1;
            /* The capture file only exists once the operator stops the recording and exports it. */
            printf("\n[heat] XONG. Dừng thu logic analyzer, xuất CSV, chép sang Pi thành:\n  %s\nrồi nhấn Enter ở đây để phân tích...\n",
                   a.la_csv);
            fflush(stdout);
            { int ch; while ((ch = getchar()) != '\n' && ch != EOF) { } }
            if (la_read_capture(a.la_csv, &cap) == 0) {
                r.la_valid = la_alert_latency_from_capture(
                    &cap, rr.cross_write_index >= 0 ? rr.cross_write_index + 1 : -1, &r.la_latency_s);
                /* +1: the runner writes one preset value before START, so it is I2C write #0 in the capture
                 * (capture only the heat run: start recording before launching hil with --scenarios heat). */
                la_free(&cap);
            } else {
                fprintf(stderr, "không đọc được %s\n", a.la_csv);
                return 2;
            }
        }
        add_checks(name, &r);
        scenario_checks(name, &rr);
        if (rr.edge_valid && !rr.edge_ok && n_checks < MAX_CHECKS) {
            snprintf(checks[n_checks].name, sizeof checks[n_checks].name, "%s:alert_edge", name);
            checks[n_checks].pass = 0;
            if (rr.edge_count == 0)
                snprintf(checks[n_checks].detail, sizeof checks[n_checks].detail,
                         "không thấy cạnh lên ALERT_OUT nào (chân có thể đã ở mức cao từ trước khi START)");
            else
                snprintf(checks[n_checks].detail, sizeof checks[n_checks].detail,
                         "%zu cạnh lên; khung ALERT đến %+ld µs so với cạnh đầu (cần 0..100000 µs)",
                         rr.edge_count, rr.edge_delta_us);
            n_checks++;
        }
        add_samples(&rr);
        runner_free(&rr);
    }

    make_dirs(a.out_dir);
    char prefix[600];
    snprintf(prefix, sizeof prefix, "%s/report", a.out_dir);
    if (report_write(prefix, checks, n_checks, all_samples, n_all)) { perror("report"); return 2; }
    for (size_t i = 0; i < n_checks; i++)
        printf("[%s] %s: %s\n", checks[i].pass ? "PASS" : "FAIL", checks[i].name, checks[i].detail);
    int ok = report_overall_pass(checks, n_checks);
    printf("\nKẾT QUẢ: %s (báo cáo: %s.txt, %s.csv)\n", ok ? "ĐẠT" : "KHÔNG ĐẠT", prefix, prefix);
    return ok ? 0 : 1;
}
