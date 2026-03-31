/* 复位 / 调试任务控制 */
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, reboot,
                     shell_cmd_reboot, software reset),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, bootsel,
                     shell_cmd_bootsel, USB UF2 boot),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, suspend,
                     shell_cmd_suspend, suspend task (needs CLI_DEBUG_TASK_CTL)),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, resume,
                     shell_cmd_resume, resume task (needs CLI_DEBUG_TASK_CTL)),
