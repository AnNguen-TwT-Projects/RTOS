/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "scenarios.h"

const scenario_t SCENARIOS[SCENARIO_COUNT] = {
    {"steady",  "Để LM35 ở nhiệt độ phòng 60 giây", 60,
     "Nhiễu đỉnh–đỉnh < 0,5 °C, không cảnh báo", 1},
    {"heat",    "Làm nóng LM35 qua 50 °C (cốc nước nóng hoặc máy sấy tóc)", 60,
     "Có khung ALERT, độ trễ < 50 ms (STM32 đo), < 60 ms (logic analyzer)", 1},
    {"cool",    "Để LM35 nguội xuống dưới 48 °C", 60,
     "Cảnh báo tắt đúng ngưỡng trễ", 1},
    {"hover",   "Giữ nhiệt độ LM35 quanh 49–51 °C", 60,
     "Cảnh báo không nhấp nháy", 1},
    {"disturb", "Thổi quạt hoặc chạm tay vào LM35 (không để chạm ngưỡng)", 30,
     "Không có cảnh báo giả khi nhiệt độ chưa tới ngưỡng", 1},
    {"unplug",  "Rút LM35 khỏi mạch", 10,
     "Luôn có cờ lỗi, không có mẫu hợp lệ sai", 1},
};

const scenario_t *scenario_find(const char *name) {
    for (size_t i = 0; i < SCENARIO_COUNT; i++)
        if (!strcmp(SCENARIOS[i].name, name)) return &SCENARIOS[i];
    return NULL;
}
