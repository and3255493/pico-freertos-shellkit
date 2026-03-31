/**
 * 基于 pico-examples/freertos/hello_freertos，单核 + Pico 2 W（CYW43 LED）。
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/flash.h"

#ifdef CYW43_WL_GPIO_LED_PIN
#include "pico/cyw43_arch.h"
#include "wifi_auto.h"
#include "wifi_worker.h"
#endif

#include "FreeRTOS.h"
#include "task.h"

#ifndef PICO_CLI_BACKEND
#define PICO_CLI_BACKEND 0
#endif

#ifndef PICO_CLI_TRANSPORT_USB
#define PICO_CLI_TRANSPORT_USB 0
#endif

#if PICO_CLI_BACKEND != 0
#include "cli.h"
#endif

#include "app_lfs.h"

#include "remote_shell.h"

#ifdef PICO_DIAG_ENABLE
#include "console_port.h"
#include "diag_sink.h"
#include "wifi_system_config.h"
#include "out_log.h"
#endif

#ifndef RUN_FREE_RTOS_ON_CORE
#define RUN_FREE_RTOS_ON_CORE 0
#endif

#ifndef USE_LED
#define USE_LED 1
#endif

#define LED_DELAY_MS 2000

#define MAIN_TASK_PRIORITY (tskIDLE_PRIORITY + 2UL)
/* 高于 letter_shell(tskIDLE+3)，避免 USB/stdio 忙等时呼吸灯被饿死 */
#define BLINK_TASK_PRIORITY (tskIDLE_PRIORITY + 4UL)

/* CYW43+lwIP 初始化在独立任务 cyw43_bringup_task 中执行（大栈），main_task 仅负责拉起各任务 */
#ifdef CYW43_WL_GPIO_LED_PIN
#ifndef CYW43_BRINGUP_STACK_WORDS
#define CYW43_BRINGUP_STACK_WORDS 8192u
#endif
/* 低于 blink(+4)，便于 USB/灯在长时间 WiFi 初始化期间仍能调度 */
#ifndef CYW43_BRINGUP_TASK_PRIO
#define CYW43_BRINGUP_TASK_PRIO (tskIDLE_PRIORITY + 3)
#endif
#endif

#define MAIN_TASK_STACK_SIZE configMINIMAL_STACK_SIZE
#define BLINK_TASK_STACK_SIZE configMINIMAL_STACK_SIZE

#if (configNUMBER_OF_CORES > 1)
static void flash_core_init_task(__unused void *param)
{
    (void)param;
    (void)flash_safe_execute_core_init();
    vTaskDelete(NULL);
}
#endif

#ifdef CYW43_WL_GPIO_LED_PIN
/** 仅在为 true 时方可调用 cyw43_arch_gpio_put，否则 init 失败会 HardFault（多任务可见） */
static volatile bool s_cyw43_driver_ok;
#endif

#if USE_LED
static void set_led(bool led_on)
{
#if defined PICO_DEFAULT_LED_PIN
    gpio_put(PICO_DEFAULT_LED_PIN, led_on);
#elif defined(CYW43_WL_GPIO_LED_PIN)
    if (s_cyw43_driver_ok) {
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, led_on);
    }
#endif
}

static void init_led(void)
{
#if defined PICO_DEFAULT_LED_PIN
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
#elif defined(CYW43_WL_GPIO_LED_PIN)
    /* cyw43_arch_init 在 cyw43_bringup_task；未完成或失败时禁止 gpio_put，避免 HardFault */
    if (s_cyw43_driver_ok) {
        set_led(false);
    }
#endif
}

void blink_task(__unused void *params)
{
    bool on = false;
    out_log_printf("blink_task starts\n");
    init_led();
    while (true) {
        set_led(on);
        on = !on;
        vTaskDelay(pdMS_TO_TICKS(LED_DELAY_MS));
    }
}
#endif

#ifdef CYW43_WL_GPIO_LED_PIN
/**
 * 单独任务 + 大栈执行 cyw43_arch_init / worker / auto，避免在 main_task（小栈）里初始化导致栈溢出或长时间阻塞、
 * blink/USB 永远不启动。
 */
