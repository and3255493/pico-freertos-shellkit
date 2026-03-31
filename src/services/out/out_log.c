#include "out_log.h"

#include "console_port.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if defined(CYW43_LWIP)
#include "remote_shell_telnet_diag.h"
#endif

void out_log_write(const void *buf, size_t len)
{
    if (buf == NULL || len == 0) {
        return;
    }

#if defined(CYW43_LWIP)
    if (remote_shell_telnet_diag_allowed()) {
        (void)remote_shell_telnet_diag_write((const uint8_t *)buf, len);
        return;
    }
#endif

    console_port_write(CONSOLE_PORT_USB_CDC, CONSOLE_PRIO_DIAG, (const uint8_t *)buf, len);
}

void out_log_printf(const char *fmt, ...)
{
    if (fmt == NULL) {
        return;
    }

    va_list ap;
    va_start(ap, fmt);

    // Fast-path for large buffers: avoid truncation when caller uses "%s".
    if (strcmp(fmt, "%s") == 0) {
        const char *s = va_arg(ap, const char *);
        if (s == NULL) {
            s = "(null)";
        }
        out_log_write(s, strlen(s));
        va_end(ap);
        return;
    }

    char tmp[256];
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);

    if (n <= 0) {
        return;
    }
    size_t to_write = (size_t)n;
    if (to_write >= sizeof(tmp)) {
        to_write = sizeof(tmp) - 1u;
    }
    out_log_write(tmp, to_write);
}

