#include "remote_shell.h"

#include "cli_letter_shell.h"
#include "remote_shell_shell_adapter.h"
#include "shell_auth.h"
#include "wifi_system_config.h"
#include "app_lfs.h"
#include "remote_shell_telnet_diag.h"
#include "out_shell.h"

#include "FreeRTOS.h"
#include "task.h"
#include "portable.h"

#if defined(CYW43_LWIP)
#include "pico/cyw43_arch.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "lwip/errno.h"
#endif

#include <stdio.h>
#include <string.h>

#ifndef TELNET_SERVER_STACK_WORDS
#define TELNET_SERVER_STACK_WORDS 2048u
#endif
#ifndef TELNET_SERVER_PRIO
#define TELNET_SERVER_PRIO (tskIDLE_PRIORITY + 2U)
#endif

// Session task stack: keep smaller than telnetd, avoid xTaskCreate failures on low heap.
#ifndef TELNET_SESSION_STACK_WORDS
#define TELNET_SESSION_STACK_WORDS 2048u
#endif

static bool net_ready(void)
{
#if defined(CYW43_LWIP)
    bool ready = false;
    cyw43_arch_lwip_begin();
    struct netif *n = netif_list;
    while (n) {
        if (netif_is_up(n) && netif_is_link_up(n)) {
            const ip4_addr_t *ip = netif_ip4_addr(n);
            if (ip != NULL && ip4_addr_get_u32(ip) != 0) {
                ready = true;
                break;
            }
        }
        n = n->next;
    }
    cyw43_arch_lwip_end();
    return ready;
#else
    return false;
#endif
}

typedef struct telnet_session_ctx {
    int sock;
} telnet_session_ctx_t;

static volatile TaskHandle_t s_session_task;
static volatile int s_session_sock_pending = -1;
static volatile int s_active_sock = -1;
static volatile int s_active_logged_in;
static volatile int s_active_is_root;
static volatile int s_kick_active;
static volatile uint32_t s_active_last_io_tick;
static TaskHandle_t s_telnetd_task;
static volatile uint32_t s_telnetd_create_failures;
static volatile uint32_t s_telnetd_last_heap_free;
static volatile uint32_t s_telnetd_last_heap_min;
static volatile uint32_t s_telnetd_create_attempts;

void remote_shell_telnet_debug_dump(void)
{
    wifi_sys_config_t cfg;
    wifi_sys_config_get(&cfg);
    out_shell_printf("telnet_status\r\n");
    out_shell_printf("  CYW43_LWIP=%d\r\n",
#if defined(CYW43_LWIP)
           1
#else
           0
#endif
    );
    out_shell_printf("  cfg.enable=%u cfg.port=%u idle_timeout_sec=%lu takeover_window_sec=%lu\r\n",
                     cfg.telnet_enable ? 1u : 0u,
                     (unsigned)cfg.telnet_port,
                     (unsigned long)cfg.telnet_idle_timeout_sec,
                     (unsigned long)cfg.telnet_takeover_window_sec);
    out_shell_printf("  telnetd.task=%p\r\n", (void *)s_telnetd_task);
    out_shell_printf("  telnetd.stack_words=%u attempts=%lu failures=%lu heap_free=%lu heap_min=%lu\r\n",
                     (unsigned)TELNET_SERVER_STACK_WORDS,
                     (unsigned long)s_telnetd_create_attempts,
                     (unsigned long)s_telnetd_create_failures,
                     (unsigned long)s_telnetd_last_heap_free,
                     (unsigned long)s_telnetd_last_heap_min);
    out_shell_printf("  session_task=%p active_sock=%d logged_in=%d active_root=%d\r\n",
                     (void *)s_session_task, (int)s_active_sock, (int)s_active_logged_in, (int)s_active_is_root);
    out_shell_printf("  net_ready=%u\r\n", net_ready() ? 1u : 0u);
}

int remote_shell_telnet_diag_allowed(void)
{
#if defined(CYW43_LWIP)
    return (s_active_sock >= 0 && s_active_logged_in) ? 1 : 0;
#else
    return 0;
#endif
}

size_t remote_shell_telnet_diag_write(const uint8_t *buf, size_t len)
{
#if defined(CYW43_LWIP)
    if (buf == NULL || len == 0) {
        return 0;
    }
    if (!remote_shell_telnet_diag_allowed()) {
        return 0;
    }
    int sock = (int)s_active_sock;
    if (sock < 0) {
        return 0;
    }
    // Best-effort, do not block long.
    int n = (int)send(sock, buf, (int)len, 0);
    if (n > 0) {
        s_active_last_io_tick = (uint32_t)xTaskGetTickCount();
        return (size_t)n;
    }
    return 0;
#else
    (void)buf;
    (void)len;
    return 0;
#endif
}

