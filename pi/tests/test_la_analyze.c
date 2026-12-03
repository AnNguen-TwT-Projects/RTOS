/* SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "minitest.h"
#include "la_analyze.h"

#define BIT (1.0 / 115200)

/* ---- row builders ---- */
typedef struct { la_row_t r[4096]; size_t n; } rows_t;
static void rows_init(rows_t *x, const uint8_t base[LA_NCH]) {
    memset(x, 0, sizeof *x); x->n = 1; memcpy(x->r[0].ch, base, LA_NCH);
}
static void rows_set(rows_t *x, double t, int ch, int v) {
    x->r[x->n] = x->r[x->n - 1]; x->r[x->n].t = t; x->r[x->n].ch[ch] = (uint8_t)v; x->n++;
}
static la_capture_t cap_of(rows_t *x) { la_capture_t c = { x->r, x->n }; return c; }

static void test_i2c_stop_detected(void) {
    uint8_t base[LA_NCH] = {0, 0, 0, 1, 1}; rows_t x; rows_init(&x, base);
    rows_set(&x, 1.0, LA_SDA, 0); rows_set(&x, 1.1, LA_SCL, 0);
    rows_set(&x, 1.2, LA_SCL, 1); rows_set(&x, 1.3, LA_SDA, 1);
    la_capture_t c = cap_of(&x); double st[8];
    CHECK_EQ_INT(la_i2c_write_stops(&c, st), 1); CHECK(fabs(st[0] - 1.3) < 1e-12);
}
static void test_sda_rise_with_scl_low_not_stop(void) {
    uint8_t base[LA_NCH] = {0, 0, 0, 1, 0}; rows_t x; rows_init(&x, base);
    rows_set(&x, 1.0, LA_SCL, 0); rows_set(&x, 1.1, LA_SDA, 1);
    la_capture_t c = cap_of(&x); double st[8];
    CHECK_EQ_INT(la_i2c_write_stops(&c, st), 0);
}
static void stop_alert(rows_t *x, int with_alert) {
    uint8_t base[LA_NCH] = {0, 0, 0, 1, 1}; rows_init(x, base);
    rows_set(x, 0.9, LA_SDA, 0); rows_set(x, 0.95, LA_SCL, 0);
    rows_set(x, 0.98, LA_SCL, 1); rows_set(x, 1.0, LA_SDA, 1);
    if (with_alert) rows_set(x, 1.030, LA_ALERT_OUT, 1);
}
static void test_latency(void) {
    rows_t x; stop_alert(&x, 1); la_capture_t c = cap_of(&x); double l = 0;
    CHECK(la_latency_stop_to_alert(&c, 1.0, &l)); CHECK(fabs(l - 0.030) < 1e-9);
}
static void test_latency_none_without_alert(void) {
    rows_t x; stop_alert(&x, 0); la_capture_t c = cap_of(&x); double l = 0;
    CHECK(!la_latency_stop_to_alert(&c, 1.0, &l));
    CHECK(!la_alert_latency_from_capture(&c, -1, &l));
}
static void test_alert_latency_from_capture_by_index(void) {
    rows_t x; stop_alert(&x, 1); la_capture_t c = cap_of(&x); double l = 0;
    CHECK(la_alert_latency_from_capture(&c, -1, &l)); CHECK(fabs(l - 0.030) < 1e-9);
    CHECK(la_alert_latency_from_capture(&c, 0, &l)); CHECK(fabs(l - 0.030) < 1e-9);
}

/* UART waveform on uart_tx; bad_stop_idx = byte index whose stop bit is low (-1 = none) */
static void uart_rows(rows_t *x, const uint8_t *bytes, int n, int bad_stop_idx) {
    uint8_t base[LA_NCH] = {1, 0, 0, 0, 0}; rows_init(x, base);
    double t = 0.001;
    for (int i = 0; i < n; i++) {
        int bits[10]; bits[0] = 0;
        for (int k = 0; k < 8; k++) bits[1 + k] = (bytes[i] >> k) & 1;
        bits[9] = i == bad_stop_idx ? 0 : 1;
        for (int k = 0; k < 10; k++) rows_set(x, t + k * BIT, LA_UART_TX, bits[k]);
        if (i == bad_stop_idx) { rows_set(x, t + 10 * BIT, LA_UART_TX, 1); t += 12 * BIT; }
        else t += 10 * BIT;
    }
}
static void test_uart_decode(void) {
    uint8_t in[] = {0xA5, 0x00}, out[8]; rows_t x; uart_rows(&x, in, 2, -1);
    la_capture_t c = cap_of(&x);
    CHECK_EQ_INT(la_uart_bytes(&c, LA_UART_TX, 115200, out, 8), 2);
    CHECK_EQ_INT(out[0], 0xA5); CHECK_EQ_INT(out[1], 0x00);
}
static void test_uart_bad_stop_bit_skipped(void) {
    uint8_t in[] = {0x55, 0x0F}, out[8]; rows_t x; uart_rows(&x, in, 2, 0);
    la_capture_t c = cap_of(&x);
    CHECK_EQ_INT(la_uart_bytes(&c, LA_UART_TX, 115200, out, 8), 1);
    CHECK_EQ_INT(out[0], 0x0F);
}
static void test_compare_streams(void) {
    la_compare_t c;
    la_compare_streams((const uint8_t *)"\x01\x02\x03", 3, (const uint8_t *)"\x01\x09\x03", 3, &c);
    CHECK_EQ_INT(c.mismatches, 1);
    la_compare_streams((const uint8_t *)"\x01\x02\x03", 3, (const uint8_t *)"\x01\x02", 2, &c);
    CHECK_EQ_INT(c.only_pi, 1); CHECK_EQ_INT(c.only_la, 0); CHECK_EQ_INT(c.mismatches, 0);
    la_compare_streams((const uint8_t *)"\x01", 1, (const uint8_t *)"\x01\x02\x03", 3, &c);
    CHECK_EQ_INT(c.only_la, 2); CHECK_EQ_INT(c.pi_len, 1); CHECK_EQ_INT(c.la_len, 3);
}

