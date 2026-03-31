/**
 * 唯一执行 CYW43 scan/connect/disconnect 的工作任务
 */
#ifndef WIFI_WORKER_H
#define WIFI_WORKER_H

#include "pico.h"

#ifdef CYW43_WL_GPIO_LED_PIN

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"
#include "cyw43.h"

#ifndef APP_WIFI_SCAN_MAX
#define APP_WIFI_SCAN_MAX 32u
#endif

#ifndef APP_WIFI_SCAN_TIMEOUT_MS
#define APP_WIFI_SCAN_TIMEOUT_MS 12000u
#endif

#ifndef APP_WIFI_CONNECT_TIMEOUT_MS
#define APP_WIFI_CONNECT_TIMEOUT_MS 30000u
#endif

typedef enum {
    WIFI_JOB_CONNECT_SSID = 0,
    WIFI_JOB_CONNECT_BSSID,
    WIFI_JOB_SCAN,
    WIFI_JOB_DISCONNECT,
    WIFI_JOB_GET_LINK,
    WIFI_JOB_GET_BSSID,
} wifi_job_op_t;

typedef struct {
    wifi_job_op_t op;
    int result;
    char ssid[65];
    char password[65];
    uint8_t bssid[6];
    bool use_bssid;
    int link_status;
    uint32_t scan_count;
    cyw43_ev_scan_result_t scan[APP_WIFI_SCAN_MAX];
    char msg[160];
} wifi_worker_job_t;

/** 须在 cyw43_arch_init 之后调用 */
void wifi_worker_init(void);

/** 队列与 worker 任务已就绪（init 内 xTaskCreate 失败时为 false） */
bool wifi_worker_is_ready(void);

/**
 * 提交一项作业并阻塞等待完成。多任务并发调用时由互斥锁串行化，避免完成信号错配。
 * @return 0 成功调度且作业完成；-1 未初始化；-2 入队失败；-3 等待完成超时（已尽量排空残留信号量）
 */
int wifi_worker_run(wifi_worker_job_t *job, TickType_t timeout_ticks);

#endif /* CYW43_WL_GPIO_LED_PIN */

#endif /* WIFI_WORKER_H */
