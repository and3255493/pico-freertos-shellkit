/**
 * 物理控制台端口封装：多实例（handle）、每口互斥、写优先级语义（配合 FreeRTOS mutex 优先级继承）。
 * Modbus/SLIP 等二进制帧通道独立驱动，不经过本模块。
 */
#ifndef CONSOLE_PORT_H
#define CONSOLE_PORT_H

#include <stddef.h>
#include <stdint.h>

/** 物理口序号，与板级资源一一对应（禁止魔法数字） */
#define CONSOLE_PORT_USB_CDC 0u
/* 第二路物理口：增大 CONSOLE_PORT_COUNT，并在此增加宏（如 CONSOLE_PORT_UART_AUX 1u），由板级 console_port_set_backend 绑定 */

#ifndef CONSOLE_PORT_COUNT
#define CONSOLE_PORT_COUNT 1u
#endif

typedef uint32_t console_port_id_t;

/** 数值越大优先级越高；Shell 默认最高 */
typedef enum {
    CONSOLE_PRIO_DIAG = 0,
    CONSOLE_PRIO_DEFAULT = 1,
    CONSOLE_PRIO_SHELL = 2,
} console_port_prio_t;

typedef void (*console_port_write_fn)(const uint8_t *buf, size_t len);

void console_port_init(void);

/**
 * 向指定物理口写字节流；同一 port_id 下互斥。
 * @param prio 语义优先级（默认 Shell 最高）；当前实现依赖 FreeRTOS mutex 的优先级继承，避免低优任务长时间持锁饿死高优任务。
 */
void console_port_write(console_port_id_t port_id, console_port_prio_t prio, const uint8_t *buf, size_t len);

/** 注册某口的底层写字节实现（未设置时使用 stdio putchar_raw）。多硬件扩展时由板级/BSP 调用。 */
void console_port_set_backend(console_port_id_t port_id, console_port_write_fn fn);

#endif