/* ---- file formats: the same 3 rows written as CSV, Saleae CSV and VCD ---- */
static const struct { double t; int v[LA_NCH]; } REF[3] = {
    {0.0,      {1, 1, 0, 1, 1}},
    {0.000010, {0, 1, 0, 1, 0}},
    {0.000025, {0, 1, 1, 0, 0}},
};
static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb"); fputs(text, f); fclose(f);
}
static void write_samples(char dir_csv[3][300], const char *dir) {
    snprintf(dir_csv[0], 300, "%s/a.csv", dir);
    snprintf(dir_csv[1], 300, "%s/b.csv", dir);
    snprintf(dir_csv[2], 300, "%s/c.vcd", dir);
    char csv[1024] = "time_s,uart_tx,uart_rx,alert_out,scl,sda\n";
    char sal[1024] = "Time [s], Channel 0, Channel 1, Channel 2, Channel 3, Channel 4\n";
    for (int i = 0; i < 3; i++) {
        char l[160];
        snprintf(l, sizeof l, "%.9f,%d,%d,%d,%d,%d\n", REF[i].t, REF[i].v[0], REF[i].v[1], REF[i].v[2], REF[i].v[3], REF[i].v[4]);
        strcat(csv, l);
        snprintf(l, sizeof l, "%.9f, %d, %d, %d, %d, %d\n", REF[i].t, REF[i].v[0], REF[i].v[1], REF[i].v[2], REF[i].v[3], REF[i].v[4]);
        strcat(sal, l);
    }
    const char *names[LA_NCH] = {"uart_tx", "uart_rx", "alert_out", "scl", "sda"}, *ids = "!\"#$%";
    char vcd[2048] = "$timescale 1 us $end\n$scope module top $end\n";
    for (int c = 0; c < LA_NCH; c++) { char l[80]; snprintf(l, sizeof l, "$var wire 1 %c %s $end\n", ids[c], names[c]); strcat(vcd, l); }
    strcat(vcd, "$upscope $end\n$enddefinitions $end\n$dumpvars\n");
    for (int i = 0; i < 3; i++) {
        char l[80]; snprintf(l, sizeof l, "#%ld\n", lround(REF[i].t * 1e6)); strcat(vcd, l);
        for (int c = 0; c < LA_NCH; c++)
            if (i == 0 || REF[i].v[c] != REF[i - 1].v[c]) { snprintf(l, sizeof l, "%d%c\n", REF[i].v[c], ids[c]); strcat(vcd, l); }
    }
    strcat(vcd, "$end\n");
    write_file(dir_csv[0], csv); write_file(dir_csv[1], sal); write_file(dir_csv[2], vcd);
}
static void same_as_ref(const la_capture_t *c) {
    CHECK_EQ_INT(c->n, 3);
    for (size_t i = 0; i < c->n && i < 3; i++) {
        CHECK(fabs(c->rows[i].t - REF[i].t) < 1e-12);
        for (int k = 0; k < LA_NCH; k++) CHECK_EQ_INT(c->rows[i].ch[k], REF[i].v[k]);
    }
}
static const char *tmpdir(void) {
    const char *d = getenv("TMPDIR"); if (!d) d = getenv("TEMP"); if (!d) d = "/tmp"; return d;
}
static void test_read_formats(void) {
    char p[3][300]; write_samples(p, tmpdir());
    la_capture_t c;
    CHECK_EQ_INT(la_read_csv(p[0], &c), 0); same_as_ref(&c); la_free(&c);
    CHECK_EQ_INT(la_read_saleae_csv(p[1], NULL, &c), 0); same_as_ref(&c); la_free(&c);
    CHECK_EQ_INT(la_read_vcd(p[2], &c), 0); same_as_ref(&c); la_free(&c);
}
static void test_read_capture_detects_format(void) {
    char p[3][300]; write_samples(p, tmpdir());
    for (int i = 0; i < 3; i++) {
        la_capture_t c; CHECK_EQ_INT(la_read_capture(p[i], &c), 0); same_as_ref(&c); la_free(&c);
    }
    la_capture_t c; CHECK(la_read_capture("/nonexistent/file.csv", &c) != 0);
}
TEST_MAIN(RUN(test_i2c_stop_detected); RUN(test_sda_rise_with_scl_low_not_stop); RUN(test_latency);
          RUN(test_latency_none_without_alert); RUN(test_alert_latency_from_capture_by_index);
          RUN(test_uart_decode); RUN(test_uart_bad_stop_bit_skipped); RUN(test_compare_streams);
          RUN(test_read_formats); RUN(test_read_capture_detects_format);)
