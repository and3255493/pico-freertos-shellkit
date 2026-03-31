#ifndef CLI_UART_H
#define CLI_UART_H

#include "hardware/uart.h"

/** 初始化 CLI 专用 UART（默认 UART0，TX=GPIO0 RX=GPIO1，115200） */
void cli_uart_init(void);

uart_inst_t *cli_uart_instance(void);

#endif
