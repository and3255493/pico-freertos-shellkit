#include "out_shell.h"

#include "console_port.h"
#include "shell.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void out_shell_write(const void *buf, size_t len)
{
    if (buf == NULL || len == 0) {
        return;
    }
    Shell *sh = shellGetCurrent();
    if (sh != NULL && sh->write != NULL) {
        (void)sh->write((char *)buf, (unsigned short)len);
        return;
    }
    console_port_write(CONSOLE_PORT_USB_CDC, CONSOLE_PRIO_DEFAULT, (const uint8_t *)buf, len);
}

void out_shell_printf(const char *fmt, ...)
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
        out_shell_write(s, strlen(s));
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
    out_shell_write(tmp, to_write);
}

