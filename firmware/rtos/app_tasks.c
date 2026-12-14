/* SPDX-License-Identifier: MIT */
/* Target-only (CMSIS-RTOS v2 + STM32 HAL); the logic lives in app/*.c and is host-tested.
 * Pins per docs/pinmap.md: ADC1_IN1=PA1, USART2=PA2/PA3, ALERT_OUT=PA4, LED=PA6. */
#include "main.h"
#include "cmsis_os2.h"
#include "tasks.h"
#include "dwt.h"
#include "pipeline.h"
#include "sample_log.h"
#include "frame.h"
#include "echo.h"
#include "w25q.h"
#include "trace.h"
#include "profile.h"

#define FRAME_PROF_REPORT 0x18   /* 4 x u32 worst-case cycles: process, store, comm, switch */
static prof_t g_prof_task[3];   /* 0 process, 1 store, 2 comm */

extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim2;     /* 100 Hz ADC trigger (TRGO) */
extern TIM_HandleTypeDef htim5;     /* free-running 1 MHz, 32-bit */
extern UART_HandleTypeDef huart2;
extern IWDG_HandleTypeDef hiwdg;
int w25q_hal_init(void);

#define ALERT_PORT GPIOA
#define ALERT_PIN  GPIO_PIN_4
#define ALIVE_ACQ 1u
#define ALIVE_PRO 2u
#define ALIVE_STO 4u
#define ALIVE_ALL (ALIVE_ACQ | ALIVE_PRO | ALIVE_STO)

echo_stats_t g_echo_stats;

/* USART2 receive: the ISR drains the data register into a ring buffer so no byte is lost
 * between task_comm runs (the 1-byte hardware buffer overruns at 87 us/byte otherwise). */
#define RX_RING 256u
static volatile uint8_t rx_ring[RX_RING];
static volatile uint16_t rx_head, rx_tail;
volatile uint32_t g_rx_bytes, g_rx_ore, g_rx_drop;   /* not static: read over ST-Link */

void USART2_IRQHandler(void) {
    uint32_t sr = USART2->SR;
    if (sr & (USART_SR_RXNE | USART_SR_ORE)) {
        uint8_t b = (uint8_t)USART2->DR;             /* reading DR also clears ORE */
        if (sr & USART_SR_ORE) g_rx_ore++;
        if (sr & USART_SR_RXNE) {
            g_rx_bytes++;
            uint16_t next = (uint16_t)((rx_head + 1u) % RX_RING);
            if (next != rx_tail) { rx_ring[rx_head] = b; rx_head = next; } else g_rx_drop++;
        }
    }
}

static bool rx_get(uint8_t *b) {
    if (rx_tail == rx_head) return false;
    *b = rx_ring[rx_tail]; rx_tail = (uint16_t)((rx_tail + 1u) % RX_RING);
    return true;
}

typedef struct { sample_t s; bool alert; uint32_t t_cross, t_alert; } out_item_t;

static osMessageQueueId_t q_raw, q_out, q_store, q_alert;
static osMutexId_t spi_mtx;
static osEventFlagsId_t alive;
/* Oversampling: TIM2 triggers 16 conversions per 10 ms sample; DMA fills adc_buf and the
 * transfer-complete callback averages them. Raw ADC noise here is white (~5 LSB rms), so x16
 * cuts it about 4x without changing the 100 Hz sample rate or the moving average (PIPE_WINDOW). */
#define ADC_OVERSAMPLE 16u
static volatile uint16_t adc_buf[ADC_OVERSAMPLE];
#define ADC_TRIM 2u                           /* conversions dropped at each end before averaging */
volatile uint16_t g_adc_avg;                  /* not static: read over ST-Link */
volatile uint16_t g_adc_spread_max;           /* largest max-min inside one 16-conversion window */
volatile uint32_t g_adc_glitch;               /* windows whose spread exceeded 100 counts */
static volatile uint32_t acq_seq, acq_dropped;
static volatile bool streaming, loading;
static sl_t g_log;

static uint32_t now_us(void) { return __HAL_TIM_GET_COUNTER(&htim5); }

/* ADC DMA transfer-complete: runs once per 10 ms TIM2 trigger. */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) {
    if (h != &hadc1) return;
    /* Trimmed mean: copy, sort (insertion), drop the 2 lowest and 2 highest, average the middle 12.
     * Rejects one or two bad conversions in a window that a plain mean would pass straight through
     * (seen as a +4 degC single-sample outlier about every 0.26 s). */
    uint16_t v[ADC_OVERSAMPLE];
    for (uint32_t i = 0; i < ADC_OVERSAMPLE; i++) v[i] = adc_buf[i];
    for (uint32_t i = 1; i < ADC_OVERSAMPLE; i++) {
        uint16_t x = v[i]; uint32_t j = i;
        while (j > 0 && v[j - 1] > x) { v[j] = v[j - 1]; j--; }
        v[j] = x;
    }
    uint16_t spread = (uint16_t)(v[ADC_OVERSAMPLE - 1] - v[0]);
    if (spread > g_adc_spread_max) g_adc_spread_max = spread;
    if (spread > 100u) g_adc_glitch++;            /* normal spread is ~30 counts */
    uint32_t sum = 0;
    for (uint32_t i = ADC_TRIM; i < ADC_OVERSAMPLE - ADC_TRIM; i++) sum += v[i];
    uint32_t n_mid = ADC_OVERSAMPLE - 2u * ADC_TRIM;
    g_adc_avg = (uint16_t)((sum + n_mid / 2u) / n_mid);
    raw_sample_t r = { acq_seq++, now_us(), g_adc_avg };
    if (osMessageQueuePut(q_raw, &r, 0, 0) != osOK) acq_dropped++;
}

