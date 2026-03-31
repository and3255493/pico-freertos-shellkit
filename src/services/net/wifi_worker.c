#include "pico.h"

#ifdef CYW43_WL_GPIO_LED_PIN

#include "wifi_worker.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "pico/cyw43_arch.h"
#include "cyw43.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#ifndef WIFI_WORKER_STACK_WORDS
#define WIFI_WORKER_STACK_WORDS 4096u
#endif
#ifndef WIFI_WORKER_PRIO
#define WIFI_WORKER_PRIO (tskIDLE_PRIORITY + 4)
#endif

static QueueHandle_t s_q;
static SemaphoreHandle_t s_done_sem;
/** 串行化「入队 + 等待完成」，避免队列里已有下一作业时误用完成信号唤醒错误调用方 */
static SemaphoreHandle_t s_client_mtx;
static wifi_worker_job_t *s_scan_target;

static int wifi_scan_cb(void *env, const cyw43_ev_scan_result_t *r)
{
    (void)env;
    wifi_worker_job_t *job = s_scan_target;
    if (job == NULL) {
        return 0;
    }
    taskENTER_CRITICAL();
    uint32_t i = job->scan_count;
    if (i < APP_WIFI_SCAN_MAX) {
        memcpy(&job->scan[i], r, sizeof(*r));
        job->scan_count = i + 1u;
    }
    taskEXIT_CRITICAL();
    return 0;
}

static void wifi_worker_exec(wifi_worker_job_t *pj)
{
    pj->result = -1;
    pj->msg[0] = '\0';

    switch (pj->op) {
    case WIFI_JOB_GET_LINK:
        pj->link_status = cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
        pj->result = 0;
        return;

    case WIFI_JOB_GET_BSSID:
        pj->result = cyw43_wifi_get_bssid(&cyw43_state, pj->bssid);
        return;

    case WIFI_JOB_DISCONNECT: {
        int err = cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
        snprintf(pj->msg, sizeof(pj->msg), "wifi_leave(STA): %d\r\n", err);
        pj->result = err;
        return;
    }

    case WIFI_JOB_SCAN:
        cyw43_arch_enable_sta_mode();
        pj->scan_count = 0;
        s_scan_target = pj;
        cyw43_wifi_scan_options_t opts;
        memset(&opts, 0, sizeof(opts));
        int err = cyw43_wifi_scan(&cyw43_state, &opts, NULL, wifi_scan_cb);
        if (err != 0) {
            s_scan_target = NULL;
            snprintf(pj->msg, sizeof(pj->msg), "wifi_scan start failed: %d\r\n", err);
            pj->result = err;
            return;
        }
        {
            const TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(APP_WIFI_SCAN_TIMEOUT_MS);
            while (cyw43_wifi_scan_active(&cyw43_state)) {
                if (xTaskGetTickCount() >= deadline) {
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(20));
            }
        }
        s_scan_target = NULL;
        snprintf(pj->msg, sizeof(pj->msg), "AP count: %lu\r\n", (unsigned long)pj->scan_count);
        pj->result = 0;
        return;

    case WIFI_JOB_CONNECT_SSID:
        if (pj->ssid[0] == '\0') {
            snprintf(pj->msg, sizeof(pj->msg), "usage: need ssid\r\n");
            pj->result = -1;
            return;
        }
        cyw43_arch_enable_sta_mode();
        {
            uint32_t auth = (pj->password[0] != '\0') ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN;
            int e = cyw43_arch_wifi_connect_timeout_ms(pj->ssid, pj->password, auth, APP_WIFI_CONNECT_TIMEOUT_MS);
            if (e == PICO_OK) {
                snprintf(pj->msg, sizeof(pj->msg), "WiFi OK (STA + DHCP)\r\n");
            } else {
                snprintf(pj->msg, sizeof(pj->msg), "WiFi connect failed: %d\r\n", e);
            }
            pj->result = e;
        }
        return;

    case WIFI_JOB_CONNECT_BSSID:
        if (pj->ssid[0] == '\0' || !pj->use_bssid) {
            snprintf(pj->msg, sizeof(pj->msg), "bad bssid connect args\r\n");
            pj->result = -1;
            return;
        }
        cyw43_arch_enable_sta_mode();
        {
            uint32_t auth = (pj->password[0] != '\0') ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN;
            int e = cyw43_arch_wifi_connect_bssid_timeout_ms(pj->ssid, pj->bssid, pj->password, auth,
                                                              APP_WIFI_CONNECT_TIMEOUT_MS);
            if (e == PICO_OK) {
                snprintf(pj->msg, sizeof(pj->msg), "WiFi OK (BSSID + DHCP)\r\n");
            } else {
                snprintf(pj->msg, sizeof(pj->msg), "WiFi connect failed: %d\r\n", e);
            }
            pj->result = e;
        }
        return;

    default:
        snprintf(pj->msg, sizeof(pj->msg), "unknown job\r\n");
        pj->result = -1;
        return;
    }
}

