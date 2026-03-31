/**
 * lwIP 配置（FreeRTOS + pico_cyw43_arch_lwip_sys_freertos 需 NO_SYS=0）
 * 参考 pico-examples: pico_w/wifi/freertos/iperf/lwipopts.h
 */
#ifndef _LWIPOPTS_H
#define _LWIPOPTS_H

#define NO_SYS 0

#include "lwipopts_examples_common.h"

// Enable netconn/socket APIs for remote shell (telnet) and other services.
// lwipopts_examples_common.h disables them by default.
#undef LWIP_NETCONN
#define LWIP_NETCONN 1
#undef LWIP_SOCKET
#define LWIP_SOCKET 1
#undef LWIP_COMPAT_SOCKETS
#define LWIP_COMPAT_SOCKETS 1

#if !NO_SYS
#define TCPIP_THREAD_STACKSIZE 1024
#define DEFAULT_THREAD_STACKSIZE 1024
#define DEFAULT_RAW_RECVMBOX_SIZE 8
#define DEFAULT_TCP_RECVMBOX_SIZE 8
#define DEFAULT_UDP_RECVMBOX_SIZE 8
#define DEFAULT_ACCEPTMBOX_SIZE 8
#define TCPIP_MBOX_SIZE 8
#define LWIP_TIMEVAL_PRIVATE 0
#define LWIP_TCPIP_CORE_LOCKING_INPUT 1
#define LWIP_SO_RCVTIMEO 1
#endif

#endif /* _LWIPOPTS_H */
