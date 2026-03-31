/**
 * WiFi 配网命令（Letter Shell 与 FreeRTOS+CLI 共用实现）
 */
#ifndef CLI_WIFI_CMDS_H
#define CLI_WIFI_CMDS_H

#include <stddef.h>

#ifdef CYW43_WL_GPIO_LED_PIN

int shell_cmd_wifi_sta(int argc, char *argv[]);
int shell_cmd_ifconfig(int argc, char *argv[]);
int shell_cmd_net_status(int argc, char *argv[]);
int shell_cmd_wifi_disconnect(int argc, char *argv[]);
int shell_cmd_wifi_scan(int argc, char *argv[]);
int shell_cmd_ip(int argc, char *argv[]);
int shell_cmd_wifi_auto_connect(int argc, char *argv[]);
int shell_cmd_wifi_auto_period(int argc, char *argv[]);
int shell_cmd_wifi_auto_roam(int argc, char *argv[]);
int shell_cmd_wifi_roam_delta(int argc, char *argv[]);
int shell_cmd_wifi_auto_status(int argc, char *argv[]);

#endif

#endif
