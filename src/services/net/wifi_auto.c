#include "pico.h"

#ifdef CYW43_WL_GPIO_LED_PIN

#include "wifi_auto.h"

#include <stdio.h>
#include <string.h>

#include "app_lfs.h"
#include "cyw43.h"
#include "pico/error.h"
#include "diag.h"
#include "wifi_cred_store.h"
#include "wifi_system_config.h"
#include "wifi_worker.h"

#include "FreeRTOS.h"
#include "task.h"

/* wifi_worker_job_t 含 scan[32]，单份约 4KB+；do_connect_round / do_roam 会叠加多份，3072 word 易栈溢出 */
#ifndef WIFI_AUTO_TASK_STACK_WORDS
#define WIFI_AUTO_TASK_STACK_WORDS 8192u
#endif
#ifndef WIFI_AUTO_TASK_PRIO
#define WIFI_AUTO_TASK_PRIO (tskIDLE_PRIORITY + 2)
#endif

#define wifi_auto_log(...) diag_log(DIAG_SEV_WARN, DIAG_MOD_WIFI_AUTO, __VA_ARGS__)

static void log_pick_miss(int nc, uint32_t n_scan, const wifi_cred_entry_t *creds)
{
    wifi_auto_log("[wifi_auto] no SSID in scan matches credentials: cred_lines=%d APs=%lu\r\n", nc, (unsigned long)n_scan);
    if (nc > 0) {
        wifi_auto_log("[wifi_auto]   cred[0] SSID(len=%u)=\"%s\" (must match AP beacon length and octets exactly)\r\n",
                      (unsigned)strlen(creds[0].ssid), creds[0].ssid);
    }
}

static bool ssid_match_scan(const cyw43_ev_scan_result_t *e, const char *cred_ssid)
{
    size_t clen = strlen(cred_ssid);
    if (clen != e->ssid_len) {
        return false;
    }
    return memcmp(e->ssid, cred_ssid, clen) == 0;
}

/** 文件顺序优先：返回第一个在扫描中出现的凭据及其最强 RSSI 的扫描项 */
static bool pick_target(const wifi_cred_entry_t *creds, int n_cred, const cyw43_ev_scan_result_t *scan, uint32_t n_scan,
                        int *out_ci, uint32_t *out_si)
{
    for (int ci = 0; ci < n_cred; ci++) {
        int best_rssi = -999;
        uint32_t best_si = 0;
        bool any = false;
        for (uint32_t si = 0; si < n_scan; si++) {
            if (!ssid_match_scan(&scan[si], creds[ci].ssid)) {
                continue;
            }
            any = true;
            if (scan[si].rssi > best_rssi) {
                best_rssi = scan[si].rssi;
                best_si = si;
            }
        }
        if (any) {
            *out_ci = ci;
            *out_si = best_si;
            return true;
        }
    }
    return false;
}

