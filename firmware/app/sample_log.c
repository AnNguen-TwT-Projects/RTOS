/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "sample_log.h"

static uint16_t crc16(const uint8_t *d, size_t n) { /* CRC-16/CCITT-FALSE */
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        c ^= (uint16_t)d[i] << 8;
        for (int b = 0; b < 8; b++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}

static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void encode(const sample_t *s, uint8_t r[SL_RECORD_SIZE]) {
    memset(r, 0, SL_RECORD_SIZE);
    put32(r, s->seq); put32(r + 4, s->t_us);
    r[8] = (uint8_t)((uint16_t)s->temp_centi & 0xFF);
    r[9] = (uint8_t)((uint16_t)s->temp_centi >> 8);
    r[10] = s->flags;
    uint16_t c = crc16(r, 14);
    r[14] = (uint8_t)(c & 0xFF); r[15] = (uint8_t)(c >> 8);
}

static int blank(const uint8_t r[SL_RECORD_SIZE]) {
    for (int i = 0; i < (int)SL_RECORD_SIZE; i++) if (r[i] != 0xFF) return 0;
    return 1;
}

/* 1 = valid record decoded into *s, 0 = blank/corrupt, -1 = flash error */
static int load_slot(const sl_t *l, uint32_t slot, sample_t *s) {
    uint8_t r[SL_RECORD_SIZE];
    if (l->ops->read(slot * SL_RECORD_SIZE, r, SL_RECORD_SIZE)) return -1;
    if (blank(r)) return 0;
    uint16_t c = (uint16_t)(r[14] | r[15] << 8);
    if (crc16(r, 14) != c) return 0;
    s->seq = get32(r); s->t_us = get32(r + 4);
    s->temp_centi = (int16_t)(uint16_t)(r[8] | r[9] << 8);
    s->flags = r[10];
    return 1;
}

static uint32_t slots(const sl_t *l) { return l->sectors * SL_RECORDS_PER_SECTOR; }

int sl_init(sl_t *l, const flash_ops_t *ops, uint32_t sectors) {
    l->ops = ops; l->sectors = sectors; l->next_seq = 0; l->next_slot = 0; l->count = 0;
    int have = 0; uint32_t best_seq = 0, best_slot = 0;
    for (uint32_t i = 0; i < slots(l); i++) {
        sample_t s; int r = load_slot(l, i, &s);
        if (r < 0) return -1;
        if (r == 0) continue;
        l->count++;
        if (!have || s.seq > best_seq) { have = 1; best_seq = s.seq; best_slot = i; }
    }
    if (have) { l->next_seq = best_seq + 1; l->next_slot = (best_slot + 1) % slots(l); }
    return 0;
}

int sl_append(sl_t *l, const sample_t *s) {
    uint8_t r[SL_RECORD_SIZE];
    if (!l->ops || slots(l) == 0) return -1;   /* flash init failed: sl_init never ran */
    for (uint32_t tries = 0; ; tries++) {
        if (tries > slots(l)) return -1;
        uint32_t slot = l->next_slot;
        if (slot % SL_RECORDS_PER_SECTOR == 0) {
            for (uint32_t i = 0; i < SL_RECORDS_PER_SECTOR; i++) { /* records lost to erase */
                sample_t tmp; if (load_slot(l, slot + i, &tmp) == 1) l->count--;
            }
            if (l->ops->erase_sector(slot * SL_RECORD_SIZE)) return -1;
        }
        if (l->ops->read(slot * SL_RECORD_SIZE, r, SL_RECORD_SIZE)) return -1;
        if (blank(r)) break;
        l->next_slot = (slot + 1) % slots(l);   /* torn/leftover slot: skip it */
    }
    sample_t rec = *s; rec.seq = l->next_seq;
    encode(&rec, r);
    uint32_t slot = l->next_slot;
    l->next_slot = (slot + 1) % slots(l);
    if (l->ops->program_page(slot * SL_RECORD_SIZE, r, SL_RECORD_SIZE)) return -1;
    l->next_seq++; l->count++;
    return 0;
}

int sl_read(sl_t *l, uint32_t index, sample_t *out) {
    uint32_t seen = 0;
    for (uint32_t i = 0; i < slots(l); i++) {   /* oldest slot is the one after next_slot */
        uint32_t slot = (l->next_slot + i) % slots(l);
        sample_t s; int r = load_slot(l, slot, &s);
        if (r < 0) return -1;
        if (r == 0) continue;
        if (seen++ == index) { *out = s; return 0; }
    }
    return 1;
}

uint32_t sl_count(const sl_t *l) { return l->count; }
