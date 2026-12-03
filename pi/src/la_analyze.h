/* SPDX-License-Identifier: MIT */
#ifndef PI_LA_ANALYZE_H
#define PI_LA_ANALYZE_H
#include <stddef.h>
#include <stdint.h>

/* Logic-analyzer capture stored as level changes: each row gives the state of all five channels
 * from time t until the next row. */
enum { LA_UART_TX = 0, LA_UART_RX, LA_ALERT_OUT, LA_SCL, LA_SDA, LA_NCH };

typedef struct { double t; uint8_t ch[LA_NCH]; } la_row_t;
typedef struct { la_row_t *rows; size_t n; } la_capture_t;

void la_free(la_capture_t *c);

/* CSV with header time_s,uart_tx,uart_rx,alert_out,scl,sda (column order free). 0 = ok. */
int la_read_csv(const char *path, la_capture_t *out);
/* Saleae export: "Time [s], Channel 0, ...". map[n] = LA_* channel for Saleae channel n (n < 8),
 * or -1 to ignore; map == NULL uses 0..4 -> uart_tx, uart_rx, alert_out, scl, sda. */
int la_read_saleae_csv(const char *path, const int *map, la_capture_t *out);
/* sigrok VCD (sigrok-cli -O vcd). Signals named uart_tx.. sda or D0..D4. */
int la_read_vcd(const char *path, la_capture_t *out);
/* Detects the format from the file header. */
int la_read_capture(const char *path, la_capture_t *out);

/* I2C STOP = SDA rises while SCL stays high. out must hold c->n doubles; returns the count. */
size_t la_i2c_write_stops(const la_capture_t *c, double *out);
size_t la_alert_rising_edges(const la_capture_t *c, double *out);
/* Seconds from t_stop to the first ALERT_OUT rising edge at or after it; 1 = found, 0 = none. */
int la_latency_stop_to_alert(const la_capture_t *c, double t_stop, double *latency_s);
/* Latency from the I2C STOP of write number write_index (0-based, among all STOPs in the capture;
 * -1 = last STOP before the first alert edge) to that edge. 1 = found, 0 = no alert / no STOP. */
int la_alert_latency_from_capture(const la_capture_t *c, long write_index, double *latency_s);

/* Decode 8N1 (LSB first); bytes with a bad stop bit are skipped. out holds max bytes. */
size_t la_uart_bytes(const la_capture_t *c, int channel, int baud, uint8_t *out, size_t max);

typedef struct { size_t pi_len, la_len, mismatches, only_pi, only_la; } la_compare_t;
void la_compare_streams(const uint8_t *pi, size_t pi_len, const uint8_t *la, size_t la_len,
                        la_compare_t *out);

#endif