static void telnet_session_task(void *param)
{
    (void)param;
    // Single persistent session worker (static task) to avoid heap usage.
    for (;;) {
        // Wait until telnetd assigns a socket.
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        int sock = (int)s_session_sock_pending;
        s_session_sock_pending = -1;
        if (sock < 0) {
            continue;
        }

        remote_shell_io_t io = {.sock = sock, .last_io_tick = (uint32_t)xTaskGetTickCount()};
        remote_shell_io_bind(&io);
        s_active_sock = sock;
        s_active_logged_in = 0;
        s_active_is_root = 0;
        s_kick_active = 0;
        s_active_last_io_tick = io.last_io_tick;

        Shell *local = cli_letter_shell_instance();
        if (local) {
            local->status.isActive = 0;
        }

        Shell tel_shell;
        char tel_buf[512];
        memset(&tel_shell, 0, sizeof(tel_shell));
        shellInit(&tel_shell, tel_buf, sizeof(tel_buf));
        tel_shell.read = remote_shell_sock_read;
        tel_shell.write = remote_shell_sock_write;
        tel_shell.status.isActive = 1;

        app_lfs_wait_bootstrap_done();
        (void)shell_auth_sync_from_fs(&tel_shell);
        shellReprompt(&tel_shell);
        wifi_sys_config_t cfg;
        wifi_sys_config_get(&cfg);

        for (;;) {
            if (s_kick_active) {
                break;
            }
            uint32_t now = (uint32_t)xTaskGetTickCount();
            // Also consider output activity from other tasks (e.g. diag sink).
            if (s_active_last_io_tick > io.last_io_tick) {
                io.last_io_tick = s_active_last_io_tick;
            }
            if (cfg.telnet_idle_timeout_sec > 0) {
                uint32_t idle_ticks = pdMS_TO_TICKS((uint32_t)cfg.telnet_idle_timeout_sec * 1000u);
                if ((now - io.last_io_tick) > idle_ticks) {
                    const char *msg = "\r\nIDLE: timeout\r\n";
                    (void)send(sock, msg, (int)strlen(msg), 0);
                    break;
                }
            }

            char data;
            short r = remote_shell_sock_read(&data, 1);
            if (r == 1) {
                shellHandler(&tel_shell, data);
                if (tel_shell.status.isChecked && tel_shell.info.user && tel_shell.info.user->data.user.name) {
                    s_active_logged_in = 1;
                    s_active_is_root = (strcmp(tel_shell.info.user->data.user.name, "root") == 0) ? 1 : 0;
                } else {
                    s_active_logged_in = 0;
                    s_active_is_root = 0;
                }
                s_active_last_io_tick = io.last_io_tick;
            } else if (r < 0) {
                break;
            }
            // Refresh config occasionally (allow runtime tuning).
            static uint32_t last_cfg = 0;
            if ((now - last_cfg) > pdMS_TO_TICKS(1000)) {
                wifi_sys_config_get(&cfg);
                last_cfg = now;
            }
        }

        shellRemove(&tel_shell);
        if (local) {
            local->status.isActive = 1;
        }
        closesocket(sock);
        s_active_sock = -1;
        s_active_logged_in = 0;
        s_active_is_root = 0;
    }
}

