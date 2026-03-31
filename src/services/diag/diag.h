/**
 * 统一诊断输出（环形缓冲 + 异步消费者；策略见 diag_policy / wifi_sys.cfg）
 */
#ifndef DIAG_H
#define DIAG_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    DIAG_SEV_ERROR = 0,
    DIAG_SEV_WARN = 1,
    DIAG_SEV_INFO = 2,
    DIAG_SEV_DEBUG = 3,
} diag_severity_t;

typedef enum {
    DIAG_MOD_GENERIC = 0,
    DIAG_MOD_WIFI_AUTO = 1,
    DIAG_MOD_COUNT
} diag_mod_t;

void diag_log(diag_severity_t sev, diag_mod_t mod, const char *fmt, ...);
void diag_log_va(diag_severity_t sev, diag_mod_t mod, const char *fmt, va_list ap);

#endif
