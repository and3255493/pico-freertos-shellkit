/**
 * FreeRTOS 通用 CLI：CPU 统计、任务列表、栈、堆、复位、可选 suspend/resume
 */
#include "pico.h"

#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"

#include "cpu_cores_stats.h"
#include "out_shell.h"

#define CLI_TASK_INFO_MAX 32

static TaskStatus_t s_task_snap[CLI_TASK_INFO_MAX];

#if (configUSE_TRACE_FACILITY == 1)

static const char *task_state_str(eTaskState st)
{
    switch (st) {
    case eRunning:
        return "RUN";
    case eReady:
        return "RDY";
    case eBlocked:
        return "BLK";
    case eSuspended:
        return "SUSP";
    case eDeleted:
        return "DEL";
    default:
        return "?";
    }
}

static size_t tasks_format(char *buf, size_t cap)
{
    if (cap == 0) {
        return 0;
    }
    configRUN_TIME_COUNTER_TYPE dummy_total = 0;
    UBaseType_t n = uxTaskGetSystemState(s_task_snap, CLI_TASK_INFO_MAX, &dummy_total);
    size_t used = 0;
    int w;

#if (configGENERATE_RUN_TIME_STATS == 1)
    w = snprintf(buf + used, cap - used,
                 "%-*s %5s %4s %6s %12s\r\n",
                 (int)configMAX_TASK_NAME_LEN - 1, "Task", "State", "Prio", "StkHWM", "RunCnt");
#else
    w = snprintf(buf + used, cap - used,
                 "%-*s %5s %4s %6s\r\n",
                 (int)configMAX_TASK_NAME_LEN - 1, "Task", "State", "Prio", "StkHWM");
#endif
    if (w < 0) {
        buf[0] = '\0';
        return 0;
    }
    used += (size_t)w;
    if (used >= cap) {
        buf[cap - 1] = '\0';
        return cap - 1;
    }

    if (n == 0) {
        w = snprintf(buf + used, cap - used, "(no tasks or buffer too small)\r\n");
        if (w > 0) {
            used += (size_t)w;
        }
        if (used >= cap) {
            buf[cap - 1] = '\0';
        }
        return used;
    }

    for (UBaseType_t i = 0; i < n && used + 96 < cap; i++) {
#if (configGENERATE_RUN_TIME_STATS == 1)
        w = snprintf(buf + used, cap - used,
                     "%-*s %5s %4lu %6lu %12lu\r\n",
                     (int)configMAX_TASK_NAME_LEN - 1,
                     s_task_snap[i].pcTaskName,
                     task_state_str(s_task_snap[i].eCurrentState),
                     (unsigned long)s_task_snap[i].uxCurrentPriority,
                     (unsigned long)s_task_snap[i].usStackHighWaterMark,
                     (unsigned long)s_task_snap[i].ulRunTimeCounter);
#else
        w = snprintf(buf + used, cap - used,
                     "%-*s %5s %4lu %6lu\r\n",
                     (int)configMAX_TASK_NAME_LEN - 1,
                     s_task_snap[i].pcTaskName,
                     task_state_str(s_task_snap[i].eCurrentState),
                     (unsigned long)s_task_snap[i].uxCurrentPriority,
                     (unsigned long)s_task_snap[i].usStackHighWaterMark);
#endif
        if (w < 0) {
            break;
        }
        if ((size_t)w >= cap - used) {
            used = cap - 1;
            break;
        }
        used += (size_t)w;
    }

    buf[used < cap ? used : cap - 1] = '\0';
    return used;
}

#endif /* configUSE_TRACE_FACILITY */

int shell_cmd_tasks(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
#if (configUSE_TRACE_FACILITY == 1)
    static char out[2048];
    out[0] = '\0';
    (void)tasks_format(out, sizeof(out));
    out_shell_printf("%s", out);
#else
    out_shell_printf("configUSE_TRACE_FACILITY required\r\n");
#endif
    return 0;
}