static void task_acquire(void *a) {   /* highest priority: liveness only; sampling is interrupt driven */
    (void)a;
    for (;;) { osEventFlagsSet(alive, ALIVE_ACQ); osDelay(100); }
}

static void task_process(void *a) {
    (void)a; pipe_t p; pipe_init(&p); raw_sample_t r; uint32_t seen_drop = 0;
    for (;;) {
        if (osMessageQueueGet(q_raw, &r, 0, 200) != osOK) { osEventFlagsSet(alive, ALIVE_PRO); continue; }
        uint32_t c0 = dwt_cycles();
        while (seen_drop != acq_dropped) { pipe_note_drop(&p); seen_drop++; }
        pipe_out_t o; pipe_process(&p, &r, &o);
        out_item_t it = { o.s, false, 0, 0 };
        if (o.alert_rise) {
            HAL_GPIO_WritePin(ALERT_PORT, ALERT_PIN, GPIO_PIN_SET);
            it.alert = true; it.t_cross = o.t_cross_us; it.t_alert = now_us();
        }
        if (o.alert_fall) HAL_GPIO_WritePin(ALERT_PORT, ALERT_PIN, GPIO_PIN_RESET);
        osMessageQueuePut(q_out, &it, 0, 0);
        osMessageQueuePut(q_store, &o.s, 0, 0);
        prof_add(&g_prof_task[0], prof_elapsed(c0, dwt_cycles()));
        osEventFlagsSet(alive, ALIVE_PRO);
    }
}

static void task_store(void *a) {     /* one record per second: last filtered sample of that second */
    (void)a; sample_t s, last = {0}; uint32_t n = 0;
    for (;;) {
        if (osMessageQueueGet(q_store, &s, 0, 200) == osOK) {
            uint32_t c1 = dwt_cycles();
            last = s;
            if (++n >= 100) {
                n = 0;
                osMutexAcquire(spi_mtx, osWaitForever);
                sl_append(&g_log, &last);
                osMutexRelease(spi_mtx);
                prof_add(&g_prof_task[1], prof_elapsed(c1, dwt_cycles()));
            }
        }
        osEventFlagsSet(alive, ALIVE_STO);
    }
}

static void send(uint8_t type, const uint8_t *pl, uint8_t len) {
    uint8_t buf[FRAME_RAW_MAX + 4]; size_t n = frame_encode(type, pl, len, buf);
    HAL_UART_Transmit(&huart2, buf, (uint16_t)n, 50);
}
static void le32(uint8_t *d, uint32_t v) { d[0] = (uint8_t)v; d[1] = (uint8_t)(v >> 8); d[2] = (uint8_t)(v >> 16); d[3] = (uint8_t)(v >> 24); }

static void send_sample(const sample_t *s) {
    uint8_t p[11]; le32(p, s->seq); le32(p + 4, s->t_us);
    p[8] = (uint8_t)s->temp_centi; p[9] = (uint8_t)((uint16_t)s->temp_centi >> 8); p[10] = s->flags;
    send(FRAME_SAMPLE, p, sizeof p);
}
static void send_log(void) {
    osMutexAcquire(spi_mtx, osWaitForever);
    uint32_t n = sl_count(&g_log);
    for (uint32_t i = 0; i < n; i++) {
        sample_t s; if (sl_read(&g_log, i, &s) != 0) continue;
        uint8_t p[11]; le32(p, s.seq); le32(p + 4, s.t_us);
        p[8] = (uint8_t)s.temp_centi; p[9] = (uint8_t)((uint16_t)s.temp_centi >> 8); p[10] = s.flags;
        send(FRAME_LOG_RECORD, p, sizeof p);
    }
    osMutexRelease(spi_mtx);
}

static void send_prof(void) {
    uint8_t p[16]; le32(p, g_prof_task[0].max); le32(p + 4, g_prof_task[1].max);
    le32(p + 8, g_prof_task[2].max); le32(p + 12, g_prof_switch.max);
    send(FRAME_PROF_REPORT, p, sizeof p);
}

