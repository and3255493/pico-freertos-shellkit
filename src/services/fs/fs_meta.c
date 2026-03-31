#include "fs_meta.h"

#include "flash_layout.h"

#include "hardware/flash.h"
#include "pico.h"
#include "pico/error.h"
#include "pico/flash.h"

#include <string.h>

static const uint8_t k_magic[8] = { 'P', '2', 'W', 'L', 'F', 'S', 0, 1 };
static const uint32_t k_version = 1u;

typedef struct {
    uint32_t addr;
    size_t size;
} meta_erase_arg_t;

typedef struct {
    uint32_t addr;
    const uint8_t *data;
    size_t count;
} meta_prog_arg_t;

static void __not_in_flash_func(meta_flash_erase_cb)(void *param)
{
    meta_erase_arg_t *a = (meta_erase_arg_t *)param;
    flash_range_erase(a->addr, a->size);
}

static void __not_in_flash_func(meta_flash_prog_cb)(void *param)
{
    meta_prog_arg_t *a = (meta_prog_arg_t *)param;
    flash_range_program(a->addr, a->data, a->count);
}

static uint32_t crc32_ieee(const void *data, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < n; i++) {
        crc ^= (uint32_t)p[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static int meta_flash_erase_safe(uint32_t addr, size_t size)
{
    meta_erase_arg_t arg = { .addr = addr, .size = size };
    return flash_safe_execute(meta_flash_erase_cb, &arg, UINT32_MAX);
}

static int meta_flash_prog_safe(uint32_t addr, const uint8_t *data, size_t count)
{
    meta_prog_arg_t arg = { .addr = addr, .data = data, .count = count };
    return flash_safe_execute(meta_flash_prog_cb, &arg, UINT32_MAX);
}

int fs_meta_read(fs_meta_record_t *out)
{
    if (out == NULL) {
        return -1;
    }
    const uint32_t off = APP_FLASH_FS_META_OFFSET_BYTES;
    memcpy(out, (const void *)(XIP_BASE + (uintptr_t)off), sizeof(*out));
    return 0;
}

bool fs_meta_is_valid(const fs_meta_record_t *r)
{
    if (r == NULL) {
        return false;
    }
    if (memcmp(r->magic, k_magic, sizeof(k_magic)) != 0) {
        return false;
    }
    fs_meta_record_t tmp = *r;
    tmp.crc32 = 0;
    uint32_t c = crc32_ieee(&tmp, sizeof(tmp));
    return c == r->crc32;
}

int fs_meta_write(const fs_meta_record_t *r)
{
    if (r == NULL) {
        return -1;
    }

    /* META must be sector-aligned and a multiple of sector size. */
    const uint32_t off = APP_FLASH_FS_META_OFFSET_BYTES;
    const uint32_t sz = APP_FLASH_FS_META_SIZE_BYTES;
    if ((off % FLASH_SECTOR_SIZE) != 0u || (sz % FLASH_SECTOR_SIZE) != 0u) {
        return -1;
    }

    int rc = meta_flash_erase_safe(off, (size_t)sz);
    if (rc != PICO_OK) {
        return -1;
    }

    /* flash_range_program requires page alignment and multiples of 256 bytes */
    uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xFF, sizeof(page));
    memcpy(page, r, sizeof(*r));

    rc = meta_flash_prog_safe(off, page, sizeof(page));
    if (rc != PICO_OK) {
        return -1;
    }
    return 0;
}

int fs_meta_mark_formatted(void)
{
    fs_meta_record_t r;
    memset(&r, 0, sizeof(r));
    memcpy(r.magic, k_magic, sizeof(k_magic));
    r.version = k_version;
    r.flags = FS_META_FLAG_FORMATTED;
    r.crc32 = 0;
    r.crc32 = crc32_ieee(&r, sizeof(r));
    return fs_meta_write(&r);
}

