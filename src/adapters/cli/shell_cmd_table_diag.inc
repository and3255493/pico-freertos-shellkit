/* 诊断输出配置（/wifi_sys.cfg） */
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, diag_enable,
                     shell_cmd_diag_enable, diag_enable [0|1] on|off - root only),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, diag_level,
                     shell_cmd_diag_level, diag_level error|warn|info|debug|0..3 - root only),
