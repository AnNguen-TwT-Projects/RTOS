from dataclasses import dataclass


@dataclass(frozen=True)
class Scenario:
    name: str
    thao_tac: str      # what the operator does to the sensor (lm35 mode)
    duration_s: int
    kiem: str          # what must hold for the scenario to pass
    dac: bool = True   # can be run automatically through the DAC


SCENARIOS = {
    "steady": Scenario(
        "steady", "Để LM35 ở nhiệt độ phòng 60 giây", 60,
        "Nhiễu đỉnh–đỉnh < 0,5 °C, không cảnh báo"),
    "heat": Scenario(
        "heat", "Làm nóng LM35 qua 50 °C (cốc nước nóng hoặc máy sấy tóc)", 60,
        "Có khung ALERT, độ trễ < 50 ms (STM32 đo), < 60 ms (logic analyzer)"),
    "cool": Scenario(
        "cool", "Để LM35 nguội xuống dưới 48 °C", 60,
        "Cảnh báo tắt đúng ngưỡng trễ"),
    "hover": Scenario(
        "hover", "Giữ nhiệt độ LM35 quanh 49–51 °C", 60,
        "Cảnh báo không nhấp nháy"),
    "disturb": Scenario(
        "disturb", "Thổi quạt hoặc chạm tay vào LM35 (không để chạm ngưỡng)", 30,
        "Không có cảnh báo giả khi nhiệt độ chưa tới ngưỡng"),
    "unplug": Scenario(
        "unplug", "Rút LM35 khỏi mạch", 10,
        "Luôn có cờ lỗi, không có mẫu hợp lệ sai"),
}
