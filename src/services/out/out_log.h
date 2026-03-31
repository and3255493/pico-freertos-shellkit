// Background log / diagnostic output router.
#ifndef OUT_LOG_H
#define OUT_LOG_H

#include <stddef.h>

// Write bytes according to policy C:
// - If a telnet session exists AND logged in: route to telnet only.
// - Otherwise: route to USB console only.
void out_log_write(const void *buf, size_t len);

// printf-style logging routed by policy C.
void out_log_printf(const char *fmt, ...);

#endif

