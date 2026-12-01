# hil: bộ kiểm thử phía Raspberry Pi

Viết và kiểm trên PC, chép sang Pi sau. Phần cứng (pyserial, smbus2, lgpio) chỉ import khi chạy thật.

## Kiểm trên PC (không cần pytest)

```
python -m hil.tests.run_local
sh firmware/tests/run_tests.sh      # test C bằng gcc
```

## Trên Pi

```
pip install -r hil/requirements.txt
pytest hil/tests
python -m hil.run_all --mode dac --out docs/results/<ngày> --la-csv capture.vcd --stm-rx-ok N --stm-crc-err M
python -m hil.run_all --mode lm35 --ref 25.0
```

Cần bật I2C và UART (`/dev/serial0`) trên Pi; chân ALERT_OUT mặc định GPIO17 (`--alert-pin`).

## Giả thiết chờ xác nhận

- Lệnh echo `0x16`/`0x17`; địa chỉ MCP4725 `0x60`; định dạng bản bắt logic analyzer (CSV có tiêu đề, CSV Saleae, VCD sigrok).
- Bản bắt độ trễ phải bắt đầu từ lúc bắt đầu kịch bản `heat`: điểm dừng I2C thứ `cross_write_index` là lệnh ghi DAC vượt ngưỡng.
