#ifndef CLI_H
#define CLI_H

#if PICO_CLI_BACKEND != 0

void cli_uart_init(void);
void cli_start(void);

#endif

#endif
