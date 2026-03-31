#include "console_port.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "pico/stdio.h"

#include <stddef.h>

typedef struct {
    SemaphoreHandle_t mtx;
    console_port_write_fn write;
} console_port_inst_t;

static console_port_inst_t s_ports[CONSOLE_PORT_COUNT];

static void default_stdio_write(const uint8_t *buf, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        putchar_raw(buf[i]);
    }
}

void console_port_init(void)
{
    for (uint32_t i = 0; i < CONSOLE_PORT_COUNT; i++) {
        if (s_ports[i].mtx == NULL) {
            s_ports[i].mtx = xSemaphoreCreateMutex();
        }
        if (s_ports[i].write == NULL) {
            s_ports[i].write = default_stdio_write;
        }
    }
}

void console_port_set_backend(console_port_id_t port_id, console_port_write_fn fn)
{
    if (port_id >= CONSOLE_PORT_COUNT) {
        return;
    }
    if (s_ports[port_id].mtx == NULL) {
        s_ports[port_id].mtx = xSemaphoreCreateMutex();
    }
    s_ports[port_id].write = (fn != NULL) ? fn : default_stdio_write;
}

void console_port_write(console_port_id_t port_id, console_port_prio_t prio, const uint8_t *buf, size_t len)
{
    (void)prio;
    if (buf == NULL || len == 0 || port_id >= CONSOLE_PORT_COUNT) {
        return;
    }
    if (s_ports[port_id].mtx == NULL) {
        console_port_init();
    }
    console_port_write_fn wr = s_ports[port_id].write;
    if (wr == NULL) {
        wr = default_stdio_write;
    }
    (void)xSemaphoreTake(s_ports[port_id].mtx, portMAX_DELAY);
    wr(buf, len);
    (void)xSemaphoreGive(s_ports[port_id].mtx);
}