static void telnet_server_task(void *param)
{
    (void)param;
#if !defined(CYW43_LWIP)
    vTaskDelete(NULL);
    return;
#else
    int listen_fd = -1;
    uint16_t bound_port = 0;

    for (;;) {
        wifi_sys_config_t cfg;
        wifi_sys_config_get(&cfg);

        if (!cfg.telnet_enable || !net_ready()) {
            if (listen_fd >= 0) {
                closesocket(listen_fd);
                listen_fd = -1;
                bound_port = 0;
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        if (listen_fd < 0 || bound_port != cfg.telnet_port) {
            if (listen_fd >= 0) {
                closesocket(listen_fd);
                listen_fd = -1;
            }
            listen_fd = socket(AF_INET, SOCK_STREAM, 0);
            if (listen_fd < 0) {
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            int opt = 1;
            (void)setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

            struct sockaddr_in addr;
            memset(&addr, 0, sizeof(addr));
            addr.sin_family = AF_INET;
            addr.sin_port = PP_HTONS(cfg.telnet_port);
            addr.sin_addr.s_addr = PP_HTONL(INADDR_ANY);
            if (bind(listen_fd, (const struct sockaddr *)&addr, sizeof(addr)) != 0) {
                closesocket(listen_fd);
                listen_fd = -1;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            if (listen(listen_fd, 1) != 0) {
                closesocket(listen_fd);
                listen_fd = -1;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            bound_port = cfg.telnet_port;
        }

        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 250 * 1000;
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(listen_fd, &rfds);
        int s = select(listen_fd + 1, &rfds, NULL, NULL, &tv);
        if (s <= 0) {
            continue;
        }
        if (!FD_ISSET(listen_fd, &rfds)) {
            continue;
        }

        int cfd = accept(listen_fd, NULL, NULL);
        if (cfd < 0) {
            continue;
        }

        if (s_active_sock >= 0) {
            wifi_sys_config_t cfg2;
            wifi_sys_config_get(&cfg2);
            const char *busy = "BUSY: root takeover allowed. Login as root within 10s.\r\n";
            (void)send(cfd, busy, (int)strlen(busy), 0);

            // Takeover window: read username/password lines and verify root.
            // Keep it simple: line mode, no echo suppression except we do not echo password.
            const uint32_t deadline = (uint32_t)xTaskGetTickCount() + pdMS_TO_TICKS((uint32_t)cfg2.telnet_takeover_window_sec * 1000u);
            char uname[32] = {0};
            char pw[64] = {0};

            (void)send(cfd, "login: ", 7, 0);
            int ulen = 0;
            while ((uint32_t)xTaskGetTickCount() < deadline && ulen < (int)sizeof(uname) - 1) {
                char ch;
                int n = (int)recv(cfd, &ch, 1, 0);
                if (n <= 0) {
                    break;
                }
                if (ch == '\r' || ch == '\n') {
                    break;
                }
                uname[ulen++] = ch;
            }
            uname[ulen] = '\0';

            (void)send(cfd, "\r\nPassword: ", 12, 0);
            int plen = 0;
            while ((uint32_t)xTaskGetTickCount() < deadline && plen < (int)sizeof(pw) - 1) {
                char ch;
                int n = (int)recv(cfd, &ch, 1, 0);
                if (n <= 0) {
                    break;
                }
                if (ch == '\r' || ch == '\n') {
                    break;
                }
                pw[plen++] = ch;
            }
            pw[plen] = '\0';

            int ok = 0;
            if (strcmp(uname, "root") == 0) {
                if (!shell_auth_user_requires_password("root")) {
                    ok = 1;
                } else if (shell_auth_verify_password_line("root", pw)) {
                    ok = 1;
                }
            }

            if (!ok) {
                (void)send(cfd, "\r\nDENIED\r\n", 10, 0);
                closesocket(cfd);
                continue;
            }

            if (s_active_is_root) {
                (void)send(cfd, "\r\nDENIED: active session is root\r\n", 33, 0);
                closesocket(cfd);
                continue;
            }

            // Kick old session.
            int old = (int)s_active_sock;
            if (old >= 0) {
                const char *disc = "\r\nDISCONNECTED: taken over by root.\r\n";
                (void)send(old, disc, (int)strlen(disc), 0);
            }
            s_kick_active = 1;

            (void)send(cfd, "\r\nTAKEOVER: previous session disconnected.\r\n", 44, 0);

            // Wait for session worker to close old socket (best-effort).
            uint32_t t0 = (uint32_t)xTaskGetTickCount();
            while (s_active_sock >= 0 && (uint32_t)(xTaskGetTickCount() - t0) < pdMS_TO_TICKS(500)) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }

            // Fall through to create a new session task below: reuse cfd.
        }

        // Hand over to persistent session worker.
        s_session_sock_pending = cfd;
        xTaskNotifyGive((TaskHandle_t)s_session_task);
    }
#endif
}

void remote_shell_start(void)
{
#if defined(CYW43_LWIP)
    if (s_telnetd_task != NULL) {
        return;
    }
    s_telnetd_create_attempts++;

    // Create persistent session worker first (static, no heap).
    static StaticTask_t s_sess_tcb;
    static StackType_t s_sess_stack[TELNET_SESSION_STACK_WORDS];
    s_session_task = xTaskCreateStatic(telnet_session_task, "telnet_sess", TELNET_SESSION_STACK_WORDS, NULL, TELNET_SERVER_PRIO,
                                       s_sess_stack, &s_sess_tcb);

    // Create telnetd as static task (no heap).
    static StaticTask_t s_telnetd_tcb;
    static StackType_t s_telnetd_stack[TELNET_SERVER_STACK_WORDS];
    TaskHandle_t h = xTaskCreateStatic(telnet_server_task, "telnetd", TELNET_SERVER_STACK_WORDS, NULL, TELNET_SERVER_PRIO,
                                       s_telnetd_stack, &s_telnetd_tcb);
    if (h == NULL) {
        s_telnetd_create_failures++;
        s_telnetd_last_heap_free = (uint32_t)xPortGetFreeHeapSize();
        s_telnetd_last_heap_min = (uint32_t)xPortGetMinimumEverFreeHeapSize();
        return;
    }
    s_telnetd_task = h;
#endif
}

