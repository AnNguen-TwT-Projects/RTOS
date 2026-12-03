# pi: bộ kiểm thử phía Raspberry Pi (C)

Toàn bộ code viết bằng C. Logic nằm trong `src/` và dùng chung `firmware/app/frame.c` với firmware;
phần chỉ có trên Linux nằm riêng trong `platform/` (serial, I2C, GPIO, đồng hồ).

## Test trên PC (không cần phần cứng)

```
sh pi/tests/run_tests.sh        # test của Pi
sh firmware/tests/run_tests.sh  # test của firmware
```

## Build và chạy trên Pi

```
cd pi && make            # tạo ./hil (cần gcc, make, header linux/i2c-dev.h và linux/gpio.h)
./hil --mode dac --out ../docs/results/<ngày> --la-csv capture.vcd --stm-rx-ok N --stm-crc-err M
./hil --mode lm35 --ref 25.0
```

Bật I2C và UART (`/dev/serial0`) trên Pi. Mặc định ALERT_OUT là GPIO17 (`--alert-pin`), GPIO chip
`/dev/gpiochip0` (`--gpiochip`; Pi 5 dùng chip khác), I2C bus 1, MCP4725 ở `0x60` (`--dac-addr`).

## Chưa kiểm chứng

- `platform/*.c` chưa được biên dịch lần nào (máy phát triển là Windows, WSL không chạy được); lần
  `make` đầu tiên trên Pi có thể lộ lỗi biên dịch hoặc chạy.
- Giả thiết chờ xác nhận: lệnh echo `0x16/0x17`; địa chỉ MCP4725 `0x60`; định dạng bản bắt logic
  analyzer (CSV có tiêu đề, CSV Saleae, VCD sigrok).
- Bản bắt độ trễ phải bắt đầu từ lúc bắt đầu kịch bản `heat`: điểm dừng I2C thứ `cross_write_index`
  là lệnh ghi DAC vượt ngưỡng.

## License

MIT, see `../LICENSE`.
