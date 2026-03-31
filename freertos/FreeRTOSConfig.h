#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "FreeRTOSConfig_examples_common.h"

/* Enable static allocation (required for xTaskCreateStatic in telnet service). */
#undef configSUPPORT_STATIC_ALLOCATION
#define configSUPPORT_STATIC_ALLOCATION         1

/* 任务 CPU 占用：CLI `cpu` 命令依赖 vTaskGetRunTimeStats */
#undef configGENERATE_RUN_TIME_STATS
#define configGENERATE_RUN_TIME_STATS           1
#undef configUSE_STATS_FORMATTING_FUNCTIONS
#define configUSE_STATS_FORMATTING_FUNCTIONS    1

/*
 * 运行时间统计计数器：不可在此文件 #include hardware/timer.h（会早于 pico.h 完成而编译失败）。
 * 实现在 src/freertos_run_time_port.c，通过下方宏调用。
 */
extern uint32_t app_freertos_run_time_counter_get(void);

#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS()    ((void)0)
#define portGET_RUN_TIME_COUNTER_VALUE()            ((uint32_t)app_freertos_run_time_counter_get())

#ifndef configCOMMAND_INT_MAX_OUTPUT_SIZE
#define configCOMMAND_INT_MAX_OUTPUT_SIZE 1536
#endif

#endif
