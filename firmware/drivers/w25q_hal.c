/* SPDX-License-Identifier: MIT */
/* STM32 HAL transport for w25q.c (target only, not host-tested).
 * Pins per docs/pinmap.md: SPI1 on PB3/PB4/PB5, CS = PB0 (software). */
#include "main.h"
#include "w25q.h"

extern SPI_HandleTypeDef hspi1;
#define F_CS_PORT GPIOB
#define F_CS_PIN  GPIO_PIN_0

static void hal_cs(void *c, int lvl) { (void)c; HAL_GPIO_WritePin(F_CS_PORT, F_CS_PIN, lvl ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static int hal_xfer(void *c, const uint8_t *tx, uint8_t *rx, uint32_t len) {
    (void)c;
    HAL_StatusTypeDef s;
    if (tx && rx) s = HAL_SPI_TransmitReceive(&hspi1, (uint8_t *)tx, rx, (uint16_t)len, 100);
    else if (tx)  s = HAL_SPI_Transmit(&hspi1, (uint8_t *)tx, (uint16_t)len, 100);
    else          s = HAL_SPI_Receive(&hspi1, rx, (uint16_t)len, 100);
    return s == HAL_OK ? 0 : -1;
}
int w25q_hal_init(void) {
    w25q_bus_t b = { hal_cs, hal_xfer, 0, 0 };
    hal_cs(0, 1);
    return w25q_init(&b);
}
