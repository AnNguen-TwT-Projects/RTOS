/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "minitest.h"
#include "scenarios.h"

static void test_scenarios_defined(void) {
    const char *names[] = {"steady", "heat", "cool", "hover", "disturb", "unplug"};
    for (int i = 0; i < 6; i++) {
        const scenario_t *s = scenario_find(names[i]);
        CHECK(s != NULL);
        if (!s) continue;
        CHECK(s->duration_s > 0); CHECK(strlen(s->thao_tac) > 0); CHECK(strlen(s->kiem) > 0);
        CHECK(s->dac == 1);
    }
    CHECK(scenario_find("nope") == NULL);
}
TEST_MAIN(RUN(test_scenarios_defined);)
