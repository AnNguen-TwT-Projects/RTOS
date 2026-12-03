/* SPDX-License-Identifier: MIT */
#ifndef W25Q_H
#define W25Q_H
#include <stdint.h>
#include "../app/flash_ops.h"

/* Transport abstraction: the HAL adapter (w25q_hal.c) fills this in on the
 * target; tests supply a simulated chip. */
typedef struct {
    void (*cs)(void *ctx, int level);                       /* 0 = select */
    int (*xfer)(void *ctx, const uint8_t *tx, uint8_t *rx, uint32_t len); /* tx or rx may be NULL; 0 = ok */
    void *ctx;
    uint32_t max_polls;                                      /* BUSY poll limit before timeout; 0 = default */
} w25q_bus_t;

#define W25Q_ERR_IO      (-1)
#define W25Q_ERR_TIMEOUT (-2)
#define W25Q_ERR_ID      (-3)
#define W25Q_ERR_ARG     (-4)

/* Reads the JEDEC ID (EF 40 15 for W25Q16); returns 0 if it matches. */
int w25q_init(const w25q_bus_t *bus);
const flash_ops_t *w25q_ops(void);

#endif
