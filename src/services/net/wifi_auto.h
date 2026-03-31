#ifndef WIFI_AUTO_H
#define WIFI_AUTO_H

#include "pico.h"

#ifdef CYW43_WL_GPIO_LED_PIN

/** 在 wifi_worker_init 之后调用；任务内会等待 littlefs bootstrap（由 cyw43_bringup_task 拉起） */
void app_wifi_auto_start(void);

#endif

#endif
