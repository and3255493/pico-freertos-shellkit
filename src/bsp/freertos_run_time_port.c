/**
 * FreeRTOS RUN_TIME_STATS：在独立翻译单元读硬件微秒计数，避免在 FreeRTOSConfig.h 里包含 hardware/timer.h。
 */
#include "hardware/timer.h"

uint32_t app_freertos_run_time_counter_get(void)
{
    return time_us_32();
}
