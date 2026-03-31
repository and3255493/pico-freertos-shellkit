/**
 * WiFi 配网：Letter Shell / FreeRTOS+CLI 共用逻辑
 *
 * 须先包含 pico.h，否则 CYW43_WL_GPIO_LED_PIN 未定义会导致整段被 #ifdef 裁掉，链接缺符号。
 */
#include "pico.h"

#include "cli_wifi_cmds.h"

#ifdef CYW43_WL_GPIO_LED_PIN

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_lfs.h"
#include "pico/cyw43_arch.h"
#include "pico/error.h"
#include "wifi_cred_store.h"
#include "wifi_system_config.h"
#include "wifi_worker.h"
#include "out_shell.h"
#include "cyw43.h"
#include "cyw43_ll.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/ip_addr.h"
#if LWIP_DHCP
#include "lwip/dhcp.h"
#endif

#include "FreeRTOS.h"
#include "task.h"
#if LWIP_DNS
#include "lwip/dns.h"
#endif

#ifndef PICO_CLI_BACKEND
#define PICO_CLI_BACKEND 0
#endif

#ifndef APP_WIFI_CONNECT_TIMEOUT_MS
#define APP_WIFI_CONNECT_TIMEOUT_MS 30000u
#endif

#ifndef CLI_WIFI_WORKER_TIMEOUT_MS
#define CLI_WIFI_WORKER_TIMEOUT_MS (APP_WIFI_CONNECT_TIMEOUT_MS + 10000u)
#endif

#ifndef CLI_WIFI_SCAN_JOB_TIMEOUT_MS
#define CLI_WIFI_SCAN_JOB_TIMEOUT_MS (APP_WIFI_SCAN_TIMEOUT_MS + 3000u)
#endif

/*
 * wifi_worker_job_t 含 scan[32]（约 4KB+）。Letter Shell 任务栈仅 ~2048 word，若在栈上分配该类型，
 * 函数 prologue 预留整帧即栈溢出，表现为无任何输出即死机。Shell 单命令串行，且 wifi_worker 全局互斥。
 */
static wifi_worker_job_t s_cli_wifi_worker_job;

static wifi_worker_job_t *cli_wifi_job_take(void)
{
    memset(&s_cli_wifi_worker_job, 0, sizeof(s_cli_wifi_worker_job));
    return &s_cli_wifi_worker_job;
}

static void wifi_job_copy_ssid_pw(wifi_worker_job_t *j, const char *ssid, const char *pw)
{
    const char *p = (pw != NULL) ? pw : "";
    strncpy(j->ssid, ssid, sizeof(j->ssid) - 1u);
    j->ssid[sizeof(j->ssid) - 1u] = '\0';
    strncpy(j->password, p, sizeof(j->password) - 1u);
    j->password[sizeof(j->password) - 1u] = '\0';
}

int shell_cmd_wifi_sta(int argc, char *argv[])
{
    const char *ssid = (argc >= 2) ? argv[1] : "";
    const char *pw = (argc >= 3) ? argv[2] : "";
    if (ssid[0] == '\0') {
        out_shell_printf("usage: wifi_sta <ssid> [password]\r\n");
        return -1;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("wifi_sta: littlefs not mounted (cannot save credentials)\r\n");
        return -1;
    }
    int se = wifi_cred_save_entry(ssid, pw);
    if (se == -2) {
        out_shell_printf("wifi_sta: SSID/password must not contain '|' or newline\r\n");
        return -1;
    }
    if (se != 0) {
        out_shell_printf("wifi_sta: credential save failed (%d)\r\n", se);
        return -1;
    }
    out_shell_printf("wifi_sta: credentials saved to " WIFI_CRED_PATH "\r\n");

    wifi_worker_job_t *j = cli_wifi_job_take();
    j->op = WIFI_JOB_CONNECT_SSID;
    wifi_job_copy_ssid_pw(j, ssid, pw);
    if (wifi_worker_run(j, pdMS_TO_TICKS(CLI_WIFI_WORKER_TIMEOUT_MS)) != 0) {
        out_shell_printf("wifi_sta: worker busy or timeout\r\n");
        return -1;
    }
    out_shell_printf("%s", j->msg);
    return (j->result == PICO_OK) ? 0 : -1;
}

