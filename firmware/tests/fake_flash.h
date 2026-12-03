/* SPDX-License-Identifier: MIT */
#ifndef FAKE_FLASH_H
#define FAKE_FLASH_H
#include <stdint.h>
#include "flash_ops.h"

#define FAKE_FLASH_SIZE (4u * 4096u)

void fake_flash_reset(void);                 /* all 0xFF, no failure armed */
const flash_ops_t *fake_flash_ops(void);
uint8_t *fake_flash_data(void);              /* raw access for corruption tests */
/* After n more programmed bytes the program call stops mid-way and returns -1 (power loss). */
void fake_flash_fail_after(int n_bytes);

#endif
