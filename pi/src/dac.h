/* SPDX-License-Identifier: MIT */
#ifndef PI_DAC_H
#define PI_DAC_H
#include <stddef.h>
#include <stdint.h>

/* MCP4725 12-bit I2C DAC, fast-mode writes. The bus is injected (real: platform/i2c_linux.c). */
enum { DAC_OK = 0, DAC_ERR_RANGE = -1, DAC_ERR_IO = -2 };

typedef struct {
    /* SMBus-style block write: START, addr, cmd, data[len], STOP. Returns 0 on ACK, nonzero on error. */
    int (*write_block)(void *ctx, uint8_t addr, uint8_t cmd, const uint8_t *data, size_t len);
    void *ctx;
} i2c_bus_t;

typedef struct { const i2c_bus_t *bus; uint8_t addr; double vref; } mcp4725_t;

int    dac_volts_to_code(double volts, double vref);   /* nearest, clamped to 0..4095 */
double dac_centi_to_volts(int centi);                  /* LM35 emulation: 10 mV per degC */

void mcp4725_init(mcp4725_t *d, const i2c_bus_t *bus, uint8_t addr, double vref);
int  mcp4725_write_code(mcp4725_t *d, int code);       /* DAC_ERR_RANGE (bus untouched) / DAC_ERR_IO */
int  mcp4725_write_centi(mcp4725_t *d, int centi);

#endif
