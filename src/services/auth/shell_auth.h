/**
 * littleFS 账户列表 + Letter Shell 登录（密码 SHA-256 十六进制存储）
 */
#ifndef SHELL_AUTH_H
#define SHELL_AUTH_H

#include "shell.h"

#ifndef SHELL_AUTH_SLOT_COUNT
#define SHELL_AUTH_SLOT_COUNT 8u
#endif

#ifndef SHELL_AUTH_NAME_MAX
#define SHELL_AUTH_NAME_MAX 24u
#endif

/** 与 shell_cmd_list 中 USER 槽位绑定的可写用户名缓冲 */
extern char shell_auth_slot_names[SHELL_AUTH_SLOT_COUNT][SHELL_AUTH_NAME_MAX];

/** 在 LFS 已挂载后调用：从文件加载用户、刷新槽位名，并进入 SSH 式两步登录（login → Password） */
int shell_auth_sync_from_fs(Shell *shell);

/** shellInit（PICO_FS_AUTH）时调用：占位用户，首帧提示符延后到 sync 之后 */
void shell_auth_shell_boot_init(Shell *shell);

/** 登录流程中「用户名」行是否明文回显（密码行仍为 *） */
int shell_auth_login_username_visible(void);

/** 是否处于 SSH 式两步登录（login / Password），与已登录后 user 切换要密码不同 */
int shell_auth_ssh_waiting(void);

/** 是否已完成登录（可向控制台输出诊断；供 diag_policy 使用，不依赖 shell 结构体） */
int shell_auth_diag_console_allowed(void);

/** 未登录（isChecked=0）时回车：SSH 阶段处理一行；否则按原逻辑校验密码 */
void shell_auth_login_or_password_line(Shell *shell);

/** Letter Shell 补丁调用的钩子（勿直接调用） */
int shell_auth_user_requires_password(const char *username);
int shell_auth_verify_password_line(const char *username, const char *plain_or_empty);
void shell_auth_set_user_hook(Shell *shell, const ShellCommand *user);

/** CLI */
int shell_cmd_user_add(int argc, char *argv[]);
int shell_cmd_user_del(int argc, char *argv[]);
int shell_cmd_acct_list(int argc, char *argv[]);
int shell_cmd_users(int argc, char *argv[]);

#endif
