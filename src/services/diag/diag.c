#include "diag.h"

#include "diag_ring.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void diag_log_va(diag_severity_t sev, diag_mod_t mod, const char *fmt, va_list ap)
{
    char buf[DIAG_SLOT_DATA];
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    if (n <= 0) {
        return;
    }
    size_t len = (size_t)n;
    if (len >= sizeof(buf)) {
        len = sizeof(buf) - 1u;
    }
    (void)diag_ring_push(sev, mod, buf, len);
}

void diag_log(diag_severity_t sev, diag_mod_t mod, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    diag_log_va(sev, mod, fmt, ap);
    va_end(ap);
}