static void handle(const frame_t *f) {
    frame_t rep;
    if (echo_handle(f, &rep, &g_echo_stats)) { send(rep.type, rep.payload, rep.len); return; }
    switch (f->type) {
    case FRAME_CMD_START: streaming = true; break;
    case FRAME_CMD_STOP: streaming = false; send_prof(); break;
    case FRAME_CMD_READ_LOG: send_log(); break;
    case FRAME_CMD_ERASE_LOG:
        osMutexAcquire(spi_mtx, osWaitForever); sl_init(&g_log, w25q_ops(), LOG_SECTORS);
        for (uint32_t s = 0; s < LOG_SECTORS; s++) w25q_ops()->erase_sector(s * SL_SECTOR_SIZE);
        sl_init(&g_log, w25q_ops(), LOG_SECTORS);
        osMutexRelease(spi_mtx); break;
    case FRAME_CMD_LOAD: loading = f->len > 0 && f->payload[0]; break;
    default: break;
    }
}

static void task_load(void *a) {      /* CPU burner for deadline-under-load tests */
    (void)a; volatile uint32_t x = 1;
    for (;;) { if (loading) { for (int i = 0; i < 20000; i++) x = x * 1664525u + 1013904223u; osDelay(1); } else osDelay(20); }
}

static void task_comm(void *a) {
    (void)a; frame_parser_t fp; frame_parser_init(&fp); frame_t f; uint8_t b; out_item_t it;
    uint32_t crc_seen = 0;
    for (int i = 0; i < 3; i++) prof_init(&g_prof_task[i]);
    prof_init(&g_prof_switch); prof_init(&g_prof_tick_period);
    for (;;) {
        uint32_t c2 = dwt_cycles();
        while (rx_get(&b)) {
            if (frame_feed(&fp, b, &f)) { g_echo_stats.rx_ok++; handle(&f); }
            if (fp.crc_errors != crc_seen) { g_echo_stats.crc_errors += fp.crc_errors - crc_seen; crc_seen = fp.crc_errors; }
        }
        while (osMessageQueueGet(q_out, &it, 0, 0) == osOK) {
            if (!streaming) continue;
            send_sample(&it.s);
            if (it.alert) { uint8_t p[10]; le32(p, it.t_cross); le32(p + 4, it.t_alert); p[8] = (uint8_t)it.s.temp_centi; p[9] = (uint8_t)((uint16_t)it.s.temp_centi >> 8); send(FRAME_ALERT, p, sizeof p); }
        }
        prof_add(&g_prof_task[2], prof_elapsed(c2, dwt_cycles()));
        if ((osEventFlagsGet(alive) & ALIVE_ALL) == ALIVE_ALL) { osEventFlagsClear(alive, ALIVE_ALL); HAL_IWDG_Refresh(&hiwdg); }
        osDelay(2);
    }
}

void app_start(void) {
    dwt_init();
    q_raw = osMessageQueueNew(32, sizeof(raw_sample_t), NULL);
    q_out = osMessageQueueNew(32, sizeof(out_item_t), NULL);
    q_store = osMessageQueueNew(32, sizeof(sample_t), NULL);
    spi_mtx = osMutexNew(NULL); alive = osEventFlagsNew(NULL);
    HAL_GPIO_WritePin(ALERT_PORT, ALERT_PIN, GPIO_PIN_RESET);
    if (w25q_hal_init() == 0) sl_init(&g_log, w25q_ops(), LOG_SECTORS);
    osThreadAttr_t hi = { .name = "acq", .priority = osPriorityRealtime, .stack_size = 512 };
    osThreadAttr_t pr = { .name = "proc", .priority = osPriorityHigh, .stack_size = 1024 };
    osThreadAttr_t st = { .name = "store", .priority = osPriorityNormal, .stack_size = 1024 };
    osThreadAttr_t ld = { .name = "load", .priority = osPriorityAboveNormal - 1, .stack_size = 512 };
    osThreadAttr_t cm = { .name = "comm", .priority = osPriorityLow, .stack_size = 1536 };
    osThreadNew(task_acquire, NULL, &hi); osThreadNew(task_process, NULL, &pr);
    osThreadNew(task_store, NULL, &st); osThreadNew(task_load, NULL, &ld); osThreadNew(task_comm, NULL, &cm);
    __HAL_UART_ENABLE_IT(&huart2, UART_IT_RXNE);
    HAL_NVIC_SetPriority(USART2_IRQn, 6, 0);   /* ISR calls no RTOS API; 6 keeps it below the kernel limit anyway */
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    /* TIM2 base is 84 MHz: /84 -> 1 MHz, period 625 -> 1.6 kHz = 16 triggers per 10 ms sample.
     * Load the new prescaler/period (the timer is still stopped) before the ADC is armed. */
    __HAL_TIM_SET_PRESCALER(&htim2, 83u);
    __HAL_TIM_SET_AUTORELOAD(&htim2, 624u);
    htim2.Instance->EGR = TIM_EGR_UG;
    /* CubeMX left DMA memory increment off (fine for 1 sample); with 16 it must step through adc_buf,
     * otherwise every conversion overwrites adc_buf[0] and the average is value/16. The stream is not
     * running yet, so re-initialising it here is safe. */
    hadc1.DMA_Handle->Init.MemInc = DMA_MINC_ENABLE;
    HAL_DMA_Init(hadc1.DMA_Handle);
    HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buf, ADC_OVERSAMPLE);
    HAL_TIM_Base_Start(&htim5); HAL_TIM_Base_Start(&htim2);
}
