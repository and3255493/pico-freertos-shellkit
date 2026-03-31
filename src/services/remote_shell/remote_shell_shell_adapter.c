#include "remote_shell_shell_adapter.h"

#include "FreeRTOS.h"
#include "task.h"

#if defined(CYW43_LWIP)
#include "lwip/sockets.h"
#include "lwip/errno.h"
#endif

#include <string.h>

static remote_shell_io_t *s_task_io;
static volatile int s_prev_was_cr;

// Minimal telnet option negotiation handling.
// Many telnet clients (e.g. MobaXterm) send IAC negotiations immediately after connect.
// If server doesn't respond, client may show a blank screen / no echo.
#define TEL_IAC  255u
#define TEL_DONT 254u
#define TEL_DO   253u
#define TEL_WONT 252u
#define TEL_WILL 251u
#define TEL_SB   250u
#define TEL_SE   240u

// Common telnet options
#define TEL_OPT_ECHO 1u
#define TEL_OPT_SGA  3u
#define TEL_OPT_TTYPE 24u
#define TEL_OPT_NAWS 31u
#define TEL_OPT_TSPEED 32u
#define TEL_OPT_ENVIRON 36u
#define TEL_OPT_NEW_ENVIRON 39u

static void telnet_reply_refuse(int sock, uint8_t cmd, uint8_t opt)
{
    // Minimal, practical negotiation:
    // - Accept/enable server echo + suppress-go-ahead to avoid client local-echo "^M"
    // - Accept common client capabilities (NAWS/TTYPE/TSPEED/ENVIRON) but ignore data
    uint8_t resp = 0;

    if (cmd == TEL_DO) {
        // Peer asks us to enable an option (we WILL or WONT).
        if (opt == TEL_OPT_ECHO || opt == TEL_OPT_SGA) {
            resp = TEL_WILL;
        } else {
            resp = TEL_WONT;
        }
    } else if (cmd == TEL_DONT) {
        // Peer asks us to disable an option (ack with WONT).
        resp = TEL_WONT;
    } else if (cmd == TEL_WILL) {
        // Peer will enable an option (we DO or DONT).
        if (opt == TEL_OPT_SGA || opt == TEL_OPT_NAWS || opt == TEL_OPT_TTYPE || opt == TEL_OPT_TSPEED ||
            opt == TEL_OPT_ENVIRON || opt == TEL_OPT_NEW_ENVIRON) {
            resp = TEL_DO;
        } else {
            resp = TEL_DONT;
        }
    } else if (cmd == TEL_WONT) {
        // Peer won't enable an option (ack with DONT).
        resp = TEL_DONT;
    } else {
        return;
    }

    uint8_t b[3] = {TEL_IAC, resp, opt};
    (void)send(sock, b, (int)sizeof(b), 0);
}

void remote_shell_io_bind(remote_shell_io_t *io)
{
    s_task_io = io;
}

remote_shell_io_t *remote_shell_io_current(void)
{
    return s_task_io;
}

short remote_shell_sock_write(char *data, unsigned short len)
{
    remote_shell_io_t *io = s_task_io;
    if (io == NULL || io->sock < 0 || len == 0) {
        return 0;
    }
#if defined(CYW43_LWIP)
    int sent = 0;
    while (sent < (int)len) {
        int n = (int)send(io->sock, data + sent, (int)len - sent, 0);
        if (n <= 0) {
            return (short)sent;
        }
        sent += n;
        io->last_io_tick = (uint32_t)xTaskGetTickCount();
    }
    return (short)sent;
#else
    (void)data;
    return 0;
#endif
}

short remote_shell_sock_read(char *data, unsigned short len)
{
    remote_shell_io_t *io = s_task_io;
    if (io == NULL || io->sock < 0 || len == 0) {
        return 0;
    }
#if defined(CYW43_LWIP)
    // Block until at least 1 byte is available.
    for (;;) {
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200 * 1000;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(io->sock, &rfds);
        int s = select(io->sock + 1, &rfds, NULL, NULL, &tv);
        if (s > 0 && FD_ISSET(io->sock, &rfds)) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    // Read a single byte and filter telnet IAC sequences.
    for (;;) {
        uint8_t ch = 0;
        int n = (int)recv(io->sock, &ch, 1, 0);
        if (n <= 0) {
            // n==0 => peer closed
            return -1;
        }
        io->last_io_tick = (uint32_t)xTaskGetTickCount();

        // Normalize CRLF:
        // - If we previously returned '\n' for a CR, then drop a following LF.
        if (ch == '\n' && s_prev_was_cr) {
            s_prev_was_cr = 0;
            continue;
        }

        if (ch != TEL_IAC) {
            if (ch == '\r') {
                // Convert CR to LF, and remember to drop a subsequent LF.
                s_prev_was_cr = 1;
                data[0] = '\n';
                return 1;
            }
            s_prev_was_cr = 0;
            data[0] = (char)ch;
            return 1;
        }

        // IAC: need at least command byte.
        uint8_t cmd = 0;
        n = (int)recv(io->sock, &cmd, 1, 0);
        if (n <= 0) {
            return -1;
        }
        io->last_io_tick = (uint32_t)xTaskGetTickCount();

        if (cmd == TEL_IAC) {
            // Escaped 0xFF data byte.
            s_prev_was_cr = 0;
            data[0] = (char)TEL_IAC;
            return 1;
        }

        if (cmd == TEL_SB) {
            // Subnegotiation: read until IAC SE.
            uint8_t prev = 0;
            for (;;) {
                uint8_t b = 0;
                n = (int)recv(io->sock, &b, 1, 0);
                if (n <= 0) {
                    return -1;
                }
                io->last_io_tick = (uint32_t)xTaskGetTickCount();
                if (prev == TEL_IAC && b == TEL_SE) {
                    break;
                }
                prev = b;
            }
            continue;
        }

        // Negotiation commands have an option byte.
        if (cmd == TEL_DO || cmd == TEL_DONT || cmd == TEL_WILL || cmd == TEL_WONT) {
            uint8_t opt = 0;
            n = (int)recv(io->sock, &opt, 1, 0);
            if (n <= 0) {
                return -1;
            }
            io->last_io_tick = (uint32_t)xTaskGetTickCount();
            telnet_reply_refuse(io->sock, cmd, opt);
            continue;
        }

        // Other telnet commands: ignore.
        continue;
    }
#else
    (void)data;
    return 0;
#endif
}

