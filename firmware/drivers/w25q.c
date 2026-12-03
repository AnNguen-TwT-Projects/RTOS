/* SPDX-License-Identifier: MIT */
#include "w25q.h"

#define CMD_JEDEC 0x9F
#define CMD_READ  0x03
#define CMD_WREN  0x06
#define CMD_PP    0x02
#define CMD_SE    0x20
#define CMD_RDSR  0x05
#define SR_BUSY   0x01
#define PAGE_SIZE 256u
#define SECTOR_SIZE 4096u
#define FLASH_SIZE 0x200000u
#define DEFAULT_POLLS 4000000u

static w25q_bus_t g_bus;
static int g_ready;

static int xfer(const uint8_t *tx, uint8_t *rx, uint32_t n) {
    return g_bus.xfer(g_bus.ctx, tx, rx, n) == 0 ? 0 : W25Q_ERR_IO;
}
static int cmd_only(uint8_t c) {
    g_bus.cs(g_bus.ctx, 0);
    int r = xfer(&c, 0, 1);
    g_bus.cs(g_bus.ctx, 1);
    return r;
}
static int read_sr(uint8_t *sr) {
    uint8_t tx[2] = {CMD_RDSR, 0}, rx[2] = {0, 0};
    g_bus.cs(g_bus.ctx, 0);
    int r = xfer(tx, rx, 2);
    g_bus.cs(g_bus.ctx, 1);
    *sr = rx[1];
    return r;
}
static int wait_ready(void) {
    uint32_t n = g_bus.max_polls ? g_bus.max_polls : DEFAULT_POLLS;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t sr;
        int r = read_sr(&sr);
        if (r) return r;
        if (!(sr & SR_BUSY)) return 0;
    }
    return W25Q_ERR_TIMEOUT;
}
static int addr_cmd(uint8_t c, uint32_t a, const uint8_t *data, uint32_t len, uint8_t *out) {
    uint8_t h[4] = {c, (uint8_t)(a >> 16), (uint8_t)(a >> 8), (uint8_t)a};
    int r;
    g_bus.cs(g_bus.ctx, 0);
    r = xfer(h, 0, 4);
    if (!r && len) r = data ? xfer(data, 0, len) : xfer(0, out, len);
    g_bus.cs(g_bus.ctx, 1);
    return r;
}

int w25q_init(const w25q_bus_t *bus) {
    if (!bus || !bus->cs || !bus->xfer) return W25Q_ERR_ARG;
    g_bus = *bus; g_ready = 0;
    uint8_t tx[4] = {CMD_JEDEC, 0, 0, 0}, rx[4] = {0};
    g_bus.cs(g_bus.ctx, 0);
    int r = xfer(tx, rx, 4);
    g_bus.cs(g_bus.ctx, 1);
    if (r) return r;
    if (rx[1] != 0xEF || rx[2] != 0x40 || rx[3] != 0x15) return W25Q_ERR_ID;
    g_ready = 1;
    return 0;
}

static int op_read(uint32_t addr, uint8_t *buf, uint32_t len) {
    if (!g_ready || !buf || addr > FLASH_SIZE || len > FLASH_SIZE - addr) return W25Q_ERR_ARG;
    if (!len) return 0;
    int r = wait_ready();
    return r ? r : addr_cmd(CMD_READ, addr, 0, len, buf);
}
static int op_program_page(uint32_t addr, const uint8_t *buf, uint32_t len) {
    if (!g_ready || !buf || !len || len > PAGE_SIZE || addr >= FLASH_SIZE) return W25Q_ERR_ARG;
    if ((addr % PAGE_SIZE) + len > PAGE_SIZE) return W25Q_ERR_ARG;   /* would wrap inside the page */
    int r = wait_ready();
    if (!r) r = cmd_only(CMD_WREN);
    if (!r) r = addr_cmd(CMD_PP, addr, buf, len, 0);
    return r ? r : wait_ready();
}
static int op_erase_sector(uint32_t addr) {
    if (!g_ready || addr >= FLASH_SIZE) return W25Q_ERR_ARG;
    int r = wait_ready();
    if (!r) r = cmd_only(CMD_WREN);
    if (!r) r = addr_cmd(CMD_SE, addr & ~(SECTOR_SIZE - 1u), 0, 0, 0);
    return r ? r : wait_ready();
}

static const flash_ops_t OPS = { op_read, op_program_page, op_erase_sector };
const flash_ops_t *w25q_ops(void) { return &OPS; }
