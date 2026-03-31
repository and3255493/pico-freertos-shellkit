#include "diag_ring.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <string.h>

typedef struct {
    uint8_t valid;
    diag_severity_t sev;
    diag_mod_t mod;
    uint16_t len;
    char data[DIAG_SLOT_DATA];
} diag_slot_t;

static diag_slot_t s_slots[DIAG_SLOT_COUNT];
static uint8_t s_head;
static uint8_t s_tail;
static uint8_t s_count;
static SemaphoreHandle_t s_mtx;
static SemaphoreHandle_t s_data_sem;
static uint32_t s_dropped;

void diag_ring_init(void)
{
    if (s_mtx == NULL) {
        s_mtx = xSemaphoreCreateMutex();
    }
    if (s_data_sem == NULL) {
        s_data_sem = xSemaphoreCreateCounting(DIAG_SLOT_COUNT, 0);
    }
    s_head = s_tail = s_count = 0;
    s_dropped = 0;
    for (unsigned i = 0; i < DIAG_SLOT_COUNT; i++) {
        s_slots[i].valid = 0;
    }
}

uint32_t diag_ring_dropped(void)
{
    return s_dropped;
}

void diag_ring_clear(void)
{
    if (s_mtx == NULL) {
        diag_ring_init();
    }
    (void)xSemaphoreTake(s_mtx, portMAX_DELAY);
    s_head = s_tail = s_count = 0;
    for (unsigned i = 0; i < DIAG_SLOT_COUNT; i++) {
        s_slots[i].valid = 0;
    }
    while (xSemaphoreTake(s_data_sem, 0) == pdTRUE) {
    }
    (void)xSemaphoreGive(s_mtx);
}

int diag_ring_push(diag_severity_t sev, diag_mod_t mod, const char *data, size_t len)
{
    if (data == NULL || len == 0) {
        return -1;
    }
    if (len > DIAG_SLOT_DATA) {
        len = DIAG_SLOT_DATA;
    }
    if (s_mtx == NULL) {
        diag_ring_init();
    }
    (void)xSemaphoreTake(s_mtx, portMAX_DELAY);
    if (s_count >= DIAG_SLOT_COUNT) {
        s_dropped++;
        (void)xSemaphoreGive(s_mtx);
        return -1;
    }
    diag_slot_t *slot = &s_slots[s_tail];
    slot->valid = 1;
    slot->sev = sev;
    slot->mod = mod;
    slot->len = (uint16_t)len;
    memcpy(slot->data, data, len);
    s_tail = (uint8_t)((s_tail + 1u) % DIAG_SLOT_COUNT);
    s_count++;
    (void)xSemaphoreGive(s_mtx);
    (void)xSemaphoreGive(s_data_sem);
    return 0;
}

int diag_ring_pop_blocking(diag_ring_msg_t *out)
{
    if (out == NULL) {
        return -1;
    }
    if (s_data_sem == NULL) {
        diag_ring_init();
    }
    for (;;) {
        (void)xSemaphoreTake(s_data_sem, portMAX_DELAY);
        (void)xSemaphoreTake(s_mtx, portMAX_DELAY);
        if (s_count == 0) {
            (void)xSemaphoreGive(s_mtx);
            continue;
        }
        diag_slot_t *slot = &s_slots[s_head];
        if (!slot->valid) {
            (void)xSemaphoreGive(s_mtx);
            continue;
        }
        out->sev = slot->sev;
        out->mod = slot->mod;
        out->len = slot->len;
        memcpy(out->data, slot->data, slot->len);
        slot->valid = 0;
        s_head = (uint8_t)((s_head + 1u) % DIAG_SLOT_COUNT);
        s_count--;
        (void)xSemaphoreGive(s_mtx);
        return 0;
    }
}