static void wifi_worker_task(__unused void *param)
{
    for (;;) {
        wifi_worker_job_t *pj = NULL;
        if (xQueueReceive(s_q, &pj, portMAX_DELAY) != pdTRUE || pj == NULL) {
            continue;
        }
        wifi_worker_exec(pj);
        (void)xSemaphoreGive(s_done_sem);
    }
}

bool wifi_worker_is_ready(void)
{
    return (s_q != NULL && s_done_sem != NULL && s_client_mtx != NULL);
}

void wifi_worker_init(void)
{
    if (s_q != NULL) {
        return;
    }
    s_done_sem = xSemaphoreCreateBinary();
    s_client_mtx = xSemaphoreCreateMutex();
    s_q = xQueueCreate(1, sizeof(wifi_worker_job_t *));
    if (s_done_sem == NULL || s_client_mtx == NULL || s_q == NULL) {
        return;
    }
#if configSUPPORT_STATIC_ALLOCATION
    static StaticTask_t tcb;
    static StackType_t stk[WIFI_WORKER_STACK_WORDS];
    (void)xTaskCreateStatic(wifi_worker_task, "wifi_worker", WIFI_WORKER_STACK_WORDS, NULL, WIFI_WORKER_PRIO, stk, &tcb);
#else
    if (xTaskCreate(wifi_worker_task, "wifi_worker", WIFI_WORKER_STACK_WORDS, NULL, WIFI_WORKER_PRIO, NULL) != pdPASS) {
        vQueueDelete(s_q);
        s_q = NULL;
        vSemaphoreDelete(s_client_mtx);
        s_client_mtx = NULL;
        vSemaphoreDelete(s_done_sem);
        s_done_sem = NULL;
    }
#endif
}

int wifi_worker_run(wifi_worker_job_t *job, TickType_t timeout_ticks)
{
    if (s_q == NULL || s_done_sem == NULL || s_client_mtx == NULL || job == NULL) {
        return -1;
    }
    if (xSemaphoreTake(s_client_mtx, portMAX_DELAY) != pdTRUE) {
        return -1;
    }
    while (xSemaphoreTake(s_done_sem, 0) == pdTRUE) {
    }

    wifi_worker_job_t *p = job;
    if (xQueueSend(s_q, &p, portMAX_DELAY) != pdTRUE) {
        (void)xSemaphoreGive(s_client_mtx);
        return -2;
    }
    if (xSemaphoreTake(s_done_sem, timeout_ticks) != pdTRUE) {
        while (xSemaphoreTake(s_done_sem, 0) == pdTRUE) {
        }
        (void)xSemaphoreGive(s_client_mtx);
        return -3;
    }
    (void)xSemaphoreGive(s_client_mtx);
    return 0;
}

#endif /* CYW43_WL_GPIO_LED_PIN */
