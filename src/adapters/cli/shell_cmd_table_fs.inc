/* littlefs（app_lfs / cli_fs_cmds）；对外 ls/cat，实现仍为 shell_cmd_fs_ls / shell_cmd_fs_cat */
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, fs_info,
                     shell_cmd_fs_info, littlefs partition offset size blocks mount),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, ls,
                     shell_cmd_fs_ls, list directory default root ls [path]),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, cat,
                     shell_cmd_fs_cat, print file cat path),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, fs_format,
                     shell_cmd_fs_format, erase tail flash + littlefs + mount ~1min),
