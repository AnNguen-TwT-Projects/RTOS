/* SPDX-License-Identifier: MIT */
#ifndef PI_SCENARIOS_H
#define PI_SCENARIOS_H
#include <stddef.h>

typedef struct {
    const char *name;
    const char *thao_tac;   /* what the operator does to the sensor (lm35 mode) */
    int duration_s;
    const char *kiem;       /* what must hold for the scenario to pass */
    int dac;                /* can run automatically through the DAC */
} scenario_t;

#define SCENARIO_COUNT 6
extern const scenario_t SCENARIOS[SCENARIO_COUNT];
const scenario_t *scenario_find(const char *name);   /* NULL if unknown */

#endif