/** 将各 netif 信息写入 buf；返回写入字符数，截断时保证 buf 以 \\0 结尾 */
static size_t app_ifconfig_format(char *buf, size_t cap)
{
    if (cap == 0) {
        return 0;
    }

    size_t off = 0;
    buf[0] = '\0';

    cyw43_arch_lwip_begin();

    for (struct netif *n = netif_list; n != NULL; n = n->next) {
        size_t rem = cap - off;
        if (rem == 0) {
            break;
        }

        const char *up = netif_is_up(n) ? "UP" : "DOWN";
        const char *link = netif_is_link_up(n) ? "LINK_UP" : "LINK_DOWN";
        int r = snprintf(buf + off, rem, "%c%c: flags=%s %s mtu %u\r\n",
                         n->name[0], n->name[1], up, link, (unsigned)n->mtu);
        if (r < 0) {
            break;
        }
        if ((size_t)r >= rem) {
            off = cap - 1;
            break;
        }
        off += (size_t)r;

        rem = cap - off;
        if (rem == 0) {
            break;
        }

        const ip4_addr_t *ip = netif_ip4_addr(n);
        const ip4_addr_t *nm = netif_ip4_netmask(n);
        const ip4_addr_t *gw = netif_ip4_gw(n);
        char s_ip[16], s_nm[16], s_gw[16];
        ip4addr_ntoa_r(ip, s_ip, (int)sizeof(s_ip));
        ip4addr_ntoa_r(nm, s_nm, (int)sizeof(s_nm));
        ip4addr_ntoa_r(gw, s_gw, (int)sizeof(s_gw));
        r = snprintf(buf + off, rem, "       inet %s  netmask %s  gw %s\r\n", s_ip, s_nm, s_gw);
        if (r < 0) {
            break;
        }
        if ((size_t)r >= rem) {
            off = cap - 1;
            break;
        }
        off += (size_t)r;

        if (n->hwaddr_len >= 6) {
            rem = cap - off;
            if (rem == 0) {
                break;
            }
            r = snprintf(buf + off, rem,
                           "       hwaddr %02x:%02x:%02x:%02x:%02x:%02x\r\n",
                           n->hwaddr[0], n->hwaddr[1], n->hwaddr[2],
                           n->hwaddr[3], n->hwaddr[4], n->hwaddr[5]);
            if (r < 0) {
                break;
            }
            if ((size_t)r >= rem) {
                off = cap - 1;
                break;
            }
            off += (size_t)r;
        }
    }

    cyw43_arch_lwip_end();

    if (off < cap) {
        buf[off] = '\0';
    } else {
        buf[cap - 1] = '\0';
    }
    return off;
}

int shell_cmd_ifconfig(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    char out[896];
    (void)app_ifconfig_format(out, sizeof(out));
    out_shell_printf("%s", out);
    return 0;
}

static const char *app_cyw43_link_caption(int st)
{
    switch (st) {
    case CYW43_LINK_DOWN:
        return "DOWN";
    case CYW43_LINK_JOIN:
        return "JOIN";
    case CYW43_LINK_NOIP:
        return "NOIP";
    case CYW43_LINK_UP:
        return "UP";
    case CYW43_LINK_FAIL:
        return "FAIL";
    case CYW43_LINK_NONET:
        return "NONET";
    case CYW43_LINK_BADAUTH:
        return "BADAUTH";
    default: {
        static char unk[20];
        snprintf(unk, sizeof(unk), "%d", st);
        return unk;
    }
    }
}