static void do_connect_round(void)
{
    wifi_cred_entry_t creds[WIFI_CRED_MAX_LINES];
    int nc = wifi_cred_load_all(creds, WIFI_CRED_MAX_LINES);
    if (nc <= 0) {
        wifi_auto_log("[wifi_auto] do_connect: no credentials (wifi_cred_load_all=%d), check " WIFI_CRED_PATH "\r\n", nc);
        return;
    }

    wifi_worker_job_t sj = {0};
    sj.op = WIFI_JOB_SCAN;
    int wr_scan = wifi_worker_run(&sj, pdMS_TO_TICKS(APP_WIFI_SCAN_TIMEOUT_MS + 3000u));
    if (wr_scan != 0) {
        wifi_auto_log("[wifi_auto] do_connect: scan failed wifi_worker_run=%d\r\n", wr_scan);
        return;
    }
    if (sj.result != 0) {
        wifi_auto_log("[wifi_auto] do_connect: scan job result=%d msg=%s\r\n", sj.result, sj.msg);
        return;
    }

    int ci = 0;
    uint32_t si = 0;
    if (!pick_target(creds, nc, sj.scan, sj.scan_count, &ci, &si)) {
        log_pick_miss(nc, sj.scan_count, creds);
        return;
    }

    uint8_t target_bssid[6];
    memcpy(target_bssid, sj.scan[si].bssid, 6);

    for (int attempt = 0; attempt < 3; attempt++) {
        wifi_worker_job_t cj = {0};
        cj.op = WIFI_JOB_CONNECT_BSSID;
        strncpy(cj.ssid, creds[ci].ssid, sizeof(cj.ssid) - 1u);
        cj.ssid[sizeof(cj.ssid) - 1u] = '\0';
        strncpy(cj.password, creds[ci].password, sizeof(cj.password) - 1u);
        cj.password[sizeof(cj.password) - 1u] = '\0';
        memcpy(cj.bssid, target_bssid, 6);
        cj.use_bssid = true;
        int wr_c = wifi_worker_run(&cj, pdMS_TO_TICKS(APP_WIFI_CONNECT_TIMEOUT_MS + 8000u));
        if (wr_c == 0 && cj.result == PICO_OK) {
            return;
        }
        wifi_auto_log("[wifi_auto] do_connect: attempt %d connect failed worker_run=%d result=%d\r\n", attempt + 1, wr_c,
                      cj.result);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
    wifi_auto_log("[wifi_auto] do_connect: all 3 attempts failed, will retry after config period\r\n");
}

static void do_roam_if_needed(const wifi_sys_config_t *cfg)
{
    wifi_worker_job_t sj = {0};
    sj.op = WIFI_JOB_SCAN;
    int wr = wifi_worker_run(&sj, pdMS_TO_TICKS(APP_WIFI_SCAN_TIMEOUT_MS + 3000u));
    if (wr != 0) {
        wifi_auto_log("[wifi_auto] roam: scan failed wifi_worker_run=%d\r\n", wr);
        return;
    }

    wifi_worker_job_t bj = {0};
    bj.op = WIFI_JOB_GET_BSSID;
    wr = wifi_worker_run(&bj, pdMS_TO_TICKS(3000));
    if (wr != 0 || bj.result != 0) {
        wifi_auto_log("[wifi_auto] roam: GET_BSSID failed wr=%d bssid_result=%d\r\n", wr, bj.result);
        return;
    }

    int cur_rssi = -128;
    bool found_cur = false;
    for (uint32_t i = 0; i < sj.scan_count; i++) {
        if (memcmp(sj.scan[i].bssid, bj.bssid, 6) == 0) {
            cur_rssi = sj.scan[i].rssi;
            found_cur = true;
            break;
        }
    }
    if (!found_cur) {
        return;
    }

    wifi_cred_entry_t creds[WIFI_CRED_MAX_LINES];
    int nc = wifi_cred_load_all(creds, WIFI_CRED_MAX_LINES);
    if (nc <= 0) {
        return;
    }

    int ci = 0;
    uint32_t si = 0;
    if (!pick_target(creds, nc, sj.scan, sj.scan_count, &ci, &si)) {
        return;
    }

    if (memcmp(sj.scan[si].bssid, bj.bssid, 6) == 0) {
        return;
    }

    if ((int)sj.scan[si].rssi < cur_rssi + (int)cfg->roam_delta_db) {
        return;
    }

    wifi_worker_job_t dj = {0};
    dj.op = WIFI_JOB_DISCONNECT;
    (void)wifi_worker_run(&dj, pdMS_TO_TICKS(5000));

    vTaskDelay(pdMS_TO_TICKS(500));

    wifi_worker_job_t cj = {0};
    cj.op = WIFI_JOB_CONNECT_BSSID;
    strncpy(cj.ssid, creds[ci].ssid, sizeof(cj.ssid) - 1u);
    cj.ssid[sizeof(cj.ssid) - 1u] = '\0';
    strncpy(cj.password, creds[ci].password, sizeof(cj.password) - 1u);
    cj.password[sizeof(cj.password) - 1u] = '\0';
    memcpy(cj.bssid, sj.scan[si].bssid, 6);
    cj.use_bssid = true;
    int wr_rc = wifi_worker_run(&cj, pdMS_TO_TICKS(APP_WIFI_CONNECT_TIMEOUT_MS + 8000u));
    if (wr_rc != 0 || cj.result != PICO_OK) {
        wifi_auto_log("[wifi_auto] roam: reconnect failed wr=%d result=%d\r\n", wr_rc, cj.result);
    }
}

static void wifi_auto_task(__unused void *param)
{
    app_lfs_wait_bootstrap_done();

    for (;;) {
        (void)wifi_sys_config_load(NULL);
        wifi_sys_config_t cfg;
        wifi_sys_config_get(&cfg);
        TickType_t period_ticks = pdMS_TO_TICKS(cfg.period_sec * 1000u);
        if (period_ticks < pdMS_TO_TICKS(10000)) {
            period_ticks = pdMS_TO_TICKS(10000);
        }

        int cyw43_link = CYW43_LINK_DOWN;
        bool up;
        {
            wifi_worker_job_t lj = {0};
            lj.op = WIFI_JOB_GET_LINK;
            int wr_gl = wifi_worker_run(&lj, pdMS_TO_TICKS(4000));
            if (wr_gl != 0) {
                wifi_auto_log("[wifi_auto] GET_LINK failed wifi_worker_run=%d (no auto-connect this cycle; sleep %lu s)\r\n",
                              wr_gl, (unsigned long)(period_ticks / configTICK_RATE_HZ));
                vTaskDelay(period_ticks);
                continue;
            }
            cyw43_link = lj.link_status;
            up = (cyw43_link == CYW43_LINK_UP || cyw43_link == CYW43_LINK_NOIP);
        }

        if (!up) {
            if (!cfg.auto_connect_enable) {
                vTaskDelay(period_ticks);
                continue;
            }
            if (app_lfs_mounted()) {
                do_connect_round();
            } else {
                wifi_auto_log("[wifi_auto] littlefs not mounted, skip do_connect\r\n");
            }
            vTaskDelay(period_ticks);
            continue;
        }

        if (cfg.roam_enable && app_lfs_mounted()) {
            do_roam_if_needed(&cfg);
        }

        vTaskDelay(period_ticks);
    }
}

void app_wifi_auto_start(void)
{
#if configSUPPORT_STATIC_ALLOCATION
    static StaticTask_t tcb;
    static StackType_t stk[WIFI_AUTO_TASK_STACK_WORDS];
    (void)xTaskCreateStatic(wifi_auto_task, "wifi_auto", WIFI_AUTO_TASK_STACK_WORDS, NULL, WIFI_AUTO_TASK_PRIO, stk, &tcb);
#else
    (void)xTaskCreate(wifi_auto_task, "wifi_auto", WIFI_AUTO_TASK_STACK_WORDS, NULL, WIFI_AUTO_TASK_PRIO, NULL);
#endif
}

#endif /* CYW43_WL_GPIO_LED_PIN */
