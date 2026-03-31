#include "wifi_system_config.h"

#include "app_lfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "FreeRTOS.h"
#include "semphr.h"

static wifi_sys_config_t s_cfg = {
    .auto_connect_enable = WIFI_SYS_DEFAULT_AUTO_CONNECT_ENABLE,
    .period_sec = WIFI_SYS_DEFAULT_PERIOD_SEC,
    .roam_enable = WIFI_SYS_DEFAULT_ROAM_ENABLE,
    .roam_delta_db = WIFI_SYS_DEFAULT_ROAM_DELTA_DB,
    .diag_enable = WIFI_SYS_DEFAULT_DIAG_ENABLE,
    .diag_max_severity = WIFI_SYS_DEFAULT_DIAG_MAX_SEV,
    .telnet_enable = WIFI_SYS_DEFAULT_TELNET_ENABLE,
    .telnet_port = WIFI_SYS_DEFAULT_TELNET_PORT,
    .telnet_idle_timeout_sec = WIFI_SYS_DEFAULT_TELNET_IDLE_TIMEOUT_SEC,
    .telnet_takeover_window_sec = WIFI_SYS_DEFAULT_TELNET_TAKEOVER_WINDOW_SEC,
};
static SemaphoreHandle_t s_cfg_mutex;

static int parse_diag_max_sev(const char *val)
{
    if (val == NULL) {
        return -1;
    }
    while (*val == ' ' || *val == '\t') {
        val++;
    }
    if (val[0] >= '0' && val[0] <= '3' && val[1] == '\0') {
        return (int)(val[0] - '0');
    }
    if (strcasecmp(val, "error") == 0) {
        return 0;
    }
    if (strcasecmp(val, "warn") == 0) {
        return 1;
    }
    if (strcasecmp(val, "info") == 0) {
        return 2;
    }
    if (strcasecmp(val, "debug") == 0) {
        return 3;
    }
    return -1;
}

void wifi_sys_config_defaults(wifi_sys_config_t *c)
{
    c->auto_connect_enable = WIFI_SYS_DEFAULT_AUTO_CONNECT_ENABLE;
    c->period_sec = WIFI_SYS_DEFAULT_PERIOD_SEC;
    c->roam_enable = WIFI_SYS_DEFAULT_ROAM_ENABLE;
    c->roam_delta_db = WIFI_SYS_DEFAULT_ROAM_DELTA_DB;
    c->diag_enable = WIFI_SYS_DEFAULT_DIAG_ENABLE;
    c->diag_max_severity = WIFI_SYS_DEFAULT_DIAG_MAX_SEV;
    c->telnet_enable = WIFI_SYS_DEFAULT_TELNET_ENABLE;
    c->telnet_port = WIFI_SYS_DEFAULT_TELNET_PORT;
    c->telnet_idle_timeout_sec = WIFI_SYS_DEFAULT_TELNET_IDLE_TIMEOUT_SEC;
    c->telnet_takeover_window_sec = WIFI_SYS_DEFAULT_TELNET_TAKEOVER_WINDOW_SEC;
}

static void ensure_mutex(void)
{
    if (s_cfg_mutex == NULL) {
        s_cfg_mutex = xSemaphoreCreateMutex();
    }
}

void wifi_sys_config_get(wifi_sys_config_t *out)
{
    if (out == NULL) {
        return;
    }
    ensure_mutex();
    if (s_cfg_mutex != NULL) {
        (void)xSemaphoreTake(s_cfg_mutex, portMAX_DELAY);
    }
    *out = s_cfg;
    if (s_cfg_mutex != NULL) {
        (void)xSemaphoreGive(s_cfg_mutex);
    }
}

void wifi_sys_config_set(const wifi_sys_config_t *c)
{
    if (c == NULL) {
        return;
    }
    ensure_mutex();
    if (s_cfg_mutex != NULL) {
        (void)xSemaphoreTake(s_cfg_mutex, portMAX_DELAY);
    }
    s_cfg = *c;
    if (s_cfg_mutex != NULL) {
        (void)xSemaphoreGive(s_cfg_mutex);
    }
}