/** WiFi 链路 + lwIP DHCP/DNS 等（与 ifconfig 互补） */
static size_t app_net_status_format(char *buf, size_t cap)
{
    if (cap == 0) {
        return 0;
    }

    size_t off = 0;
    buf[0] = '\0';

    int link = cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
    int32_t rssi = 0;
    int rssi_ok = (cyw43_wifi_get_rssi(&cyw43_state, &rssi) == 0);

    size_t rem = cap - off;
    if (rem == 0) {
        return 0;
    }

    int r = snprintf(buf + off, rem, "WiFi STA link: %s (%d)\r\n", app_cyw43_link_caption(link), link);
    if (r < 0) {
        return off;
    }
    if ((size_t)r >= rem) {
        buf[cap - 1] = '\0';
        return cap - 1;
    }
    off += (size_t)r;

    rem = cap - off;
    if (rem > 0) {
        if (rssi_ok) {
            r = snprintf(buf + off, rem, "RSSI: %ld dBm\r\n", (long)rssi);
        } else {
            r = snprintf(buf + off, rem, "RSSI: (n/a)\r\n");
        }
        if (r > 0 && (size_t)r < rem) {
            off += (size_t)r;
        }
    }

    cyw43_arch_lwip_begin();

    for (struct netif *n = netif_list; n != NULL; n = n->next) {
        if (n->name[0] != 'w') {
            continue;
        }

        rem = cap - off;
        if (rem == 0) {
            break;
        }

        const ip4_addr_t *ip4 = netif_ip4_addr(n);
        char s_ip[16];
        ip4addr_ntoa_r(ip4, s_ip, (int)sizeof(s_ip));
        r = snprintf(buf + off, rem, "iface %c%c: ipv4 %s  up=%d link_up=%d\r\n",
                     n->name[0], n->name[1], s_ip,
                     netif_is_up(n) ? 1 : 0, netif_is_link_up(n) ? 1 : 0);
        if (r < 0) {
            break;
        }
        if ((size_t)r >= rem) {
            off = cap - 1;
            break;
        }
        off += (size_t)r;

#if LWIP_DHCP
        rem = cap - off;
        if (rem == 0) {
            break;
        }
        u8_t dhcp_ok = dhcp_supplied_address(n);
        r = snprintf(buf + off, rem, "  DHCP bound: %s\r\n", dhcp_ok ? "yes" : "no");
        if (r < 0) {
            break;
        }
        if ((size_t)r >= rem) {
            off = cap - 1;
            break;
        }
        off += (size_t)r;
#endif

#if LWIP_NETIF_HOSTNAME
        if (n->hostname != NULL) {
            rem = cap - off;
            if (rem == 0) {
                break;
            }
            r = snprintf(buf + off, rem, "  hostname: %s\r\n", n->hostname);
            if (r < 0) {
                break;
            }
            if ((size_t)r >= rem) {
                off = cap - 1;
                break;
            }
            off += (size_t)r;
        }
#endif

#if LWIP_DNS
        for (int di = 0; di < DNS_MAX_SERVERS; di++) {
            rem = cap - off;
            if (rem == 0) {
                break;
            }
            const ip_addr_t *dns = dns_getserver((u8_t)di);
            char ds[16];
            if (dns == NULL || ip_addr_isany(dns)) {
                r = snprintf(buf + off, rem, "  dns%d: (none)\r\n", di);
            } else {
                ipaddr_ntoa_r(dns, ds, (int)sizeof(ds));
                r = snprintf(buf + off, rem, "  dns%d: %s\r\n", di, ds);
            }
            if (r < 0) {
                break;
            }
            if ((size_t)r >= rem) {
                off = cap - 1;
                break;
            }
            off += (size_t)r;
        }
#endif
    }

    cyw43_arch_lwip_end();

    if (off < cap) {
        buf[off] = '\0';
    } else {
        buf[cap - 1] = '\0';
    }
    return off;
}

