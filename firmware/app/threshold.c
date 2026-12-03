/* SPDX-License-Identifier: MIT */
#include "threshold.h"

void th_init(th_t *t, int16_t high_centi, int16_t hyst_centi) {
    t->high = high_centi;
    t->low = (int16_t)(high_centi - hyst_centi);
    t->alarm = false;
}

bool th_update(th_t *t, int16_t centi) {
    if (centi >= t->high) t->alarm = true;
    else if (centi <= t->low) t->alarm = false;
    return t->alarm;
}
