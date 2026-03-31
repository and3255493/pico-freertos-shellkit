#include "cli_uart.h"



#ifndef PICO_CLI_TRANSPORT_USB

#define PICO_CLI_TRANSPORT_USB 0

#endif



#if PICO_CLI_TRANSPORT_USB



void cli_uart_init(void)

{

}



uart_inst_t *cli_uart_instance(void)

{

    return NULL;

}



#else



#include "hardware/gpio.h"

#include "hardware/uart.h"

#ifndef PICO_DEFAULT_UART_BAUD_RATE

#define PICO_DEFAULT_UART_BAUD_RATE 115200

#endif



void cli_uart_init(void)

{

    uart_init(uart0, PICO_DEFAULT_UART_BAUD_RATE);

    gpio_set_function(PICO_DEFAULT_UART_TX_PIN, GPIO_FUNC_UART);

    gpio_set_function(PICO_DEFAULT_UART_RX_PIN, GPIO_FUNC_UART);

}



uart_inst_t *cli_uart_instance(void)

{

    return uart0;

}



#endif /* !PICO_CLI_TRANSPORT_USB */


