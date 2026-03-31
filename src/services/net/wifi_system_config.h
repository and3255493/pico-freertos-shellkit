/**
 * Wi‑Fi 自动连接：系统配置（周期 / 漫游开关 / RSSI 阈值）
 */
#ifndef WIFI_SYSTEM_CONFIG_H
#define WIFI_SYSTEM_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

#define WIFI_SYS_CONFIG_PATH "/wifi_sys.cfg"

#define WIFI_SYS_DEFAULT_AUTO_CONNECT_ENABLE true
#define WIFI_SYS_DEFAULT_PERIOD_SEC 120u
#define WIFI_SYS_DEFAULT_ROAM_ENABLE false
#define WIFI_SYS_DEFAULT_ROAM_DELTA_DB 10

/** 诊断：是否允许消费者输出到串口（与 diag_policy 会话 AND） */
#define WIFI_SYS_DEFAULT_DIAG_ENABLE true
/** 0=仅 ERROR … 3=含 DEBUG（含 ERROR/WARN/INFO） */
#define WIFI_SYS_DEFAULT_DIAG_MAX_SEV 2u

/** Telnet remote shell (default OFF; root-only enable) */
#define WIFI_SYS_DEFAULT_TELNET_ENABLE false
#define WIFI_SYS_DEFAULT_TELNET_PORT 2323u
/** idle timeout: seconds; 0 = disabled */
#define WIFI_SYS_DEFAULT_TELNET_IDLE_TIMEOUT_SEC 600u
/** root takeover window: seconds */
#define WIFI_SYS_DEFAULT_TELNET_TAKEOVER_WINDOW_SEC 10u

typedef struct {
    bool auto_connect_enable;
    uint32_t period_sec;
    bool roam_enable;
    int32_t roam_delta_db;
    bool diag_enable;
    uint8_t diag_max_severity;
    bool telnet_enable;
    uint16_t telnet_port;
    uint32_t telnet_idle_timeout_sec;
    uint32_t telnet_takeover_window_sec;
} wifi_sys_config_t;

void wifi_sys_config_defaults(wifi_sys_config_t *c);

/** 从 littlefs 读取；文件不存在或解析失败项使用默认值 */
int wifi_sys_config_load(wifi_sys_config_t *out);

/** 写入配置文件 */
int wifi_sys_config_save(const wifi_sys_config_t *c);

/** 线程安全：供自动任务每轮与 Shell 读取 */
void wifi_sys_config_get(wifi_sys_config_t *out);

void wifi_sys_config_set(const wifi_sys_config_t *c);

#endif
