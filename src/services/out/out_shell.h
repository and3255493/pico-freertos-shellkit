// Shell command output router: default to current shell session.
#ifndef OUT_SHELL_H
#define OUT_SHELL_H

#include <stddef.h>

// Write bytes to current shell session if available; otherwise fallback to USB console.
void out_shell_write(const void *buf, size_t len);

// printf-style output routed to current shell session (or fallback).
void out_shell_printf(const char *fmt, ...);

#endif

