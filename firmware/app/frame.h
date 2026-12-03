/* SPDX-License-Identifier: MIT */
#ifndef FRAME_H
#define FRAME_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Wire format: 0xA5, type, len, payload[len], crc8(type,len,payload). CRC-8 poly 0x07 init 0.
 * Multi-byte payload fields are little-endian. */
#define FRAME_SYNC        0xA5
#define FRAME_MAX_PAYLOAD 32
#define FRAME_RAW_MAX     (FRAME_MAX_PAYLOAD + 4)

#define FRAME_SAMPLE      0x01  /* seq u32, t_us u32, temp_centi i16, flags u8 */
#define FRAME_ALERT       0x02  /* t_cross_us u32, t_alert_us u32, temp_centi i16 */
#define FRAME_CMD_START   0x10
#define FRAME_CMD_STOP    0x11
#define FRAME_CMD_READ_LOG 0x12
#define FRAME_LOG_RECORD  0x13
#define FRAME_CMD_ERASE_LOG 0x14
#define FRAME_CMD_LOAD    0x15  /* payload: 1 byte 0/1 */

#define FLAG_ALARM        0x01
#define FLAG_SENSOR_FAULT 0x02
#define FLAG_QUEUE_OVERFLOW 0x04

typedef struct { uint8_t type, len; uint8_t payload[FRAME_MAX_PAYLOAD]; } frame_t;

/* Returns bytes written, or 0 if len > FRAME_MAX_PAYLOAD. */
size_t  frame_encode(uint8_t type, const uint8_t *payload, uint8_t len, uint8_t *out);
uint8_t crc8(const uint8_t *data, size_t n);

enum { FP_SYNC = 0, FP_TYPE, FP_LEN, FP_PAYLOAD, FP_CRC };

typedef struct {
    uint8_t state, type, len, idx;
    uint8_t buf[FRAME_MAX_PAYLOAD];
    uint8_t raw[FRAME_RAW_MAX];   /* bytes since the candidate sync, for resync replay */
    uint8_t rawlen;
    uint8_t replay;               /* internal: >0 while replaying a failed candidate */
    uint32_t crc_errors;          /* frames dropped for bad CRC (not counted during replay) */
} frame_parser_t;

void frame_parser_init(frame_parser_t *p);
/* true when a complete valid frame was just received into *out. */
bool frame_feed(frame_parser_t *p, uint8_t byte, frame_t *out);

#endif
