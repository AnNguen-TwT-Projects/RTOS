/* SPDX-License-Identifier: MIT */
#ifndef FLASH_OPS_H
#define FLASH_OPS_H
#include <stdint.h>

typedef struct {
    int (*read)(uint32_t addr, uint8_t *buf, uint32_t len);
    /* only clears bits (1->0); must not cross a 256-byte page */
    int (*program_page)(uint32_t addr, const uint8_t *buf, uint32_t len);
    /* erases the 4096-byte sector containing addr to 0xFF */
    int (*erase_sector)(uint32_t addr);
} flash_ops_t;

#endif
