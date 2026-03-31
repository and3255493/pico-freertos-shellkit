/**
 * Telnet remote shell configuration (wifi_sys.cfg)
 */
#include "cli_telnet_cmds.h"

#include "app_lfs.h"
#include "shell_cfg_user.h"
#include "wifi_system_config.h"
#include "remote_shell.h"
#include "remote_shell_telnet_diag.h"
#include "out_shell.h"

#include "shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int need_root(void)
{
    Shell *sh = shellGetCurrent();
    if (sh == NULL || sh->info.user == NULL || sh->info.user->data.user.name == NULL) {
        out_shell_printf("telnet: no session\r\n");
        return -1;
    }
    if (!sh->status.isChecked) {
        out_shell_printf("telnet: login required\r\n");
        return -1;
    }
    if (strcmp(sh->info.user->data.user.name, SHELL_DEFAULT_USER) != 0) {
        out_shell_printf("telnet: root only\r\n");
        return -1;
    }
    return 0;
}

int shell_cmd_telnet_enable(int argc, char *argv[])
{
    if (need_root() != 0) {
        return -1;
    }
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("telnet_enable=%d (usage: telnet_enable [0|1])\r\n", c.telnet_enable ? 1 : 0);
        return 0;
    }
    if (strcmp(argv[1], "0") == 0 || strcasecmp(argv[1], "off") == 0) {
        c.telnet_enable = false;
    } else if (strcmp(argv[1], "1") == 0 || strcasecmp(argv[1], "on") == 0) {
        c.telnet_enable = true;
    } else {
        out_shell_printf("usage: telnet_enable [0|1]\r\n");
        return -1;
    }

#if defined(CYW43_LWIP)
    // Best-effort: start telnet service immediately after enabling.
    // This makes behavior independent of main.c startup wiring and helps debugging.
    if (c.telnet_enable) {
        remote_shell_start();
    }
#endif

    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&c);
        out_shell_printf("telnet_enable=%d (not saved: lfs not mounted)\r\n", c.telnet_enable ? 1 : 0);
        return 0;
    }
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("telnet_enable: save failed\r\n");
        return -1;
    }
    out_shell_printf("telnet_enable=%d (saved)\r\n", c.telnet_enable ? 1 : 0);
    return 0;
}

int shell_cmd_telnet_port(int argc, char *argv[])
{
    if (need_root() != 0) {
        return -1;
    }
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("telnet_port=%u (usage: telnet_port <1..65535>)\r\n", (unsigned)c.telnet_port);
        return 0;
    }
    unsigned long p = strtoul(argv[1], NULL, 10);
    if (p < 1u || p > 65535u) {
        out_shell_printf("usage: telnet_port <1..65535>\r\n");
        return -1;
    }
    c.telnet_port = (uint16_t)p;
    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&c);
        out_shell_printf("telnet_port=%u (not saved: lfs not mounted)\r\n", (unsigned)c.telnet_port);
        return 0;
    }
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("telnet_port: save failed\r\n");
        return -1;
    }
    out_shell_printf("telnet_port=%u (saved)\r\n", (unsigned)c.telnet_port);
    return 0;
}

int shell_cmd_telnet_timeout(int argc, char *argv[])
{
    if (need_root() != 0) {
        return -1;
    }
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("telnet_idle_timeout_sec=%lu (usage: telnet_timeout <sec>, 0=disable)\r\n",
                         (unsigned long)c.telnet_idle_timeout_sec);
        return 0;
    }
    unsigned long t = strtoul(argv[1], NULL, 10);
    if (t > 86400u) {
        out_shell_printf("usage: telnet_timeout <0..86400>\r\n");
        return -1;
    }
    c.telnet_idle_timeout_sec = (uint32_t)t;
    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&c);
        out_shell_printf("telnet_idle_timeout_sec=%lu (not saved: lfs not mounted)\r\n", (unsigned long)c.telnet_idle_timeout_sec);
        return 0;
    }
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("telnet_timeout: save failed\r\n");
        return -1;
    }
    out_shell_printf("telnet_idle_timeout_sec=%lu (saved)\r\n", (unsigned long)c.telnet_idle_timeout_sec);
    return 0;
}

int shell_cmd_telnet_window(int argc, char *argv[])
{
    if (need_root() != 0) {
        return -1;
    }
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("telnet_takeover_window_sec=%lu (usage: telnet_window <1..60>)\r\n",
                         (unsigned long)c.telnet_takeover_window_sec);
        return 0;
    }
    unsigned long t = strtoul(argv[1], NULL, 10);
    if (t < 1u || t > 60u) {
        out_shell_printf("usage: telnet_window <1..60>\r\n");
        return -1;
    }
    c.telnet_takeover_window_sec = (uint32_t)t;
    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&c);
        out_shell_printf("telnet_takeover_window_sec=%lu (not saved: lfs not mounted)\r\n",
                         (unsigned long)c.telnet_takeover_window_sec);
        return 0;
    }
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("telnet_window: save failed\r\n");
        return -1;
    }
    out_shell_printf("telnet_takeover_window_sec=%lu (saved)\r\n", (unsigned long)c.telnet_takeover_window_sec);
    return 0;
}

int shell_cmd_telnet_status(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    remote_shell_telnet_debug_dump();
    return 0;
}

