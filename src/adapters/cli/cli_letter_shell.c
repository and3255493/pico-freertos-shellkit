#if PICO_CLI_BACKEND == 1



#include "FreeRTOS.h"

#include "task.h"

#include "shell.h"

#include "app_lfs.h"
#include "console_port.h"
#include "shell_auth.h"

#include "cli_letter_shell.h"



#ifndef PICO_CLI_TRANSPORT_USB

#define PICO_CLI_TRANSPORT_USB 0

#endif



#if PICO_CLI_TRANSPORT_USB

#include <stdio.h>

#include "semphr.h"
#include "pico/stdio.h"

/*
 * USB: 绝不能先调用 getchar_timeout_us(0)：会进入 stdio_get_until 的 busy_wait，letter_shell
 * 优先级高于 Blink(+1) 时会饿死呼吸灯且串口像卡死。必须先 xSemaphoreTake/vTaskDelay 让出 CPU，
 * 再 getchar_timeout_us(0) 取 FIFO。
 */
#define USB_RX_SEM_MAX_COUNT 32u
#ifndef LETTER_SHELL_USB_RX_WAIT_TICKS
#define LETTER_SHELL_USB_RX_WAIT_TICKS pdMS_TO_TICKS(50)
#endif
#ifndef LETTER_SHELL_TASK_STACK_WORDS
#define LETTER_SHELL_TASK_STACK_WORDS 2048u
#endif

static SemaphoreHandle_t s_usb_rx_sem;

static void usb_rx_sem_drain_unused(void)
{
    if (s_usb_rx_sem == NULL) {
        return;
    }
    while (xSemaphoreTake(s_usb_rx_sem, 0) == pdTRUE) {
    }
}

static void usb_stdio_chars_available(void *param)
{
    (void)param;
    if (s_usb_rx_sem == NULL) {
        return;
    }
    BaseType_t hpw = pdFALSE;
    (void)xSemaphoreGiveFromISR(s_usb_rx_sem, &hpw);
    portYIELD_FROM_ISR(hpw);
}

#else

#include "cli_uart.h"

#endif



static Shell s_shell;

static char s_shell_buffer[512];



#if PICO_CLI_TRANSPORT_USB



static short user_shell_write(char *data, unsigned short len)

{

    if (len == 0) {

        return 0;

    }

    console_port_write(CONSOLE_PORT_USB_CDC, CONSOLE_PRIO_SHELL, (const uint8_t *)data, len);

    return (short)len;

}



static short user_shell_read(char *data, unsigned short len)

{

    if (len == 0) {

        return 0;

    }

    unsigned short n = 0;

    for (;;) {

        if (s_usb_rx_sem != NULL) {

            (void)xSemaphoreTake(s_usb_rx_sem, LETTER_SHELL_USB_RX_WAIT_TICKS);

        } else {

            vTaskDelay(pdMS_TO_TICKS(1));

        }

        int c = getchar_timeout_us(0);

        if (c != PICO_ERROR_TIMEOUT) {

            data[n++] = (char)c;

            usb_rx_sem_drain_unused();

            break;

        }

    }

    while (n < len) {

        int c = getchar_timeout_us(0);

        if (c == PICO_ERROR_TIMEOUT) {

            break;

        }

        data[n++] = (char)c;

    }

    if (n > 0) {

        usb_rx_sem_drain_unused();

    }

    return (short)n;

}



#else /* UART */



static short user_shell_write(char *data, unsigned short len)

{

    if (len == 0) {

        return 0;

    }

    console_port_write(CONSOLE_PORT_USB_CDC, CONSOLE_PRIO_SHELL, (const uint8_t *)data, len);

    return (short)len;

}



static short user_shell_read(char *data, unsigned short len)

{

    uart_inst_t *u = cli_uart_instance();

    unsigned short n = 0;

    while (n < len && uart_is_readable(u)) {

        data[n++] = (char)uart_getc(u);

    }

    if (n == 0) {

        while (!uart_is_readable(u)) {

            vTaskDelay(pdMS_TO_TICKS(1));

        }

        data[0] = (char)uart_getc(u);

        return 1;

    }

    return (short)n;

}



#endif /* PICO_CLI_TRANSPORT_USB */



static void letter_shell_task(void *param)

{

    Shell *shell = (Shell *)param;

    /* 等 lfs_boot 完成一次 mount 尝试（成败均结束），避免：
     * - 未挂载时空转 30s；或
     * - 完全不等待导致挂载已成功却先于 shell_auth_sync 执行、读不到账户文件 */
    app_lfs_wait_bootstrap_done();

    (void)shell_auth_sync_from_fs(shell);

    shellReprompt(shell);

    shellTask(shell);

}



void cli_letter_shell_start(void)

{

    console_port_init();

#if PICO_CLI_TRANSPORT_USB

    if (s_usb_rx_sem == NULL) {

        s_usb_rx_sem = xSemaphoreCreateCounting(USB_RX_SEM_MAX_COUNT, 0);

        if (s_usb_rx_sem != NULL) {

            stdio_set_chars_available_callback(usb_stdio_chars_available, NULL);

        }

    }

#endif

    s_shell.write = user_shell_write;

    s_shell.read = user_shell_read;



    shellInit(&s_shell, s_shell_buffer, sizeof(s_shell_buffer));



    if (xTaskCreate(letter_shell_task, "letter_shell", LETTER_SHELL_TASK_STACK_WORDS, &s_shell,

                    tskIDLE_PRIORITY + 3, NULL) != pdPASS) {

        /* 创建失败时无输出依赖 */

    }

}

Shell *cli_letter_shell_instance(void)
{
    return &s_shell;
}



#endif /* PICO_CLI_BACKEND == 1 */