int shell_cmd_net_status(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    char out[768];
    (void)app_net_status_format(out, sizeof(out));
    out_shell_printf("%s", out);
    return 0;
}

int shell_cmd_wifi_disconnect(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    wifi_worker_job_t *j = cli_wifi_job_take();
    j->op = WIFI_JOB_DISCONNECT;
    if (wifi_worker_run(j, pdMS_TO_TICKS(10000)) != 0) {
        out_shell_printf("wifi_disconnect: worker busy or timeout\r\n");
        return -1;
    }
    out_shell_printf("%s", j->msg);
    return (j->result == 0) ? 0 : -1;
}

int shell_cmd_wifi_scan(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    wifi_worker_job_t *j = cli_wifi_job_take();
    j->op = WIFI_JOB_SCAN;
    if (wifi_worker_run(j, pdMS_TO_TICKS(CLI_WIFI_SCAN_JOB_TIMEOUT_MS)) != 0) {
        out_shell_printf("wifi_scan: worker busy or timeout\r\n");
        return -1;
    }
    if (j->result != 0) {
        out_shell_printf("%s", j->msg);
        return -1;
    }
    uint32_t n = j->scan_count;
    out_shell_printf("AP count (capped %u): %lu\r\n", (unsigned)APP_WIFI_SCAN_MAX, (unsigned long)n);
    for (uint32_t i = 0; i < n; i++) {
        const cyw43_ev_scan_result_t *e = &j->scan[i];
        char ssid[33];
        size_t sl = e->ssid_len;
        if (sl > sizeof(ssid) - 1u) {
            sl = sizeof(ssid) - 1u;
        }
        memcpy(ssid, e->ssid, sl);
        ssid[sl] = '\0';
        out_shell_printf("%2lu ch%3u rssi%4d %s\r\n", (unsigned long)i, (unsigned)e->channel, (int)e->rssi, ssid);
    }
    return 0;
}

int shell_cmd_wifi_auto_connect(int argc, char *argv[])
{
    (void)wifi_sys_config_load(NULL);
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("wifi_auto_connect: %d (usage: wifi_auto_connect <0|1>)\r\n", c.auto_connect_enable ? 1 : 0);
        return 0;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("wifi_auto_connect: littlefs not mounted\r\n");
        return -1;
    }
    unsigned long v = strtoul(argv[1], NULL, 10);
    c.auto_connect_enable = (v != 0);
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("wifi_auto_connect: save failed\r\n");
        return -1;
    }
    out_shell_printf("wifi_auto_connect: set to %d (saved)\r\n", c.auto_connect_enable ? 1 : 0);
    return 0;
}

int shell_cmd_wifi_auto_period(int argc, char *argv[])
{
    (void)wifi_sys_config_load(NULL);
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("wifi_auto_period: %lu s (usage: wifi_auto_period [<sec 10-86400>])\r\n", (unsigned long)c.period_sec);
        return 0;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("wifi_auto_period: littlefs not mounted\r\n");
        return -1;
    }
    unsigned long v = strtoul(argv[1], NULL, 10);
    if (v < 10u) {
        v = 10u;
    }
    if (v > 86400u) {
        v = 86400u;
    }
    c.period_sec = (uint32_t)v;
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("wifi_auto_period: save failed\r\n");
        return -1;
    }
    out_shell_printf("wifi_auto_period: set to %lu s (saved)\r\n", v);
    return 0;
}

int shell_cmd_wifi_auto_roam(int argc, char *argv[])
{
    (void)wifi_sys_config_load(NULL);
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("wifi_auto_roam: %d (usage: wifi_auto_roam <0|1>)\r\n", c.roam_enable ? 1 : 0);
        return 0;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("wifi_auto_roam: littlefs not mounted\r\n");
        return -1;
    }
    unsigned long v = strtoul(argv[1], NULL, 10);
    c.roam_enable = (v != 0);
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("wifi_auto_roam: save failed\r\n");
        return -1;
    }
    out_shell_printf("wifi_auto_roam: set to %d (saved)\r\n", c.roam_enable ? 1 : 0);
    return 0;
}

