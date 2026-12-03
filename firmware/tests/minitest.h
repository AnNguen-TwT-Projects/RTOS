/* SPDX-License-Identifier: MIT */
#ifndef MINITEST_H
#define MINITEST_H
#include <stdio.h>

static int mt_fail = 0;

#define CHECK(cond) do { if (!(cond)) { \
    printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); mt_fail++; } } while (0)
#define CHECK_EQ_INT(a, b) do { long mt_a = (long)(a), mt_b = (long)(b); \
    if (mt_a != mt_b) { printf("  FAIL %s:%d: %s == %s (%ld vs %ld)\n", \
    __FILE__, __LINE__, #a, #b, mt_a, mt_b); mt_fail++; } } while (0)
#define RUN(fn) do { printf("%s\n", #fn); fn(); } while (0)
#define TEST_MAIN(...) int main(void) { __VA_ARGS__ \
    printf("%s: %d failure(s)\n", __FILE__, mt_fail); return mt_fail ? 1 : 0; }

#endif
