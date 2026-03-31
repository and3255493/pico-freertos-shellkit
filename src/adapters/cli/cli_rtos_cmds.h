/**
 * 与 CYW43 无关的 FreeRTOS CLI（任务/堆/复位等）
 */
#ifndef CLI_RTOS_CMDS_H
#define CLI_RTOS_CMDS_H

int shell_cmd_cpu(int argc, char *argv[]);
int shell_cmd_cpu_cores(int argc, char *argv[]);
int shell_cmd_tasks(int argc, char *argv[]);
int shell_cmd_stack(int argc, char *argv[]);
int shell_cmd_uptime(int argc, char *argv[]);
int shell_cmd_heap(int argc, char *argv[]);
int shell_cmd_reboot(int argc, char *argv[]);
int shell_cmd_bootsel(int argc, char *argv[]);
int shell_cmd_suspend(int argc, char *argv[]);
int shell_cmd_resume(int argc, char *argv[]);

#endif
