#include "diag_sink.h"

#include "diag.h"
#include "diag_policy.h"
#include "diag_ring.h"

#include "console_port.h"
#include "out_log.h"

#include "wifi_system_config.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stddef.h>

#ifndef DIAG_SINK_TASK_STACK_WORDS
#define DIAG_SINK_TASK_STACK_WORDS 1024u
#endif
#ifndef DIAG_SINK_TASK_PRIO
#define DIAG_SINK_TASK_PRIO (tskIDLE_PRIORITY + 2)
#endif

static int sev_allowed(diag_severity_t msg, uint8_t cfg_max)
{
    /* ERROR=0 … DEBUG=3；仅输出 msg_sev <= cfg_max 的消息 */
    return (int)msg <= (int)cfg_max;
}

static void diag_sink_task(void *param)
{
    (void)param;
    for (;;) {
        diag_ring_msg_t msg;
        if (diag_ring_pop_blocking(&msg) != 0) {
            continue;
        }
        wifi_sys_config_t cfg;
        wifi_sys_config_get(&cfg);
        if (!cfg.diag_enable) {
            continue;
        }
        if (!diag_policy_console_allowed()) {
            continue;
        }
        if (!sev_allowed(msg.sev, cfg.diag_max_severity)) {
            continue;
        }
        out_log_write(msg.data, msg.len);
    }
}

void diag_session_on_login_success(void)
{
    diag_ring_clear();
}

void diag_sink_task_start(void)
{
    diag_ring_init();
    (void)xTaskCreate(diag_sink_task, "diag_sink", DIAG_SINK_TASK_STACK_WORDS, NULL, DIAG_SINK_TASK_PRIO, NULL);
}
