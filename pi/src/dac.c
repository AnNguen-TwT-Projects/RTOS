/* SPDX-License-Identifier: MIT */
#include <math.h>
#include "dac.h"

int dac_volts_to_code(double volts, double vref) {
    double c = floor(volts / vref * 4095.0 + 0.5);
    if (c < 0) return 0;
    if (c > 4095) return 4095;
    return (int)c;
}

double dac_centi_to_volts(int centi) { return centi / 10000.0; }

void mcp4725_init(mcp4725_t *d, const i2c_bus_t *bus, uint8_t addr, double vref) {
    d->bus = bus; d->addr = addr; d->vref = vref;
}

int mcp4725_write_code(mcp4725_t *d, int code) {
    if (code < 0 || code > 4095) return DAC_ERR_RANGE;
    uint8_t lo = (uint8_t)(code & 0xFF);
    /* fast mode: byte1 = 0000_D11..D8 (cmd), byte2 = D7..D0 */
    if (d->bus->write_block(d->bus->ctx, d->addr, (uint8_t)((code >> 8) & 0x0F), &lo, 1) != 0)
        return DAC_ERR_IO;
    return DAC_OK;
}

int mcp4725_write_centi(mcp4725_t *d, int centi) {
    return mcp4725_write_code(d, dac_volts_to_code(dac_centi_to_volts(centi), d->vref));
}
