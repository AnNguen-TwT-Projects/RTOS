/* SPDX-License-Identifier: MIT */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "la_analyze.h"

void la_free(la_capture_t *c) { free(c->rows); c->rows = NULL; c->n = 0; }

static int push_row(la_capture_t *c, size_t *cap, const la_row_t *r) {
    if (c->n == *cap) {
        size_t nc = *cap ? *cap * 2 : 256;
        la_row_t *p = realloc(c->rows, nc * sizeof *p);
        if (!p) return -1;
        c->rows = p; *cap = nc;
    }
    c->rows[c->n++] = *r;
    return 0;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static int channel_by_name(const char *n) {
    static const char *names[LA_NCH] = {"uart_tx", "uart_rx", "alert_out", "scl", "sda"};
    for (int i = 0; i < LA_NCH; i++) if (!strcmp(n, names[i])) return i;
    if (n[0] == 'D' && n[1] >= '0' && n[1] < '0' + LA_NCH && !n[2]) return n[1] - '0';
    return -1;
}

/* ---- CSV (plain or Saleae); column target: -2 time, -1 ignore, 0..4 channel ---- */
static int read_csv_common(const char *path, const int *saleae_map, int saleae, la_capture_t *out) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    memset(out, 0, sizeof *out);
    char line[512];
    int target[32]; int ncol = 0;
    size_t cap = 0;
    if (!fgets(line, sizeof line, f)) { fclose(f); return -1; }
    char *p = line;
    if ((unsigned char)p[0] == 0xEF) p += 3;                  /* UTF-8 BOM */
    for (char *tok = p; ncol < 32;) {
        char *comma = strchr(tok, ',');
        if (comma) *comma = 0;
        char *h = trim(tok);
        int t = -1;
        if (!strncasecmp(h, "time", 4)) t = -2;
        else if (saleae && !strncasecmp(h, "channel", 7)) {
            int n = atoi(h + 7);
            t = (n >= 0 && n < 8) ? (saleae_map ? saleae_map[n] : (n < LA_NCH ? n : -1)) : -1;
        } else if (!saleae) t = channel_by_name(h);
        target[ncol++] = t;
        if (!comma) break;
        tok = comma + 1;
    }
    while (fgets(line, sizeof line, f)) {
        la_row_t r; memset(&r, 0, sizeof r);
        int have_t = 0, col = 0;
        for (char *tok = line; col < ncol;) {
            char *comma = strchr(tok, ',');
            if (comma) *comma = 0;
            char *v = trim(tok);
            if (target[col] == -2 && *v) { r.t = atof(v); have_t = 1; }
            else if (target[col] >= 0) r.ch[target[col]] = (uint8_t)(atoi(v) != 0);
            col++;
            if (!comma) break;
            tok = comma + 1;
        }
        if (!have_t) continue;
        if (push_row(out, &cap, &r)) { fclose(f); la_free(out); return -1; }
    }
    fclose(f);
    return 0;
}

int la_read_csv(const char *path, la_capture_t *out) { return read_csv_common(path, NULL, 0, out); }
int la_read_saleae_csv(const char *path, const int *map, la_capture_t *out) {
    return read_csv_common(path, map, 1, out);
}

/* ---- VCD ---- */
typedef struct { char id[64]; int ch; } vcd_var_t;

static char *next_tok(char **p, char *tok, size_t size) {
    char *s = *p;
    while (*s && isspace((unsigned char)*s)) s++;
    if (!*s) { *p = s; return NULL; }
    size_t n = 0;
    while (*s && !isspace((unsigned char)*s)) { if (n + 1 < size) tok[n++] = *s; s++; }
    tok[n] = 0; *p = s;
    return tok;
}

int la_read_vcd(const char *path, la_capture_t *out) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return -1; }
    size_t rd = fread(buf, 1, (size_t)sz, f); buf[rd] = 0; fclose(f);
    memset(out, 0, sizeof *out);

    vcd_var_t vars[32]; int nvars = 0;
    double scale = 1.0; uint8_t state[LA_NCH] = {0};
    double cur_t = 0; int have_t = 0, pending = 0, in_defs = 1;
    size_t cap = 0;
    char *p = buf, tok[64];
    if ((unsigned char)p[0] == 0xEF) p += 3;

#define FLUSH() do { if (pending && have_t) { la_row_t r; r.t = cur_t; memcpy(r.ch, state, LA_NCH); \
        if (push_row(out, &cap, &r)) { free(buf); la_free(out); return -1; } } pending = 0; } while (0)

    while (next_tok(&p, tok, sizeof tok)) {
        if (!strcmp(tok, "$timescale")) {
            char spec[64] = "";
            while (next_tok(&p, tok, sizeof tok) && strcmp(tok, "$end"))
                strncat(spec, tok, sizeof spec - strlen(spec) - 1);
            char *u = spec; while (isdigit((unsigned char)*u)) u++;
            double num = (u == spec) ? 1 : atof(spec);
            double unit = !strcmp(u, "s") ? 1 : !strcmp(u, "ms") ? 1e-3 : !strcmp(u, "us") ? 1e-6
                        : !strcmp(u, "ns") ? 1e-9 : 1e-12;
            scale = num * unit;
        } else if (!strcmp(tok, "$var")) {
            char a[64], b[64], id[64], name[64];
            if (next_tok(&p, a, sizeof a) && next_tok(&p, b, sizeof b) && next_tok(&p, id, sizeof id) &&
                next_tok(&p, name, sizeof name) && nvars < 32) {
                int ch = channel_by_name(name);
                if (ch >= 0) { snprintf(vars[nvars].id, sizeof vars[nvars].id, "%s", id); vars[nvars].ch = ch; nvars++; }
            }
            while (next_tok(&p, tok, sizeof tok) && strcmp(tok, "$end")) {}
        } else if (!strcmp(tok, "$enddefinitions")) {
            in_defs = 0;
            while (next_tok(&p, tok, sizeof tok) && strcmp(tok, "$end")) {}
        } else if (tok[0] == '$' || in_defs) {
            continue;
        } else if (tok[0] == '#') {
            FLUSH();
            cur_t = (double)strtoll(tok + 1, NULL, 10) * scale; have_t = 1;
        } else if (strchr("01xXzZ", tok[0]) && tok[1]) {
            for (int i = 0; i < nvars; i++)
                if (!strcmp(vars[i].id, tok + 1)) { state[vars[i].ch] = tok[0] == '1'; pending = 1; }
        }
    }
    FLUSH();
