#include "FreeRTOS.h"
#include "task.h"

#if (configSUPPORT_STATIC_ALLOCATION == 1)

// Provide static memory for the Idle and Timer service tasks.
// Required when configSUPPORT_STATIC_ALLOCATION is enabled.

// Idle task
static StaticTask_t s_idle_tcb;
static StackType_t s_idle_stack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer,
                                  StackType_t **ppxIdleTaskStackBuffer,
                                  configSTACK_DEPTH_TYPE *puxIdleTaskStackSize)
{
    *ppxIdleTaskTCBBuffer = &s_idle_tcb;
    *ppxIdleTaskStackBuffer = s_idle_stack;
    *puxIdleTaskStackSize = (configSTACK_DEPTH_TYPE)configMINIMAL_STACK_SIZE;
}

// Passive idle task(s) for SMP
static StaticTask_t s_passive_idle_tcb[configNUMBER_OF_CORES > 1 ? (configNUMBER_OF_CORES - 1) : 1];
static StackType_t s_passive_idle_stack[configNUMBER_OF_CORES > 1 ? (configNUMBER_OF_CORES - 1) : 1][configMINIMAL_STACK_SIZE];

void vApplicationGetPassiveIdleTaskMemory(StaticTask_t **ppxIdleTaskTCBBuffer,
                                         StackType_t **ppxIdleTaskStackBuffer,
                                         configSTACK_DEPTH_TYPE *puxIdleTaskStackSize,
                                         BaseType_t xCoreID)
{
    // xCoreID is 0..(n-2) for passive idles.
    if (xCoreID < 0) {
        xCoreID = 0;
    }
    if (xCoreID >= (BaseType_t)(configNUMBER_OF_CORES - 1)) {
        xCoreID = (BaseType_t)(configNUMBER_OF_CORES - 2);
    }
    *ppxIdleTaskTCBBuffer = &s_passive_idle_tcb[xCoreID];
    *ppxIdleTaskStackBuffer = s_passive_idle_stack[xCoreID];
    *puxIdleTaskStackSize = (configSTACK_DEPTH_TYPE)configMINIMAL_STACK_SIZE;
}

// Timer service task
static StaticTask_t s_timer_tcb;
static StackType_t s_timer_stack[configTIMER_TASK_STACK_DEPTH];

void vApplicationGetTimerTaskMemory(StaticTask_t **ppxTimerTaskTCBBuffer,
                                   StackType_t **ppxTimerTaskStackBuffer,
                                   configSTACK_DEPTH_TYPE *puxTimerTaskStackSize)
{
    *ppxTimerTaskTCBBuffer = &s_timer_tcb;
    *ppxTimerTaskStackBuffer = s_timer_stack;
    *puxTimerTaskStackSize = (configSTACK_DEPTH_TYPE)configTIMER_TASK_STACK_DEPTH;
}

#endif

