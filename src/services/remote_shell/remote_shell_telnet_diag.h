#ifndef REMOTE_SHELL_TELNET_DIAG_H
#define REMOTE_SHELL_TELNET_DIAG_H

#include <stddef.h>
#include <stdint.h>

// Diagnostic routing policy C:
// - only route diag to telnet when a telnet session exists AND it has logged in.
int remote_shell_telnet_diag_allowed(void);

// Best-effort send. Returns bytes sent (may be 0).
size_t remote_shell_telnet_diag_write(const uint8_t *buf, size_t len);

// On-demand status dump for CLI `telnet_status`.
void remote_shell_telnet_debug_dump(void);

#endif

