/**
 * Letter Shell 用户配置（由 CMake 传入 SHELL_CFG_USER 包含）
 * 使用命令表模式，避免为 GCC 配置 .shellCommand 链接段。
 */
#ifndef SHELL_CFG_USER_H
#define SHELL_CFG_USER_H

#include <stddef.h>

#define SHELL_USING_CMD_EXPORT 0

#define PICO_SHELL_FS_AUTH 1

#ifndef SHELL_DEFAULT_USER
#define SHELL_DEFAULT_USER "root"
#endif
#ifndef SHELL_DEFAULT_USER_PASSWORD
#define SHELL_DEFAULT_USER_PASSWORD ""
#endif

/**
 * Shell permission bits (low 8 bits, checked by shellCheckPermission()).
 * - Commands set a required permission mask via SHELL_CMD_PERMISSION(mask)
 * - Users carry a permission mask in user ShellCommand .attr.attrs.permission
 */
#ifndef SHELL_PERM_USER
#define SHELL_PERM_USER (1u << 0)
#endif
#ifndef SHELL_PERM_ROOT
#define SHELL_PERM_ROOT (1u << 7)
#endif

#endif
