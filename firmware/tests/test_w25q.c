/* SPDX-License-Identifier: MIT */
#include <stdlib.h>
#include <string.h>
#include "minitest.h"
#include "w25q.h"

/* Simulated W25Q16: byte-stream state machine driven through the bus transport. */
#define SZ 0x200000u
typedef struct {
    uint8_t mem[SZ]; uint8_t cmd; int pos; uint32_t addr; int wel; int busy_reads;
    int busy_after_op; int fail_xfer; int polls_stuck; uint8_t id[3];
} chip_t;
static void c_cs(void *c, int lvl) { chip_t *x = c; if (lvl == 0) { x->cmd = 0; x->pos = 0; x->addr = 0; } }
static int c_xfer(void *c, const uint8_t *tx, uint8_t *rx, uint32_t len) {
    chip_t *x = c; if (x->fail_xfer) return -1;
    for (uint32_t i = 0; i < len; i++, x->pos++) {
        uint8_t in = tx ? tx[i] : 0, out = 0xFF;
        if (x->pos == 0) {
            x->cmd = in;
            if (in == 0x06) x->wel = 1;
        } else if (x->cmd == 0x9F) { out = x->pos <= 3 ? x->id[x->pos - 1] : 0; }
        else if (x->cmd == 0x05) {
            out = 0;
            if (x->polls_stuck || x->busy_reads > 0) { out = 1; if (!x->polls_stuck) x->busy_reads--; }
        } else if (x->pos <= 3) { x->addr = (x->addr << 8) | in; }
        else if (x->cmd == 0x03) { out = x->mem[x->addr++ % SZ]; }
        else if (x->cmd == 0x02 && x->wel) {
            uint32_t a = (x->addr & ~0xFFu) | ((x->addr + (uint32_t)(x->pos - 4)) & 0xFF);
            x->mem[a] &= in;
        }
        if (x->cmd == 0x20 && x->pos == 3 && x->wel) {
            memset(&x->mem[x->addr & ~0xFFFu], 0xFF, 4096); x->wel = 0; x->busy_reads = x->busy_after_op;
        }
        if (rx) rx[i] = out;
    }
    if (x->cmd == 0x02 && x->pos > 4) { x->wel = 0; x->busy_reads = x->busy_after_op; }
    return 0;
}
static chip_t *new_chip(void) {
    chip_t *x = calloc(1, sizeof *x); memset(x->mem, 0xFF, SZ);
    x->id[0] = 0xEF; x->id[1] = 0x40; x->id[2] = 0x15; return x;
}
static w25q_bus_t bus_of(chip_t *x) { w25q_bus_t b = { c_cs, c_xfer, x, 1000 }; return b; }

static void test_init_checks_jedec(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x);
    CHECK_EQ_INT(w25q_init(&b), 0);
    x->id[2] = 0x16; CHECK_EQ_INT(w25q_init(&b), W25Q_ERR_ID);
    x->id[2] = 0x15; x->fail_xfer = 1; CHECK_EQ_INT(w25q_init(&b), W25Q_ERR_IO);
    CHECK_EQ_INT(w25q_init(NULL), W25Q_ERR_ARG);
    free(x);
}
static void test_program_read_roundtrip(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b);
    const flash_ops_t *o = w25q_ops(); uint8_t w[256], r[256];
    for (int i = 0; i < 256; i++) w[i] = (uint8_t)i;
    CHECK_EQ_INT(o->program_page(0x1F0000, w, 256), 0);
    CHECK_EQ_INT(o->read(0x1F0000, r, 256), 0);
    CHECK(memcmp(w, r, 256) == 0);
    free(x);
}
static void test_erase_sector_restores_ff(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b);
    const flash_ops_t *o = w25q_ops(); uint8_t w[16] = {0}, r[16];
    o->program_page(0x3000 + 256, w, 16);
    CHECK_EQ_INT(o->erase_sector(0x3ABC), 0);          /* any address inside the sector */
    o->read(0x3000 + 256, r, 16);
    int ff = 1; for (int i = 0; i < 16; i++) ff &= r[i] == 0xFF;
    CHECK(ff); free(x);
}
static void test_waits_for_busy(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b); x->busy_after_op = 5;
    uint8_t w[4] = {1, 2, 3, 4};
    CHECK_EQ_INT(w25q_ops()->program_page(0, w, 4), 0);
    CHECK_EQ_INT(x->busy_reads, 0);                    /* returned only after BUSY cleared */
    free(x);
}
static void test_timeout_when_stuck_busy(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b); x->polls_stuck = 1;
    uint8_t w[4] = {0};
    CHECK_EQ_INT(w25q_ops()->program_page(0, w, 4), W25Q_ERR_TIMEOUT);
    free(x);
}
static void test_rejects_bad_args(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b);
    const flash_ops_t *o = w25q_ops(); uint8_t w[300] = {0};
    CHECK_EQ_INT(o->program_page(0xF0, w, 32), W25Q_ERR_ARG);        /* crosses page */
    CHECK_EQ_INT(o->program_page(0, w, 257), W25Q_ERR_ARG);
    CHECK_EQ_INT(o->program_page(0x200000, w, 1), W25Q_ERR_ARG);
    CHECK_EQ_INT(o->read(0x1FFFFF, w, 2), W25Q_ERR_ARG);
    CHECK_EQ_INT(o->erase_sector(0x200000), W25Q_ERR_ARG);
    free(x);
}
static void test_bus_error_propagates(void) {
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b); x->fail_xfer = 1;
    uint8_t w[4] = {0};
    CHECK_EQ_INT(w25q_ops()->program_page(0, w, 4), W25Q_ERR_IO);
    CHECK_EQ_INT(w25q_ops()->erase_sector(0), W25Q_ERR_IO);
    CHECK_EQ_INT(w25q_ops()->read(0, w, 4), W25Q_ERR_IO);
    free(x);
}
static void test_sample_log_on_driver(void) { /* end-to-end sanity: sector-aligned erase+program pattern */
    chip_t *x = new_chip(); w25q_bus_t b = bus_of(x); w25q_init(&b);
    const flash_ops_t *o = w25q_ops(); uint8_t w[16], r[16];
    for (int i = 0; i < 16; i++) w[i] = (uint8_t)(0xA0 + i);
    CHECK_EQ_INT(o->erase_sector(0), 0);
    CHECK_EQ_INT(o->program_page(0xF0, w, 16), 0);
    CHECK_EQ_INT(o->read(0xF0, r, 16), 0); CHECK(memcmp(w, r, 16) == 0);
    free(x);
}
TEST_MAIN(RUN(test_init_checks_jedec); RUN(test_program_read_roundtrip); RUN(test_erase_sector_restores_ff);
          RUN(test_waits_for_busy); RUN(test_timeout_when_stuck_busy); RUN(test_rejects_bad_args);
          RUN(test_bus_error_propagates); RUN(test_sample_log_on_driver);)
