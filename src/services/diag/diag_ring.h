#ifndef DIAG_RING_H
#define DIAG_RING_H

#include "diag.h"

#include <stddef.h>
#include <stdint.h>

#define DIAG_RING_CAPACITY 1024u
#define DIAG_SLOT_COUNT 4u
#define DIAG_SLOT_DATA 252u

void diag_ring_init(void);
int diag_ring_push(diag_severity_t sev, diag_mod_t mod, const char *data, size_t len);
void diag_ring_clear(void);
uint32_t diag_ring_dropped(void);

typedef struct {
    diag_severity_t sev;
    diag_mod_t mod;
    uint16_t len;
    char data[DIAG_SLOT_DATA];
} diag_ring_msg_t;

/** 阻塞直到有一条消息；返回 0 成功填充 out */
int diag_ring_pop_blocking(diag_ring_msg_t *out);

#endif