int wifi_sys_config_load(wifi_sys_config_t *out)
{
    wifi_sys_config_t tmp;
    wifi_sys_config_defaults(&tmp);

    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&tmp);
        if (out) {
            *out = tmp;
        }
        return -1;
    }

    char buf[512];
    size_t n = 0;
    int e = app_lfs_file_read(WIFI_SYS_CONFIG_PATH, buf, sizeof(buf) - 1u, &n);
    if (e != 0) {
        wifi_sys_config_set(&tmp);
        if (out) {
            *out = tmp;
        }
        return e;
    }
    buf[n] = '\0';

    char *line = buf;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        if (nl) {
            *nl = '\0';
        }
        char *cr = strchr(line, '\r');
        if (cr) {
            *cr = '\0';
        }
        if (line[0] != '\0' && line[0] != '#') {
            char *eq = strchr(line, '=');
            if (eq != NULL) {
                *eq = '\0';
                const char *key = line;
                const char *val = eq + 1;
                if (strcmp(key, "auto_connect_enable") == 0) {
                    tmp.auto_connect_enable = (strtoul(val, NULL, 10) != 0);
                } else if (strcmp(key, "auto_period_sec") == 0) {
                    unsigned long pv = strtoul(val, NULL, 10);
                    if (pv >= 10u && pv <= 86400u) {
                        tmp.period_sec = (uint32_t)pv;
                    }
                } else if (strcmp(key, "auto_roam_enable") == 0) {
                    tmp.roam_enable = (strtoul(val, NULL, 10) != 0);
                } else if (strcmp(key, "roam_rssi_delta_db") == 0) {
                    long d = strtol(val, NULL, 10);
                    if (d >= 0 && d <= 100) {
                        tmp.roam_delta_db = (int32_t)d;
                    }
                } else if (strcmp(key, "diag_enable") == 0) {
                    tmp.diag_enable = (strtoul(val, NULL, 10) != 0);
                } else if (strcmp(key, "diag_level") == 0) {
                    int ds = parse_diag_max_sev(val);
                    if (ds >= 0 && ds <= 3) {
                        tmp.diag_max_severity = (uint8_t)ds;
                    }
                } else if (strcmp(key, "telnet_enable") == 0) {
                    tmp.telnet_enable = (strtoul(val, NULL, 10) != 0);
                } else if (strcmp(key, "telnet_port") == 0) {
                    unsigned long p = strtoul(val, NULL, 10);
                    if (p >= 1u && p <= 65535u) {
                        tmp.telnet_port = (uint16_t)p;
                    }
                } else if (strcmp(key, "telnet_idle_timeout_sec") == 0) {
                    unsigned long t = strtoul(val, NULL, 10);
                    if (t <= 86400u) {
                        tmp.telnet_idle_timeout_sec = (uint32_t)t;
                    }
                } else if (strcmp(key, "telnet_takeover_window_sec") == 0) {
                    unsigned long t = strtoul(val, NULL, 10);
                    if (t >= 1u && t <= 60u) {
                        tmp.telnet_takeover_window_sec = (uint32_t)t;
                    }
                }
            }
        }
        line = nl ? nl + 1 : NULL;
    }

    wifi_sys_config_set(&tmp);
    if (out) {
        *out = tmp;
    }
    return 0;
}

int wifi_sys_config_save(const wifi_sys_config_t *c)
{
    if (c == NULL || !app_lfs_mounted()) {
        return -1;
    }

    char out[448];
    int len = snprintf(out, sizeof(out),
                       "auto_connect_enable=%d\r\n"
                       "auto_period_sec=%lu\r\n"
                       "auto_roam_enable=%d\r\n"
                       "roam_rssi_delta_db=%ld\r\n"
                       "diag_enable=%d\r\n"
                       "diag_level=%u\r\n"
                       "telnet_enable=%d\r\n"
                       "telnet_port=%u\r\n"
                       "telnet_idle_timeout_sec=%lu\r\n"
                       "telnet_takeover_window_sec=%lu\r\n",
                       c->auto_connect_enable ? 1 : 0,
                       (unsigned long)c->period_sec, c->roam_enable ? 1 : 0, (long)c->roam_delta_db,
                       c->diag_enable ? 1 : 0, (unsigned)c->diag_max_severity,
                       c->telnet_enable ? 1 : 0, (unsigned)c->telnet_port,
                       (unsigned long)c->telnet_idle_timeout_sec, (unsigned long)c->telnet_takeover_window_sec);
    if (len <= 0 || (size_t)len >= sizeof(out)) {
        return -1;
    }

    int e = app_lfs_file_write(WIFI_SYS_CONFIG_PATH, out, (size_t)len);
    if (e == 0) {
        wifi_sys_config_set(c);
    }
    return e;
}
