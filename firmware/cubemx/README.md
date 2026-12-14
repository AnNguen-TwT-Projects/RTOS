# rtos_temp (STM32F407VET6, HSE 8 MHz, 168 MHz)

Project sinh bằng STM32CubeMX (CLI) từ `rtos_temp.ioc`, toolchain Makefile, gói STM32Cube FW_F4 V1.28.3.

## Build
```
export PATH="/c/msys64/usr/bin:$PATH"   # có make (MSYS2); arm-none-eabi-gcc 12.2 đã nằm trong PATH
make -j8                                # ra build/rtos_temp.elf / .hex / .bin
```
Kết quả đã build: text 27992, data 16, bss 30336 byte.

## Sinh lại code sau khi sửa .ioc
CubeMX ghi đè Makefile và file sinh ra. Sau khi sinh lại, chạy `node apply-patches.js` để gắn lại phần nối source
(`../app`, `../drivers`, `../rtos`, `app_start()`, hook trace). Script an toàn khi chạy nhiều lần.

## Ghi chú
- `rtos/tasks.c` đã đổi tên thành `rtos/app_tasks.c` vì trùng tên `tasks.c` của FreeRTOS (cả hai cùng ra `build/tasks.o`). Header vẫn là `tasks.h`.
- `defaultTask` do CubeMX tạo sẽ tự thoát ngay (`osThreadExit()`); các task thật do `app_start()` tạo.
- Nạp: ST-Link (SWD) với `build/rtos_temp.elf` hoặc `.hex`.
