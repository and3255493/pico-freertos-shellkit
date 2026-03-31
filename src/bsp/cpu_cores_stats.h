/**
 * CPU per-core busy% helpers (FreeRTOS SMP).
 *
 * Uses FreeRTOS run-time stats (idle task run-time counters) to estimate per-core
 * idle time over a wall-time window. This has very low overhead because counters
 * are maintained by the kernel.
 */
#ifndef CPU_CORES_STATS_H
#define CPU_CORES_STATS_H

#include <stdint.h>

/**
 * \brief Get per-core idle run-time counters (microseconds).
 *
 * \param out_idle_us  array size >= 2; filled with idle run-time counters for core0/core1.
 * \return 0 on success; negative on unsupported configuration.
 */
int cpu_cores_get_idle_runtime_us(uint32_t out_idle_us[2]);

#endif