static size_t stack_one_format(char *buf, size_t cap, TaskHandle_t h, const char *label)
{
    if (h == NULL || cap == 0) {
        if (cap > 0) {
            buf[0] = '\0';
        }
        return 0;
    }
    UBaseType_t hwm = uxTaskGetStackHighWaterMark(h);
    int n = snprintf(buf, cap, "%s stack HWM (words): %lu\r\n", label, (unsigned long)hwm);
    if (n < 0) {
        buf[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

int shell_cmd_stack(int argc, char *argv[])
{
    char line[96];
    if (argc >= 2 && argv[1][0] != '\0') {
        TaskHandle_t h = xTaskGetHandle(argv[1]);
        if (h == NULL) {
            out_shell_printf("unknown task: %s\r\n", argv[1]);
            return -1;
        }
        (void)stack_one_format(line, sizeof(line), h, argv[1]);
        out_shell_printf("%s", line);
        return 0;
    }
    TaskHandle_t cur = xTaskGetCurrentTaskHandle();
    const char *name = pcTaskGetName(cur);
    if (name == NULL || name[0] == '\0') {
        name = "(current)";
    }
    (void)stack_one_format(line, sizeof(line), cur, name);
    out_shell_printf("%s", line);
    return 0;
}

int shell_cmd_uptime(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    TickType_t t = xTaskGetTickCount();
    out_shell_printf("ticks: %lu  ms: %lu\r\n", (unsigned long)t,
                     (unsigned long)((uint64_t)t * (uint64_t)portTICK_PERIOD_MS));
    return 0;
}

int shell_cmd_heap(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    size_t free_now = xPortGetFreeHeapSize();
    size_t min_ever = xPortGetMinimumEverFreeHeapSize();
    out_shell_printf("heap free: %u bytes\r\n", (unsigned)free_now);
    out_shell_printf("heap min-ever-free: %u bytes\r\n", (unsigned)min_ever);
    out_shell_printf("heap total (config): %u bytes\r\n", (unsigned)configTOTAL_HEAP_SIZE);
    return 0;
}

int shell_cmd_reboot(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    out_shell_printf("reboot...\r\n");
    watchdog_reboot(0, 0, 0);
    return 0;
}

int shell_cmd_bootsel(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    out_shell_printf("usb boot (UF2)...\r\n");
    reset_usb_boot(0, 0);
    return 0;
}

#if defined(CLI_DEBUG_TASK_CTL) && CLI_DEBUG_TASK_CTL

static int task_ctl_allowed(TaskHandle_t h, const char *name)
{
    if (h == NULL) {
        return 0;
    }
    if (h == xTaskGetCurrentTaskHandle()) {
        return 0;
    }
    if (h == xTaskGetIdleTaskHandle()) {
        return 0;
    }
    if (name != NULL) {
        if (strcmp(name, "IDLE") == 0 || strcmp(name, "Tmr Svc") == 0) {
            return 0;
        }
    }
    return 1;
}

int shell_cmd_suspend(int argc, char *argv[])
{
    if (argc < 2 || argv[1][0] == '\0') {
        out_shell_printf("usage: suspend <task_name>\r\n");
        return -1;
    }
    TaskHandle_t h = xTaskGetHandle(argv[1]);
    if (h == NULL) {
        out_shell_printf("unknown task: %s\r\n", argv[1]);
        return -1;
    }
    if (!task_ctl_allowed(h, argv[1])) {
        out_shell_printf("refused: cannot suspend this task\r\n");
        return -1;
    }
    vTaskSuspend(h);
    out_shell_printf("suspended: %s\r\n", argv[1]);
    return 0;
}

int shell_cmd_resume(int argc, char *argv[])
{
    if (argc < 2 || argv[1][0] == '\0') {
        out_shell_printf("usage: resume <task_name>\r\n");
        return -1;
    }
    TaskHandle_t h = xTaskGetHandle(argv[1]);
    if (h == NULL) {
        out_shell_printf("unknown task: %s\r\n", argv[1]);
        return -1;
    }
    vTaskResume(h);
    out_shell_printf("resumed: %s\r\n", argv[1]);
    return 0;
}

#else

int shell_cmd_suspend(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    out_shell_printf("suspend: disabled (rebuild with -DCLI_DEBUG_TASK_CTL=ON)\r\n");
    return -1;
}

int shell_cmd_resume(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    out_shell_printf("resume: disabled (rebuild with -DCLI_DEBUG_TASK_CTL=ON)\r\n");
    return -1;
}

#endif /* CLI_DEBUG_TASK_CTL */

#if (configGENERATE_RUN_TIME_STATS == 1) && (configUSE_TRACE_FACILITY == 1)

#define CLI_CPU_STATS_MAX_TASKS 32

static TaskStatus_t s_cpu_task_status[CLI_CPU_STATS_MAX_TASKS];

static uint32_t cpu_runtime_pct(configRUN_TIME_COUNTER_TYPE counter,
                                configRUN_TIME_COUNTER_TYPE total_raw)
{
    if (total_raw == 0) {
        return 0;
    }
    if (total_raw >= 100) {
        configRUN_TIME_COUNTER_TYPE denom = total_raw / 100U;
        return denom > 0 ? (uint32_t)(counter / denom) : 0U;
    }
    return (uint32_t)((counter * 100ULL) / total_raw);
}

static void cpu_fmt_pct_col(char *out, size_t outsz, uint32_t pct,
                            configRUN_TIME_COUNTER_TYPE counter)
{
    if (pct > 0U) {
        snprintf(out, outsz, "%3u%%", (unsigned)pct);
    } else if (counter > 0) {
        snprintf(out, outsz, "<1%%");
    } else {
        snprintf(out, outsz, "0%%");
    }
}

static size_t cpu_stats_format(char *buf, size_t cap)
{
    size_t used = 0;
    int n;
    configRUN_TIME_COUNTER_TYPE total_raw = 0;
    UBaseType_t n_tasks = uxTaskGetSystemState(s_cpu_task_status, CLI_CPU_STATS_MAX_TASKS, &total_raw);

    n = snprintf(buf + used, cap > used ? cap - used : 0,
                 "%-*s %12s %5s\r\n",
                 (int)configMAX_TASK_NAME_LEN - 1, "Task", "Abs cnt", "Pct");
    if (n < 0) {
        return 0;
    }
    used += (size_t)n;
    if (used >= cap) {
        return used;
    }

    {
        const int nm = (int)configMAX_TASK_NAME_LEN - 1;
        const int sep_len = nm + 1 + 12 + 1 + 5;
        char sep[64];
        int sl = sep_len;
        if (sl < 0) {
            sl = 0;
        }
        if (sl >= (int)sizeof(sep)) {
            sl = (int)sizeof(sep) - 1;
        }
        memset(sep, '-', (size_t)sl);
        sep[sl] = '\0';
        n = snprintf(buf + used, cap > used ? cap - used : 0, "%s\r\n", sep);
    }
    if (n < 0) {
        return used;
    }
    used += (size_t)n;

    if (used >= cap) {
        return used;
    }

    if (n_tasks == 0) {
        (void)snprintf(buf + used, cap > used ? cap - used : 0, "(uxTaskGetSystemState: array too small?)\r\n");
        return strlen(buf);
    }

    if (total_raw == 0) {
        (void)snprintf(buf + used, cap > used ? cap - used : 0, "(no runtime counter yet)\r\n");
        return strlen(buf);
    }

    for (UBaseType_t i = 0; i < n_tasks; i++) {
        uint32_t pct = cpu_runtime_pct(s_cpu_task_status[i].ulRunTimeCounter, total_raw);
        char pctcol[8];
        cpu_fmt_pct_col(pctcol, sizeof(pctcol), pct, s_cpu_task_status[i].ulRunTimeCounter);

        size_t rem = (cap > used) ? cap - used : 0;
        n = snprintf(buf + used, rem,
                     "%-*s %12lu %5s\r\n",
                     (int)configMAX_TASK_NAME_LEN - 1,
                     s_cpu_task_status[i].pcTaskName,
                     (unsigned long)s_cpu_task_status[i].ulRunTimeCounter,
                     pctcol);
        if (n < 0) {
            break;
        }
        if (rem == 0 || (size_t)n >= rem) {
            if (cap > 0) {
                buf[cap - 1] = '\0';
            }
            used = cap - 1;
            break;
        }
        used += (size_t)n;
    }

    return used;
}

#endif /* RUN_TIME_STATS + TRACE_FACILITY */

int shell_cmd_cpu(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
#if (configGENERATE_RUN_TIME_STATS == 1) && (configUSE_TRACE_FACILITY == 1)
    static char stats[1536];
    stats[0] = '\0';
    (void)cpu_stats_format(stats, sizeof(stats));
    out_shell_printf("%s", stats);
#else
    out_shell_printf("RUN_TIME_STATS / TRACE_FACILITY not enabled\r\n");
#endif
    return 0;
}

static uint32_t u32_delta(uint32_t end, uint32_t start)
{
    return (uint32_t)(end - start);
}

static void print_core_busy(uint32_t core, uint32_t idle_us, uint32_t total_us)
{
    if (total_us == 0) {
        out_shell_printf("core%lu: (n/a)\r\n", (unsigned long)core);
        return;
    }
    if (idle_us > total_us) {
        idle_us = total_us;
    }
    uint32_t busy = (uint32_t)((100ULL * (uint64_t)(total_us - idle_us)) / (uint64_t)total_us);
    out_shell_printf("core%lu: busy %lu%% (idle %lu us / %lu us)\r\n",
                     (unsigned long)core,
                     (unsigned long)busy,
                     (unsigned long)idle_us,
                     (unsigned long)total_us);
}

extern uint32_t app_freertos_run_time_counter_get(void);

int shell_cmd_cpu_cores(int argc, char *argv[])
{
    unsigned long sec = 0;
    if (argc >= 2 && argv[1] != NULL && argv[1][0] != '\0') {
        sec = strtoul(argv[1], NULL, 10);
        if (sec > 10u) {
            sec = 10u; /* keep command latency bounded */
        }
    }

    uint32_t idle_start[2] = {0};
    if (cpu_cores_get_idle_runtime_us(idle_start) != 0) {
        out_shell_printf("cpu_cores: unsupported (need RUN_TIME_STATS + xTaskGetIdleTaskHandle)\r\n");
        return -1;
    }

    uint32_t t0 = app_freertos_run_time_counter_get();

    if (sec == 0) {
        /* Cumulative (since boot): busy% = 1 - idle / uptime */
        uint32_t uptime_ticks = (uint32_t)xTaskGetTickCount();
        uint32_t uptime_us = (uint32_t)((uint64_t)uptime_ticks * (uint64_t)portTICK_PERIOD_MS * 1000ULL);
        out_shell_printf("cpu_cores: cumulative (since boot)\r\n");
        print_core_busy(0, idle_start[0], uptime_us);
#if (configNUMBER_OF_CORES > 1)
        print_core_busy(1, idle_start[1], uptime_us);
#else
        out_shell_printf("core1: (dual-core disabled)\r\n");
#endif
        return 0;
    }

    vTaskDelay(pdMS_TO_TICKS(sec * 1000u));

    uint32_t idle_end[2] = {0};
    if (cpu_cores_get_idle_runtime_us(idle_end) != 0) {
        out_shell_printf("cpu_cores: read failed\r\n");
        return -1;
    }
    uint32_t t1 = app_freertos_run_time_counter_get();

    uint32_t dt = u32_delta(t1, t0);
    uint32_t didle0 = u32_delta(idle_end[0], idle_start[0]);
    uint32_t didle1 = u32_delta(idle_end[1], idle_start[1]);

    out_shell_printf("cpu_cores: last %lu s\r\n", sec);
    print_core_busy(0, didle0, dt);
#if (configNUMBER_OF_CORES > 1)
    print_core_busy(1, didle1, dt);
#else
    out_shell_printf("core1: (dual-core disabled)\r\n");
#endif
    return 0;
}
