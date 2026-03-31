/* help / 账户管理 / 元命令（依赖 letter-shell 核心） */
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, help, shellHelp,
                     show command info\r\nhelp [cmd]),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, users, shell_cmd_users,
                     list all user),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, user_add,
                     shell_cmd_user_add, user_add name [password] file uses nopass or sha256:hex),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, user_del,
                     shell_cmd_user_del, user_del name),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_FUNC) | SHELL_CMD_DISABLE_RETURN, clear, shellClear,
                     clear console),
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_USER) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_FUNC) | SHELL_CMD_DISABLE_RETURN, sh,
                     SHELL_AGENCY_FUNC_NAME(shellRun), run command directly),
#if SHELL_EXEC_UNDEF_FUNC == 1
    SHELL_CMD_ITEM(SHELL_CMD_PERMISSION(SHELL_PERM_ROOT) | SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN) | SHELL_CMD_DISABLE_RETURN, exec, shellExecute,
                     execute function undefined),
#endif
