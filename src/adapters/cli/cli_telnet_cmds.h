// Telnet remote shell configuration commands (root-only)
#ifndef CLI_TELNET_CMDS_H
#define CLI_TELNET_CMDS_H

int shell_cmd_telnet_enable(int argc, char *argv[]);
int shell_cmd_telnet_port(int argc, char *argv[]);
int shell_cmd_telnet_timeout(int argc, char *argv[]);
int shell_cmd_telnet_window(int argc, char *argv[]);
int shell_cmd_telnet_status(int argc, char *argv[]);

#endif

