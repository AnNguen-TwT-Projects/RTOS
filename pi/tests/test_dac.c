/* SPDX-License-Identifier: MIT */
#include "minitest.h"
#include "dac.h"

typedef struct { int calls; uint8_t addr, cmd, data; int fail; } fbus_t;
static int fb_write(void *c, uint8_t addr, uint8_t cmd, const uint8_t *d, size_t len) {
    fbus_t *b = c;
    if (b->fail) return -1;
    b->calls++; b->addr = addr; b->cmd = cmd; b->data = d[0];
    return len == 1 ? 0 : -1;
}

static void test_volts_to_code_25c(void) { CHECK_EQ_INT(dac_volts_to_code(0.25, 3.3), 310); }
static void test_volts_clamped(void) {
    CHECK_EQ_INT(dac_volts_to_code(-1.0, 3.3), 0);
    CHECK_EQ_INT(dac_volts_to_code(9.0, 3.3), 4095);
}
static void test_centi_to_volts(void) { CHECK(dac_centi_to_volts(2500) == 0.25); }
static void test_write_code_fast_mode(void) {
    fbus_t fb = {0}; i2c_bus_t bus = { fb_write, &fb }; mcp4725_t d;
    mcp4725_init(&d, &bus, 0x60, 3.3);
    CHECK_EQ_INT(mcp4725_write_code(&d, 0x123), DAC_OK);
    CHECK_EQ_INT(fb.addr, 0x60); CHECK_EQ_INT(fb.cmd, 0x01); CHECK_EQ_INT(fb.data, 0x23);
}
static void test_write_code_out_of_range(void) {
    fbus_t fb = {0}; i2c_bus_t bus = { fb_write, &fb }; mcp4725_t d;
    mcp4725_init(&d, &bus, 0x60, 3.3);
    CHECK_EQ_INT(mcp4725_write_code(&d, 4096), DAC_ERR_RANGE);
    CHECK_EQ_INT(mcp4725_write_code(&d, -1), DAC_ERR_RANGE);
    CHECK_EQ_INT(fb.calls, 0);
}
static void test_nack_reports_io_error(void) {
    fbus_t fb = {0}; fb.fail = 1; i2c_bus_t bus = { fb_write, &fb }; mcp4725_t d;
    mcp4725_init(&d, &bus, 0x60, 3.3);
    CHECK_EQ_INT(mcp4725_write_code(&d, 100), DAC_ERR_IO);
}
static void test_write_centi_uses_converted_code(void) {
    fbus_t fb = {0}; i2c_bus_t bus = { fb_write, &fb }; mcp4725_t d;
    mcp4725_init(&d, &bus, 0x60, 3.3);
    CHECK_EQ_INT(mcp4725_write_centi(&d, 2500), DAC_OK);
    CHECK_EQ_INT(fb.cmd, 310 >> 8); CHECK_EQ_INT(fb.data, 310 & 0xFF);
}
TEST_MAIN(RUN(test_volts_to_code_25c); RUN(test_volts_clamped); RUN(test_centi_to_volts);
          RUN(test_write_code_fast_mode); RUN(test_write_code_out_of_range);
          RUN(test_nack_reports_io_error); RUN(test_write_centi_uses_converted_code);)
