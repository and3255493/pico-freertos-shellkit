/**
 * Per-core CPU stats (core0/core1 busy%).
 *
 * Strategy:
 * - FreeRTOS maintains a run-time counter per task when configGENERATE_RUN_TIME_STATS==1.
 * - Each core has an idle task. Its ulRunTimeCounter is the time that core spent idle.
 * - Over a wall-time window Δt, busy% = 100 * (1 - Δidle / Δt).
 *
 * We intentionally keep this module tiny and dependency-light.
 */
#include "cpu_cores_stats.h"

#include "FreeRTOS.h"
#include "task.h"

int cpu_cores_get_idle_runtime_us(uint32_t out_idle_us[2])
{
    if (out_idle_us == NULL) {
        return -1;
    }

#if (configGENERATE_RUN_TIME_STATS != 1)
    (void)out_idle_us;
    return -2;
#else
    /* Requires INCLUDE_xTaskGetIdleTaskHandle==1 in FreeRTOSConfig.h */
#if (INCLUDE_xTaskGetIdleTaskHandle != 1)
    (void)out_idle_us;
    return -3;
#else
    out_idle_us[0] = 0;
    out_idle_us[1] = 0;

    /* Core 0 always exists. */
    TaskHandle_t idle0 =
#if (configNUMBER_OF_CORES > 1)
        xTaskGetIdleTaskHandleForCore(0);
#else
        xTaskGetIdleTaskHandle();
#endif

    TaskStatus_t ts0;
    vTaskGetInfo(idle0, &ts0, pdTRUE, eInvalid);
    out_idle_us[0] = (uint32_t)ts0.ulRunTimeCounter;

#if (configNUMBER_OF_CORES > 1)
    TaskHandle_t idle1 = xTaskGetIdleTaskHandleForCore(1);
    TaskStatus_t ts1;
    vTaskGetInfo(idle1, &ts1, pdTRUE, eInvalid);
    out_idle_us[1] = (uint32_t)ts1.ulRunTimeCounter;
#endif

    return 0;
#endif /* INCLUDE_xTaskGetIdleTaskHandle */
#endif /* configGENERATE_RUN_TIME_STATS */
}

