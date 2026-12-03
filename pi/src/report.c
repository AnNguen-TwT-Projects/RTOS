/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include "report.h"

static size_t add(check_t *out, size_t n, size_t max, const char *name, int pass, const char *fmt, ...)
    __attribute__((format(printf, 6, 7)));

#include <stdarg.h>
static size_t add(check_t *out, size_t n, size_t max, const char *name, int pass, const char *fmt, ...) {
    if (n >= max) return n;
    snprintf(out[n].name, sizeof out[n].name, "%s", name);
    out[n].pass = pass;
    va_list ap; va_start(ap, fmt);
    vsnprintf(out[n].detail, sizeof out[n].detail, fmt, ap);
    va_end(ap);
    return n + 1;
}

size_t report_evaluate(const results_t *r, check_t *out, size_t max) {
    size_t n = 0;
    if (r->has_period) {
        n = add(out, n, max, "period_jitter", r->period.max_jitter_us < 1000,
                "jitter tối đa %ld µs (< 1000), chu kỳ TB %ld µs", r->period.max_jitter_us, r->period.mean_us);
        n = add(out, n, max, "dropped_samples", r->period.dropped == 0,
                "mất %ld mẫu (phải 0)", r->period.dropped);
    }
    if (r->has_temp)
        n = add(out, n, max, "noise_p2p", r->temp.p2p < 50, "đỉnh–đỉnh %ld centi (< 50)", r->temp.p2p);
    if (r->has_alert_latency) {
        if (!r->alert_latency_valid) n = add(out, n, max, "alert_latency_stm", 1, "bỏ qua: không có cảnh báo");
        else n = add(out, n, max, "alert_latency_stm", r->alert_latency_us < 50000,
                     "%ld µs (< 50000)", r->alert_latency_us);
    }
    if (r->has_ref_error) {
        if (!r->ref_error_valid) n = add(out, n, max, "ref_error", 1, "bỏ qua: không có nhiệt kế tham chiếu");
        else n = add(out, n, max, "ref_error", r->ref_error < 100, "%ld centi (< 100)", r->ref_error);
    }
    if (r->has_log_match) {
        if (!r->log_match_valid) n = add(out, n, max, "flash_log_match", 1, "bỏ qua: chưa đọc log");
        else n = add(out, n, max, "flash_log_match", r->log_match != 0,
                     r->log_match ? "khớp 100%%" : "không khớp");
    }
    if (r->has_bert) {
        const bert_stats_t *b = &r->bert;
        int ok = b->frames_lost == 0 && b->bit_errors == 0 && b->bits_compared >= REPORT_MIN_BITS;
        n = add(out, n, max, "bit_errors", ok,
                "%.0f khung mất, %.0f bit lỗi / %.0f bit (cần ≥ %.0f; ngưỡng do kế hoạch đề xuất)",
                (double)b->frames_lost, (double)b->bit_errors, (double)b->bits_compared,
                (double)REPORT_MIN_BITS);
        if (r->has_stm) {
            long got = r->stm_rx_ok + r->stm_crc_err;
            n = add(out, n, max, "stm_counters_match", (long)b->frames_sent == got,
                    "Pi gửi %.0f, STM32 rx_ok+crc_err = %ld", (double)b->frames_sent, got);
        }
    }
    if (r->has_dac_tracking) {
        long err = r->mean_reported - r->setpoint;
        if (err < 0) err = -err;
        n = add(out, n, max, "dac_tracking_error", err < 100,
                "|%ld − %ld| = %ld centi (< 100)", r->mean_reported, r->setpoint, err);
    }
    if (r->has_la) {
        if (!r->la_valid) n = add(out, n, max, "alert_latency_la", 1, "bỏ qua: không có cảnh báo trong bản bắt");
        else n = add(out, n, max, "alert_latency_la", r->la_latency_s < 0.06,
                     "%.3f ms (< 60 ms)", r->la_latency_s * 1000.0);
    }
    return n;
}

int report_overall_pass(const check_t *c, size_t n) {
    for (size_t i = 0; i < n; i++) if (!c[i].pass) return 0;
    return 1;
}

int report_write(const char *prefix, const check_t *c, size_t n, const sample_rec_t *s, size_t ns) {
    char path[512];
    snprintf(path, sizeof path, "%s.txt", prefix);
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "Báo cáo HIL\n===========\n");
    for (size_t i = 0; i < n; i++)
        fprintf(f, "[%s] %s: %s\n", c[i].pass ? "PASS" : "FAIL", c[i].name, c[i].detail);
    fprintf(f, "\nKẾT QUẢ: %s\n", report_overall_pass(c, n) ? "ĐẠT" : "KHÔNG ĐẠT");
    fprintf(f, "\nGhi chú: độ trễ STM32 tự đo; thời gian phía Pi (Linux) chỉ chính xác cỡ vài trăm µs.\n");
    fclose(f);
    snprintf(path, sizeof path, "%s.csv", prefix);
    f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "seq,t_us,temp_centi,flags\n");
    for (size_t i = 0; i < ns; i++)
        fprintf(f, "%u,%u,%d,%u\n", (unsigned)s[i].seq, (unsigned)s[i].t_us, s[i].temp_centi, s[i].flags);
    fclose(f);
    return 0;
}
