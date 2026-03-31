/**
 * Wi‑Fi 凭据文件：多行 ssid|password，文件顺序即优先级
 */
#ifndef WIFI_CRED_STORE_H
#define WIFI_CRED_STORE_H

#include <stddef.h>
#include <stdint.h>

#define WIFI_CRED_PATH "/wifi_cred.txt"
#define WIFI_CRED_MAX_LINES 24u
#define WIFI_CRED_SSID_MAX 32u
#define WIFI_CRED_PW_MAX 64u

typedef struct {
    char ssid[WIFI_CRED_SSID_MAX];
    char password[WIFI_CRED_PW_MAX];
} wifi_cred_entry_t;

/**
 * 追加或更新：若 SSID 已存在则替换该行密码，顺序不变；否则追加一行。
 * SSID/密码不可包含 '|'、换行。
 */
int wifi_cred_save_entry(const char *ssid, const char *password);

/** 读取全部条目到 out，返回条目数；最多 WIFI_CRED_MAX_LINES */
int wifi_cred_load_all(wifi_cred_entry_t *out, size_t max_entries);

#endif