#undef FLUSH
    free(buf);
    return 0;
}

int la_read_capture(const char *path, la_capture_t *out) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char head[512] = "";
    if (!fgets(head, sizeof head, f)) head[0] = 0;
    fclose(f);
    const char *h = head;
    if ((unsigned char)h[0] == 0xEF) h += 3;
    if (h[0] == '$') return la_read_vcd(path, out);
    if (strstr(h, "Time [s]")) return la_read_saleae_csv(path, NULL, out);
    return la_read_csv(path, out);
}

/* ---- analysis ---- */
size_t la_i2c_write_stops(const la_capture_t *c, double *out) {
    size_t k = 0;
    for (size_t i = 1; i < c->n; i++) {
        const la_row_t *a = &c->rows[i - 1], *b = &c->rows[i];
        if (!a->ch[LA_SDA] && b->ch[LA_SDA] && a->ch[LA_SCL] && b->ch[LA_SCL]) out[k++] = b->t;
    }
    return k;
}

size_t la_alert_rising_edges(const la_capture_t *c, double *out) {
    size_t k = 0;
    for (size_t i = 1; i < c->n; i++)
        if (!c->rows[i - 1].ch[LA_ALERT_OUT] && c->rows[i].ch[LA_ALERT_OUT]) out[k++] = c->rows[i].t;
    return k;
}

int la_latency_stop_to_alert(const la_capture_t *c, double t_stop, double *latency_s) {
    for (size_t i = 1; i < c->n; i++)
        if (!c->rows[i - 1].ch[LA_ALERT_OUT] && c->rows[i].ch[LA_ALERT_OUT] && c->rows[i].t >= t_stop) {
            *latency_s = c->rows[i].t - t_stop;
            return 1;
        }
    return 0;
}

int la_alert_latency_from_capture(const la_capture_t *c, long write_index, double *latency_s) {
    if (!c->n) return 0;
    double *edges = malloc(c->n * sizeof *edges), *stops = malloc(c->n * sizeof *stops);
    int found = 0;
    if (edges && stops) {
        size_t ne = la_alert_rising_edges(c, edges), ns = la_i2c_write_stops(c, stops);
        if (ne) {
            if (write_index >= 0 && (size_t)write_index < ns) {
                found = la_latency_stop_to_alert(c, stops[write_index], latency_s);
            } else {
                long last = -1;
                for (size_t i = 0; i < ns; i++) if (stops[i] <= edges[0]) last = (long)i;
                if (last >= 0) found = la_latency_stop_to_alert(c, stops[last], latency_s);
            }
        }
    }
    free(edges); free(stops);
    return found;
}

static int level_at(const la_capture_t *c, int channel, double t) {
    size_t lo = 0, hi = c->n;              /* last row with row.t <= t */
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (c->rows[mid].t <= t) lo = mid + 1; else hi = mid;
    }
    return lo ? c->rows[lo - 1].ch[channel] : c->rows[0].ch[channel];
}

size_t la_uart_bytes(const la_capture_t *c, int channel, int baud, uint8_t *out, size_t max) {
    if (!c->n || channel < 0 || channel >= LA_NCH) return 0;
    double bit = 1.0 / baud, next_ok = -INFINITY;
    size_t k = 0;
    for (size_t i = 1; i < c->n && k < max; i++) {
        if (!(c->rows[i - 1].ch[channel] == 1 && c->rows[i].ch[channel] == 0)) continue;
        double t0 = c->rows[i].t;
        if (t0 <= next_ok) continue;
        if (level_at(c, channel, t0 + 0.5 * bit) != 0) continue;       /* glitch, not a start bit */
        int value = 0;
        for (int b = 0; b < 8; b++) value |= level_at(c, channel, t0 + (b + 1.5) * bit) << b;
        next_ok = t0 + 9.5 * bit;
        if (level_at(c, channel, t0 + 9.5 * bit) != 1) continue;       /* bad stop bit: drop */
        out[k++] = (uint8_t)value;
    }
    return k;
}

void la_compare_streams(const uint8_t *pi, size_t pi_len, const uint8_t *la, size_t la_len,
                        la_compare_t *out) {
    size_t common = pi_len < la_len ? pi_len : la_len;
    out->pi_len = pi_len; out->la_len = la_len; out->mismatches = 0;
    for (size_t i = 0; i < common; i++) out->mismatches += pi[i] != la[i];
    out->only_pi = pi_len - common;
    out->only_la = la_len - common;
}
