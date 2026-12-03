/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "fake_flash.h"

static uint8_t mem[FAKE_FLASH_SIZE];
static int fail_budget = -1;

static int f_read(uint32_t addr, uint8_t *buf, uint32_t len) {
    if (addr + len > FAKE_FLASH_SIZE) return -1;
    memcpy(buf, mem + addr, len);
    return 0;
}
static int f_program(uint32_t addr, const uint8_t *buf, uint32_t len) {
    if (addr + len > FAKE_FLASH_SIZE) return -1;
    if ((addr / 256) != ((addr + len - 1) / 256)) return -1; /* page crossing */
    for (uint32_t i = 0; i < len; i++) {
        if (fail_budget == 0) { fail_budget = -1; return -1; }
        if (fail_budget > 0) fail_budget--;
        mem[addr + i] &= buf[i];
    }
    return 0;
}
static int f_erase(uint32_t addr) {
    addr &= ~4095u;
    if (addr + 4096 > FAKE_FLASH_SIZE) return -1;
    memset(mem + addr, 0xFF, 4096);
    return 0;
}
static const flash_ops_t ops = { f_read, f_program, f_erase };

void fake_flash_reset(void) { memset(mem, 0xFF, sizeof mem); fail_budget = -1; }
const flash_ops_t *fake_flash_ops(void) { return &ops; }
uint8_t *fake_flash_data(void) { return mem; }
void fake_flash_fail_after(int n) { fail_budget = n; }