static void cyw43_bringup_task(__unused void *param)
{
    s_cyw43_driver_ok = false;
    int cyw_err = cyw43_arch_init();
    if (cyw_err != 0) {
        out_log_printf("cyw43_arch_init failed: %d\n", cyw_err);
        vTaskDelete(NULL);
        return;
    }

    s_cyw43_driver_ok = true;
    wifi_worker_init();
    if (wifi_worker_is_ready()) {
        app_wifi_auto_start();
    } else {
        out_log_printf("wifi_worker_init failed (no worker task)\n");
    }
    vTaskDelete(NULL);
}
#endif

void main_task(__unused void *params)
{
#ifdef PICO_DIAG_ENABLE
    (void)wifi_sys_config_load(NULL);
    console_port_init();
    diag_sink_task_start();
#endif
#if USE_LED
#if configSUPPORT_STATIC_ALLOCATION
    static StackType_t blink_stack[BLINK_TASK_STACK_SIZE];
    static StaticTask_t blink_buf;
    xTaskCreateStatic(blink_task, "BlinkThread", BLINK_TASK_STACK_SIZE, NULL, BLINK_TASK_PRIORITY, blink_stack, &blink_buf);
#else
    static_assert(configSUPPORT_DYNAMIC_ALLOCATION, "");
    if (xTaskCreate(blink_task, "BlinkThread", BLINK_TASK_STACK_SIZE, NULL, BLINK_TASK_PRIORITY, NULL) != pdPASS) {
        out_log_printf("blink task create failed\n");
    }
#endif
#endif

    /* littleFS：延后仅 mount；首次需手动 fs_format，避免长时间 Flash 关中断拖死 USB/调度 */
    app_lfs_start_bootstrap_task();

#if (configNUMBER_OF_CORES > 1)
    /* For SMP dual-core, flash_safe_execute requires per-core init (core1 must call it too). */
    (void)flash_safe_execute_core_init(); /* current core */
    TaskHandle_t h = NULL;
    if (xTaskCreate(flash_core_init_task, "flash_c1", 256, NULL, tskIDLE_PRIORITY + 3, &h) == pdPASS) {
#if configUSE_CORE_AFFINITY && configNUMBER_OF_CORES > 1
        vTaskCoreAffinitySet(h, 1);
#endif
    }
#endif

#ifdef CYW43_WL_GPIO_LED_PIN
    if (xTaskCreate(cyw43_bringup_task, "cyw43_bringup", CYW43_BRINGUP_STACK_WORDS, NULL, CYW43_BRINGUP_TASK_PRIO, NULL) !=
        pdPASS) {
        out_log_printf("cyw43_bringup task create failed (heap?)\n");
    }
#endif

#if PICO_CLI_BACKEND != 0
    cli_start();
#endif

    remote_shell_start();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

void vLaunch(void)
{
    TaskHandle_t task;
#if configSUPPORT_STATIC_ALLOCATION
    static StackType_t main_stack[MAIN_TASK_STACK_SIZE];
    static StaticTask_t main_buf;
    task = xTaskCreateStatic(main_task, "MainThread", MAIN_TASK_STACK_SIZE, NULL, MAIN_TASK_PRIORITY, main_stack, &main_buf);
#else
    static_assert(configSUPPORT_DYNAMIC_ALLOCATION, "");
    xTaskCreate(main_task, "MainThread", MAIN_TASK_STACK_SIZE, NULL, MAIN_TASK_PRIORITY, &task);
#endif
#if configUSE_CORE_AFFINITY && configNUMBER_OF_CORES > 1
    vTaskCoreAffinitySet(task, 1);
#else
    (void)task;
#endif
    vTaskStartScheduler();
}

int main(void)
{
    stdio_init_all();

#if PICO_CLI_BACKEND != 0
#if !PICO_CLI_TRANSPORT_USB
    cli_uart_init();
#endif
#endif

#if (configNUMBER_OF_CORES > 1)
    const char *rtos_name = "FreeRTOS SMP";
#else
    const char *rtos_name = "FreeRTOS";
#endif

#if (configNUMBER_OF_CORES > 1)
    out_log_printf("Starting %s on both cores:\n", rtos_name);
    vLaunch();
#elif (RUN_FREE_RTOS_ON_CORE == 1 && configNUMBER_OF_CORES == 1)
    out_log_printf("Starting %s on core 1:\n", rtos_name);
    multicore_launch_core1(vLaunch);
    while (true) {
        tight_loop_contents();
    }
#else
    out_log_printf("Starting %s on core 0:\n", rtos_name);
    vLaunch();
#endif
    return 0;
}
