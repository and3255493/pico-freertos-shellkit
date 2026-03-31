#ifndef REMOTE_SHELL_SHELL_ADAPTER_H
#define REMOTE_SHELL_SHELL_ADAPTER_H

#include <stdint.h>

typedef struct remote_shell_io {
    int sock;
    volatile uint32_t last_io_tick;
} remote_shell_io_t;

short remote_shell_sock_write(char *data, unsigned short len);
short remote_shell_sock_read(char *data, unsigned short len);

// Bind the current FreeRTOS task's active IO context.
void remote_shell_io_bind(remote_shell_io_t *io);
remote_shell_io_t *remote_shell_io_current(void);

#endif

