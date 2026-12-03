/* SPDX-License-Identifier: MIT */
#ifndef SAMPLE_LOG_H
#define SAMPLE_LOG_H
#include <stdint.h>
#include "flash_ops.h"

#define SL_RECORD_SIZE      16u
#define SL_SECTOR_SIZE      4096u
#define SL_RECORDS_PER_SECTOR (SL_SECTOR_SIZE / SL_RECORD_SIZE)

typedef struct { uint32_t seq, t_us; int16_t temp_centi; uint8_t flags; } sample_t;
typedef struct { const flash_ops_t *ops; uint32_t sectors, next_seq, next_slot, count; } sl_t;

/* Scan flash; 0 = OK. Records with bad CRC or blank slots are skipped. */
int      sl_init(sl_t *l, const flash_ops_t *ops, uint32_t sectors);
int      sl_append(sl_t *l, const sample_t *s);
/* index 0 = oldest remaining record; 0 = OK, nonzero if out of range. */
int      sl_read(sl_t *l, uint32_t index, sample_t *out);
uint32_t sl_count(const sl_t *l);

#endif
