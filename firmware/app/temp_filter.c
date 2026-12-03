/* SPDX-License-Identifier: MIT */
#include "temp_filter.h"

void tf_reset(tf_t *f) {
    f->sum = 0; f->count = 0; f->head = 0;
    for (int i = 0; i < TF_MAX_WINDOW; i++) f->buf[i] = 0;
}

void tf_init(tf_t *f, uint8_t window) {
    if (window < 1) window = 1;
    if (window > TF_MAX_WINDOW) window = TF_MAX_WINDOW;
    f->win = window;
    tf_reset(f);
}

int16_t tf_push(tf_t *f, int16_t centi) {
    if (f->count == f->win) f->sum -= f->buf[f->head];
    else f->count++;
    f->buf[f->head] = centi;
    f->sum += centi;
    f->head = (uint8_t)((f->head + 1) % f->win);
    int32_t half = f->count / 2;
    int32_t r = (f->sum >= 0) ? (f->sum + half) / f->count : (f->sum - half) / f->count;
    return (int16_t)r;
}
