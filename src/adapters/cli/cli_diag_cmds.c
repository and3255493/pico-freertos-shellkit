#include "cli_diag_cmds.h"

#include "app_lfs.h"
#include "shell_cfg_user.h"
#include "wifi_system_config.h"
#include "out_shell.h"

#include "shell.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

static int diag_cmd_need_root(void)
{
    Shell *sh = shellGetCurrent();
    if (sh == NULL || sh->info.user == NULL || sh->info.user->data.user.name == NULL) {
        out_shell_printf("diag: no session\r\n");
        return -1;
    }
    if (!sh->status.isChecked) {
        out_shell_printf("diag: login required\r\n");
        return -1;
    }
    if (strcmp(sh->info.user->data.user.name, SHELL_DEFAULT_USER) != 0) {
        out_shell_printf("diag: root only\r\n");
        return -1;
    }
    return 0;
}

static int parse_level_arg(const char *val)
{
    if (val == NULL) {
        return -1;
    }
    if (strlen(val) == 1 && val[0] >= '0' && val[0] <= '3') {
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

int shell_cmd_diag_enable(int argc, char *argv[])
{
    if (diag_cmd_need_root() != 0) {
        return -1;
    }
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("diag_enable=%d (usage: diag_enable [0|1])\r\n", c.diag_enable ? 1 : 0);
        return 0;
    }
    if (strcmp(argv[1], "0") == 0 || strcasecmp(argv[1], "off") == 0) {
        c.diag_enable = false;
    } else if (strcmp(argv[1], "1") == 0 || strcasecmp(argv[1], "on") == 0) {
        c.diag_enable = true;
    } else {
        out_shell_printf("usage: diag_enable [0|1]\r\n");
        return -1;
    }
    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&c);
        out_shell_printf("diag_enable=%d (not saved: lfs not mounted)\r\n", c.diag_enable ? 1 : 0);
        return 0;
    }
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("diag_enable: save failed\r\n");
        return -1;
    }
    out_shell_printf("diag_enable=%d (saved)\r\n", c.diag_enable ? 1 : 0);
    return 0;
}

int shell_cmd_diag_level(int argc, char *argv[])
{
    if (diag_cmd_need_root() != 0) {
        return -1;
    }
    wifi_sys_config_t c;
    wifi_sys_config_get(&c);
    if (argc < 2) {
        out_shell_printf("diag_level=%u (error=0 warn=1 info=2 debug=3)\r\n", (unsigned)c.diag_max_severity);
        return 0;
    }
    int ds = parse_level_arg(argv[1]);
    if (ds < 0 || ds > 3) {
        out_shell_printf("usage: diag_level error|warn|info|debug|0..3\r\n");
        return -1;
    }
    c.diag_max_severity = (uint8_t)ds;
    if (!app_lfs_mounted()) {
        wifi_sys_config_set(&c);
        out_shell_printf("diag_level=%u (not saved: lfs not mounted)\r\n", (unsigned)c.diag_max_severity);
        return 0;
    }
    if (wifi_sys_config_save(&c) != 0) {
        out_shell_printf("diag_level: save failed\r\n");
        return -1;
    }
    out_shell_printf("diag_level=%u (saved)\r\n", (unsigned)c.diag_max_severity);
    return 0;
}