int shell_cmd_wifi_roam_delta(int argc, char *argv[])
{
    (void)wifi_sys_config_load(NULL);
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("wifi_roam_delta: %ld dB (usage: wifi_roam_delta [<0-100>])\r\n", (long)c.roam_delta_db);
        return 0;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("wifi_roam_delta: littlefs not mounted\r\n");
        return -1;
    }
    long d = strtol(argv[1], NULL, 10);
    if (d < 0) {
        d = 0;
    }
    if (d > 100) {
        d = 100;
    }
    c.roam_delta_db = (int32_t)d;
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("wifi_roam_delta: save failed\r\n");
        return -1;
    }
    out_shell_printf("wifi_roam_delta: set to %ld dB (saved)\r\n", d);
    return 0;
}

int shell_cmd_wifi_auto_status(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    (void)wifi_sys_config_load(NULL);
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    out_shell_printf("auto connect: %d, auto period: %lu s, roam: %d, roam_delta: %ld dB\r\n",
                     c.auto_connect_enable ? 1 : 0,
                     (unsigned long)c.period_sec, c.roam_enable ? 1 : 0,
                     (long)c.roam_delta_db);

    wifi_worker_job_t *j = cli_wifi_job_take();
    j->op = WIFI_JOB_GET_LINK;
    if (wifi_worker_run(j, pdMS_TO_TICKS(4000)) != 0) {
        out_shell_printf("worker: busy or timeout\r\n");
        return -1;
    }
    out_shell_printf("link (worker): %s (%d)\r\n", app_cyw43_link_caption(j->link_status), j->link_status);
    return 0;
}

static struct netif *app_netif_wl(void)
{
    for (struct netif *n = netif_list; n != NULL; n = n->next) {
        if (n->name[0] == 'w' && n->name[1] == 'l') {
            return n;
        }
    }
    return NULL;
}

int shell_cmd_ip(int argc, char *argv[])
{
    if (argc < 2) {
        out_shell_printf("usage: ip dhcp | ip static <ip> <mask> <gw>\r\n");
        return -1;
    }

    cyw43_arch_lwip_begin();
    struct netif *n = app_netif_wl();
    if (n == NULL) {
        cyw43_arch_lwip_end();
        out_shell_printf("no wl netif\r\n");
        return -1;
    }

    if (strcmp(argv[1], "dhcp") == 0) {
#if LWIP_DHCP
        dhcp_stop(n);
        dhcp_start(n);
#endif
        cyw43_arch_lwip_end();
        out_shell_printf("dhcp restarted on wl\r\n");
        return 0;
    }

    if (strcmp(argv[1], "static") == 0) {
        if (argc < 5) {
            cyw43_arch_lwip_end();
            out_shell_printf("usage: ip static <ip> <mask> <gw>\r\n");
            return -1;
        }
        ip4_addr_t ip;
        ip4_addr_t nm;
        ip4_addr_t gw;
        if (!ip4addr_aton(argv[2], &ip) || !ip4addr_aton(argv[3], &nm) || !ip4addr_aton(argv[4], &gw)) {
            cyw43_arch_lwip_end();
            out_shell_printf("bad ipv4 address\r\n");
            return -1;
        }
#if LWIP_DHCP
        dhcp_stop(n);
#endif
        netif_set_addr(n, &ip, &nm, &gw);
        cyw43_arch_lwip_end();
        out_shell_printf("static ipv4 set on wl\r\n");
        return 0;
    }

    cyw43_arch_lwip_end();
    out_shell_printf("unknown subcommand (use dhcp | static)\r\n");
    return -1;
}

#endif /* CYW43_WL_GPIO_LED_PIN */
