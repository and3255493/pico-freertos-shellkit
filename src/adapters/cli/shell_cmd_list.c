/**
 * Letter Shell 命令表（在官方表基础上增加工程命令）
 *
 * 单数组 shellCommandList[]：表项按依赖分文件维护（*.inc），此处 #include 拼装，对 Shell 零侵入。
 */
#include "shell.h"
#include "cli_diag_cmds.h"
#include "cli_telnet_cmds.h"
#include "cli_fs_cmds.h"
#include "shell_auth.h"

#if SHELL_USING_CMD_EXPORT != 1

extern int shellSetVar(char *name, int value);
extern void shellUp(Shell *shell);
extern void shellDown(Shell *shell);
extern void shellRight(Shell *shell);
extern void shellLeft(Shell *shell);
extern void shellTab(Shell *shell);
extern void shellBackspace(Shell *shell);
extern void shellDelete(Shell *shell);
extern void shellEnter(Shell *shell);
extern void shellHelp(int argc, char *argv[]);
extern void shellUsers(void);
extern void shellCmds(void);
extern void shellVars(void);
extern void shellKeys(void);
extern void shellClear(void);
#if SHELL_EXEC_UNDEF_FUNC == 1
extern int shellExecute(int argc, char *argv[]);
#endif

extern int shell_cmd_wifi_sta(int argc, char *argv[]);
extern int shell_cmd_ifconfig(int argc, char *argv[]);
extern int shell_cmd_net_status(int argc, char *argv[]);
extern int shell_cmd_wifi_disconnect(int argc, char *argv[]);
extern int shell_cmd_wifi_scan(int argc, char *argv[]);
extern int shell_cmd_ip(int argc, char *argv[]);
extern int shell_cmd_wifi_auto_connect(int argc, char *argv[]);
extern int shell_cmd_wifi_auto_period(int argc, char *argv[]);
extern int shell_cmd_wifi_auto_roam(int argc, char *argv[]);
extern int shell_cmd_wifi_roam_delta(int argc, char *argv[]);
extern int shell_cmd_wifi_auto_status(int argc, char *argv[]);
extern int shell_cmd_cpu(int argc, char *argv[]);
extern int shell_cmd_cpu_cores(int argc, char *argv[]);
extern int shell_cmd_tasks(int argc, char *argv[]);
extern int shell_cmd_stack(int argc, char *argv[]);
extern int shell_cmd_uptime(int argc, char *argv[]);
extern int shell_cmd_heap(int argc, char *argv[]);
extern int shell_cmd_reboot(int argc, char *argv[]);
extern int shell_cmd_bootsel(int argc, char *argv[]);
extern int shell_cmd_suspend(int argc, char *argv[]);
extern int shell_cmd_resume(int argc, char *argv[]);
extern int shell_cmd_telnet_enable(int argc, char *argv[]);
extern int shell_cmd_telnet_port(int argc, char *argv[]);
extern int shell_cmd_telnet_timeout(int argc, char *argv[]);
extern int shell_cmd_telnet_window(int argc, char *argv[]);
extern int shell_cmd_telnet_status(int argc, char *argv[]);

SHELL_AGENCY_FUNC(shellRun, shellGetCurrent(), (const char *)p1);

/* ENABLE_UNCHECKED：登录 isChecked=0 时 shellSeekCommand 仍可按名匹配 USER，否则 SSH login 永远找不到账户 */
#define SHELL_AUTH_USER_SLOT(_n)                                                                                       \
    {.attr.value = SHELL_CMD_PERMISSION(((_n) == 0) ? (SHELL_PERM_USER | SHELL_PERM_ROOT) : (SHELL_PERM_USER))        \
                 | SHELL_CMD_TYPE(SHELL_TYPE_USER) | SHELL_CMD_ENABLE_UNCHECKED,                                       \
     .data.user.name = shell_auth_slot_names[_n], .data.user.password = "", .data.user.desc = "account"}

const ShellCommand shellCommandList[] = {
#include "shell_cmd_table_auth.inc"
#include "shell_cmd_table_edit.inc"
#include "shell_cmd_table_shell.inc"
#include "shell_cmd_table_net.inc"
#include "shell_cmd_table_rtos.inc"
#include "shell_cmd_table_fs.inc"
#include "shell_cmd_table_system.inc"
#include "shell_cmd_table_diag.inc"
};

const unsigned short shellCommandCount = sizeof(shellCommandList) / sizeof(ShellCommand);

#endif
