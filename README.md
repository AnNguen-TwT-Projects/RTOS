# RTOS Temperature Acquisition with Hardware-in-the-Loop Verification

A FreeRTOS temperature data-acquisition system on an STM32F407VET6, verified by a Raspberry Pi acting as a hardware-in-the-loop (HIL) test bench. Course project for RTES335262 (Real-Time Embedded Systems).

The STM32 samples an LM35 sensor at 100 Hz, filters the signal, raises an alert when the temperature crosses a threshold, logs samples to SPI flash and streams everything over UART. The Raspberry Pi drives the analog input with a DAC (MCP4725), reads the UART stream and the alert pin, and checks timing, accuracy and data integrity against pass/fail limits.

## Features

- **Acquisition:** ADC1 triggered by a 100 Hz timer, DMA into a queue, 12-bit, valid range check with sensor-fault detection.
- **Processing:** 8-sample moving average, threshold 50.00 °C with 2.00 °C hysteresis, `ALERT_OUT` GPIO with crossing and alert timestamps.
- **Storage:** power-loss-tolerant ring log on a W25Q16 SPI flash (16-byte records, CRC16, wrap-around).
- **Protocol:** framed UART link (`0xA5`, type, length, payload, CRC-8) at 115200 8N1 with resynchronization.
- **RTOS:** FreeRTOS (CMSIS-RTOS v2), prioritized tasks, SPI mutex, IWDG liveness, DWT cycle profiling and rate-monotonic analysis helpers.
- **HIL bench (Pi, C):** DAC waveform scenarios (steady, heat, cool, hover, disturb, unplug), latency measurement, bit-error-rate test, logic-analyzer capture analysis and a pass/fail report.

All internal temperatures are in centi-degrees Celsius (2500 = 25.00 °C).

## Repository layout

```
firmware/
  app/       Pure C logic: ADC conversion, filter, threshold, frame codec, sample log, pipeline, echo, profiling/RMA
  drivers/   W25Q16 driver (bus-abstracted) and STM32 HAL transport
  rtos/      FreeRTOS tasks, DWT cycle counter, trace hooks (target only)
  tests/     Host unit tests (gcc, no hardware needed)
pi/
  src/       HIL logic (DAC, waveforms, scenarios, measurement, BER, link, logic-analyzer analysis, report, runner)
  platform/  Linux back ends: serial (termios), I2C, GPIO (character device v2), clock
  tests/     Host unit tests with injectable fakes
```

## Hardware

| Part | Role |
|---|---|
| Hshop STM32F407VET6 dev kit | Device under test (LQFP100, HSE 8 MHz, 168 MHz core) |
| LM35 | Temperature sensor, 10 mV/°C, powered from 5 V |
| W25Q16 | On-board SPI flash (SPI1: PB3/PB4/PB5, CS PB0) |
| Raspberry Pi | HIL test bench |
| MCP4725 | I2C DAC that emulates the sensor voltage |
| Logic analyzer, ST-Link | Independent latency measurement, programming/debug |

Key pins: ADC on PA1, UART to the Pi on USART2 (PA2/PA3), `ALERT_OUT` on PA4. ADC, UART and GPIO pins tolerate 3.3 V only.

## Building and testing

Host tests need only `gcc`; no hardware or `make` is required.

```sh
sh firmware/tests/run_tests.sh   # firmware logic
sh pi/tests/run_tests.sh         # Pi logic
```

Firmware for the board is built in STM32CubeIDE from a CubeMX project that includes `firmware/app`, `firmware/drivers` and `firmware/rtos`. The Pi tool is built on the Pi:

```sh
cd pi && make
./hil --mode dac --out results/run1 --la-csv capture.vcd --stm-rx-ok N --stm-crc-err M
./hil --mode lm35 --ref 25.0
```

Enable I2C and the UART (`/dev/serial0`) on the Pi first. See `pi/README.md` for options.

## UART protocol

Frame: `0xA5, type, len, payload[len], crc8(type, len, payload)`; CRC-8 polynomial 0x07, initial value 0.

| Type | Name | Payload |
|---|---|---|
| 0x01 | SAMPLE | seq u32, t_us u32, temp i16, flags u8 |
| 0x02 | ALERT | t_cross u32, t_alert u32, temp i16 |
| 0x10 / 0x11 | CMD_START / CMD_STOP | none |
| 0x12 / 0x13 | CMD_READ_LOG / LOG_RECORD | none / sample record |
| 0x14 | CMD_ERASE_LOG | none |
| 0x15 | CMD_LOAD | 1 byte, 0/1 |
| 0x16 / 0x17 | CMD_ECHO / ECHO_REPLY | echoed payload (used by the BER test) |
| 0x18 | PROF_REPORT | worst-case cycles per task and context switch |

Flags: bit 0 alarm, bit 1 sensor fault, bit 2 queue overflow. All integers are little-endian.

## Status

The firmware logic and the Pi logic are covered by host tests and pass. Not yet verified on hardware: `firmware/rtos/app_tasks.c` and `firmware/drivers/w25q_hal.c` (never compiled against the HAL), and the Pi `platform/*.c` back ends (never compiled on Linux). Echo frame types `0x16`/`0x17`, the MCP4725 address and the logic-analyzer file formats are assumptions awaiting confirmation.

## License

Released under the MIT License. See [LICENSE](LICENSE).
