#include "app_lfs.h"

#include "hardware/address_mapped.h"
#include "hardware/flash.h"
#include "pico.h"
#include "pico/error.h"
#include "pico/flash.h"
#include "pico/stdio.h"
#include "pico/multicore.h"

#include "flash_layout.h"
#include "fs_meta.h"
#include "out_log.h"

#include "lfs.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include <stdint.h>
#include <stdarg.h>
#include <string.h>

/* 1=排障详细日志；量产建议 0。CMake: -DAPP_LFS_FORMAT_DEBUG=1 */
#ifndef APP_LFS_FORMAT_DEBUG
#define APP_LFS_FORMAT_DEBUG 0
#endif
#ifndef APP_LFS_FORMAT_DEBUG_SECTORS
#define APP_LFS_FORMAT_DEBUG_SECTORS 8u
#endif
#ifndef APP_LFS_FORMAT_DEBUG_STRIDE
#define APP_LFS_FORMAT_DEBUG_STRIDE 64u
#endif

#ifndef APP_LFS_BOOT_DELAY_MS
#define APP_LFS_BOOT_DELAY_MS 2000u
#endif

#ifndef APP_LFS_BOOT_TASK_STACK_WORDS
#define APP_LFS_BOOT_TASK_STACK_WORDS 2560u
#endif

#ifndef APP_LFS_BOOT_TASK_PRIORITY
#define APP_LFS_BOOT_TASK_PRIORITY (tskIDLE_PRIORITY + 1U)
#endif

#ifndef APP_LFS_AUTO_FORMAT
#define APP_LFS_AUTO_FORMAT 0
#endif

/*
 * fs_format：littlefs 的 lfs_format() 只会按需擦除少量块，不会按 block_count 次调用 erase，
 * 若把 expect=block_count 却只依赖 bd_erase 计数，done 长期极小 → 整数%一直为 0 且不再打印。
 * 做法：先对本分区逐扇区 flash_range_erase（与“擦除尾部 Flash”一致），再由 lfs_format 建空文件系统。
 * 进度：独立任务 printf；bd_erase 在手动进度开启时仍可递增（预擦除阶段不用 bd_erase）。
 */
static volatile bool s_manual_format_progress;
static volatile uint32_t s_format_erase_done;
static volatile uint32_t s_format_erase_expect;

#ifndef APP_LFS_FORMAT_PROGRESS_STACK
#define APP_LFS_FORMAT_PROGRESS_STACK 768u
#endif
/* 高于擦除 worker(+4) 与 letter_shell(+3)，每次 flash_yield 后先刷进度 */
#ifndef APP_LFS_FORMAT_PROGRESS_PRIORITY
#define APP_LFS_FORMAT_PROGRESS_PRIORITY (tskIDLE_PRIORITY + 5U)
#endif
#ifndef APP_LFS_FORMAT_PROGRESS_PERIOD_MS
#define APP_LFS_FORMAT_PROGRESS_PERIOD_MS 250u
#endif
/* 约 (HEARTBEAT*PERIOD) ms 无百分比变化也刷新一行，证明未死机 */
#ifndef APP_LFS_FORMAT_PROGRESS_HEARTBEAT_WAKES
#define APP_LFS_FORMAT_PROGRESS_HEARTBEAT_WAKES 4u
#endif
/* letter_shell 栈较浅；整片 flash_range_erase + lfs_format 挪到独立大栈任务，避免栈溢出假死 */
#ifndef APP_LFS_FORMAT_WORKER_STACK
#define APP_LFS_FORMAT_WORKER_STACK 6144u
#endif
#ifndef APP_LFS_FORMAT_WORKER_PRIORITY
#define APP_LFS_FORMAT_WORKER_PRIORITY (tskIDLE_PRIORITY + 4U)
#endif

#if APP_LFS_FORMAT_DEBUG
static void lfs_fmt_dbgf(const char *fmt, ...)
{
    out_log_printf("\r\n[lfs_fmt t=%lu] ", (unsigned long)xTaskGetTickCount());
    va_list ap;
    va_start(ap, fmt);
    (void)vfprintf(stdout, fmt, ap);
    va_end(ap);
    out_log_printf("\r\n");
}
#else
#define lfs_fmt_dbgf(...) ((void)0)
#endif

/** 单行 \r 进度：固定列宽 + 尾部空格，减轻与换行日志交错时的残字 */
static void format_progress_emit_erase(uint32_t done, uint32_t exp)
{
    unsigned pct = 0;
    if (exp > 0u) {
        pct = (unsigned)((uint64_t)done * 100ULL / (uint64_t)exp);
        if (pct > 100u) {
            pct = 100u;
        }
    }
    out_log_printf("\rfs_format  erase  %4lu / %4lu  %3u%%%s", (unsigned long)done, (unsigned long)exp, pct,
                   "                    ");
}

static void format_progress_task(void *param)
{
    (void)param;
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("lfs_pct: task started");
#endif
    unsigned last_shown_pct = 200u;
    uint32_t wakes = 0;
    while (s_manual_format_progress) {
        uint32_t done = s_format_erase_done;
        uint32_t exp = s_format_erase_expect;
        unsigned pct = 0;
        if (exp > 0u) {
            pct = (unsigned)((uint64_t)done * 100ULL / (uint64_t)exp);
            if (pct > 100u) {
                pct = 100u;
            }
        }
        bool complete = (exp > 0u && done >= exp);
        bool heartbeat = ((wakes % APP_LFS_FORMAT_PROGRESS_HEARTBEAT_WAKES) == 0u);
        if (pct != last_shown_pct || heartbeat || complete) {
            format_progress_emit_erase(done, exp);
            last_shown_pct = pct;
        }
        wakes++;
        vTaskDelay(pdMS_TO_TICKS(APP_LFS_FORMAT_PROGRESS_PERIOD_MS));
    }
    out_log_printf("\r\n");
    vTaskDelete(NULL);
}

static void flash_yield_after_op(void)
{
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        /* taskYIELD 同优先级未必切换；短 delay 让 TinyUSB 与 stdio 有机会跑 */
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

#define LFS_MIN_BLOCKS 8u

static lfs_t s_lfs;
static SemaphoreHandle_t s_lfs_sem;
static SemaphoreHandle_t s_bootstrap_done_sem;
/** 置位后所有 app_lfs_wait_bootstrap_done() 立即返回；避免二值信号量只唤醒首个 Take（wifi_auto 晚于 shell 会永远卡住） */
static volatile bool s_bootstrap_finished;
static bool s_mounted;

static uint32_t s_part_off;
static uint32_t s_part_size;
static lfs_size_t s_block_count;

static uint8_t s_read_buf[256];
static uint8_t s_prog_buf[256];
static uint8_t s_lookahead_buf[128];

typedef struct {
    uint32_t addr;
    size_t size;
} app_lfs_flash_erase_arg_t;

typedef struct {
    uint32_t addr;
    const uint8_t *data;
    size_t count;
} app_lfs_flash_prog_arg_t;

static void __not_in_flash_func(app_lfs_flash_erase_cb)(void *param)
{
    app_lfs_flash_erase_arg_t *a = (app_lfs_flash_erase_arg_t *)param;
    flash_range_erase(a->addr, a->size);
}

static void __not_in_flash_func(app_lfs_flash_prog_cb)(void *param)
{
    app_lfs_flash_prog_arg_t *a = (app_lfs_flash_prog_arg_t *)param;
    flash_range_program(a->addr, a->data, a->count);
}

static int app_lfs_flash_erase_safe(uint32_t addr, size_t size)
{
    app_lfs_flash_erase_arg_t arg = { .addr = addr, .size = size };
    return flash_safe_execute(app_lfs_flash_erase_cb, &arg, UINT32_MAX);
}

static int app_lfs_flash_prog_safe(uint32_t addr, const uint8_t *data, size_t count)
{
    app_lfs_flash_prog_arg_t arg = { .addr = addr, .data = data, .count = count };
    return flash_safe_execute(app_lfs_flash_prog_cb, &arg, UINT32_MAX);
}

/** 整分区逐扇区擦除（与 block_count 一致），供 fs_format 进度与彻底清空尾部 Flash */
static int erase_partition_sectors_yielding(void)
{
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("pre-erase loop: %lu sectors, part_off=0x%08lX PICO_FLASH=%lu", (unsigned long)s_block_count,
                 (unsigned long)s_part_off, (unsigned long)PICO_FLASH_SIZE_BYTES);
#endif
    for (lfs_size_t b = 0; b < s_block_count; b++) {
        uint32_t addr = s_part_off + (uint32_t)b * FLASH_SECTOR_SIZE;
#if APP_LFS_FORMAT_DEBUG
        bool dbg_step = (b < (lfs_size_t)APP_LFS_FORMAT_DEBUG_SECTORS) ||
                        (((uint32_t)b % APP_LFS_FORMAT_DEBUG_STRIDE) == 0u) || (b + 1u >= s_block_count);
        if (dbg_step) {
            lfs_fmt_dbgf("erase[%lu/%lu] BEFORE flash_safe_execute erase addr=0x%08lX", (unsigned long)b,
                         (unsigned long)s_block_count, (unsigned long)addr);
        }
#endif
        int rc = app_lfs_flash_erase_safe(addr, FLASH_SECTOR_SIZE);
        if (rc != PICO_OK) {
#if APP_LFS_FORMAT_DEBUG
            lfs_fmt_dbgf("erase[%lu/%lu] flash_safe_execute FAILED rc=%d", (unsigned long)b, (unsigned long)s_block_count, rc);
#endif
            return LFS_ERR_IO;
        }
#if APP_LFS_FORMAT_DEBUG
        if (dbg_step) {
            lfs_fmt_dbgf("erase[%lu/%lu] AFTER flash_safe_execute ok", (unsigned long)b, (unsigned long)s_block_count);
        }
#endif
        if (s_manual_format_progress) {
            s_format_erase_done++;
        }
        flash_yield_after_op();
    }
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("pre-erase loop done");
#endif
    return 0;
}

static void partition_compute(void)
{
    s_part_off = APP_FLASH_FS_OFFSET_BYTES;
    s_part_size = APP_FLASH_FS_SIZE_BYTES;
    s_block_count = (lfs_size_t)(s_part_size / FLASH_SECTOR_SIZE);
}

static int bd_read(const struct lfs_config *c, lfs_block_t block, lfs_off_t off, void *buffer, lfs_size_t size)
{
    (void)c;
    uint32_t addr = s_part_off + (uint32_t)block * FLASH_SECTOR_SIZE + (uint32_t)off;
    memcpy(buffer, (const void *)(XIP_BASE + (uintptr_t)addr), (size_t)size);
    return 0;
}

static int bd_prog(const struct lfs_config *c, lfs_block_t block, lfs_off_t off, const void *buffer, lfs_size_t size)
{
    (void)c;
    uint32_t addr = s_part_off + (uint32_t)block * FLASH_SECTOR_SIZE + (uint32_t)off;
    int rc = app_lfs_flash_prog_safe(addr, (const uint8_t *)buffer, (size_t)size);
    if (rc != PICO_OK) {
        return LFS_ERR_IO;
    }
    flash_yield_after_op();
    return 0;
}

static int bd_erase(const struct lfs_config *c, lfs_block_t block)
{
    (void)c;
    uint32_t addr = s_part_off + (uint32_t)block * FLASH_SECTOR_SIZE;
    int rc = app_lfs_flash_erase_safe(addr, FLASH_SECTOR_SIZE);
    if (rc != PICO_OK) {
        return LFS_ERR_IO;
    }
    if (s_manual_format_progress) {
        s_format_erase_done++;
    }
    flash_yield_after_op();

    return 0;
}

static int bd_sync(const struct lfs_config *c)
{
    (void)c;
    return 0;
}

static int bd_lock(const struct lfs_config *c)
{
    (void)c;
    if (s_lfs_sem == NULL) {
        return LFS_ERR_IO;
    }
    if (xSemaphoreTake(s_lfs_sem, portMAX_DELAY) != pdTRUE) {
        return LFS_ERR_IO;
    }
    return 0;
}

static int bd_unlock(const struct lfs_config *c)
{
    (void)c;
    if (s_lfs_sem != NULL) {
        (void)xSemaphoreGive(s_lfs_sem);
    }
    return 0;
}

static struct lfs_config s_cfg = {
    .context = NULL,
    .read = bd_read,
    .prog = bd_prog,
    .erase = bd_erase,
    .sync = bd_sync,
    .lock = bd_lock,
    .unlock = bd_unlock,
    .read_size = 256,
    .prog_size = 256,
    .block_size = FLASH_SECTOR_SIZE,
    .block_count = 0,
    .block_cycles = 500,
    .cache_size = 256,
    .lookahead_size = sizeof(s_lookahead_buf),
    .read_buffer = s_read_buf,
    .prog_buffer = s_prog_buf,
    .lookahead_buffer = s_lookahead_buf,
};

void app_lfs_partition_info(uint32_t *flash_offset_out, uint32_t *size_bytes_out, uint32_t *block_count_out)
{
    partition_compute();
    if (flash_offset_out) {
        *flash_offset_out = s_part_off;
    }
    if (size_bytes_out) {
        *size_bytes_out = s_part_size;
    }
    if (block_count_out) {
        *block_count_out = (uint32_t)s_block_count;
    }
}

int app_lfs_init(void)
{
    if (s_mounted) {
        return 0;
    }

    partition_compute();
    if (s_block_count < LFS_MIN_BLOCKS) {
        return -1;
    }

    /* P3: never auto-format. META is readable even if mount fails. */
    fs_meta_record_t mr;
    if (fs_meta_read(&mr) == 0) {
        if (!fs_meta_is_valid(&mr)) {
            out_log_printf("littlefs meta: invalid/uninitialized (P3: will NOT auto-format)\r\n");
        }
    }

    if (s_lfs_sem == NULL) {
        s_lfs_sem = xSemaphoreCreateMutex();
        if (s_lfs_sem == NULL) {
            return -1;
        }
    }

    s_cfg.block_count = s_block_count;

    int err = lfs_mount(&s_lfs, &s_cfg);
    if (err != 0) {
#if APP_LFS_AUTO_FORMAT
        err = lfs_format(&s_lfs, &s_cfg);
        if (err != 0) {
            return err;
        }
        err = lfs_mount(&s_lfs, &s_cfg);
        if (err != 0) {
            return err;
        }
#else
        out_log_printf("littlefs mount err %d; first use: run fs_format (root-only)\r\n", err);
        return err;
#endif
    }

    s_mounted = true;
    return 0;
}

static SemaphoreHandle_t s_format_done_sem;
static SemaphoreHandle_t s_format_seq_mutex;
static int s_format_worker_result;

static int app_lfs_format_and_mount_impl(void);
static void app_lfs_format_worker(void *param)
{
    (void)param;
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("worker: task start (prio stack in tasks cmd)");
#endif
    s_format_worker_result = app_lfs_format_and_mount_impl();
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("worker: impl returned %d, giving sem", s_format_worker_result);
#endif
    if (s_format_done_sem != NULL) {
        (void)xSemaphoreGive(s_format_done_sem);
    }
    vTaskDelete(NULL);
}

static int app_lfs_format_and_mount_impl(void)
{
    partition_compute();
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: partition off=0x%08lX size=%lu blocks=%lu", (unsigned long)s_part_off,
                 (unsigned long)s_part_size, (unsigned long)s_block_count);
#endif
    if (s_block_count < LFS_MIN_BLOCKS) {
        return LFS_ERR_INVAL;
    }

    if (s_lfs_sem == NULL) {
        s_lfs_sem = xSemaphoreCreateMutex();
        if (s_lfs_sem == NULL) {
            return LFS_ERR_NOMEM;
        }
    }

    s_cfg.block_count = s_block_count;

    if (s_mounted) {
#if APP_LFS_FORMAT_DEBUG
        lfs_fmt_dbgf("impl: lfs_unmount...");
#endif
        int u = lfs_unmount(&s_lfs);
        if (u != 0) {
#if APP_LFS_FORMAT_DEBUG
            lfs_fmt_dbgf("impl: lfs_unmount failed %d", u);
#endif
            return u;
        }
        s_mounted = false;
#if APP_LFS_FORMAT_DEBUG
        lfs_fmt_dbgf("impl: lfs_unmount ok");
#endif
    } else {
        memset(&s_lfs, 0, sizeof(s_lfs));
#if APP_LFS_FORMAT_DEBUG
        lfs_fmt_dbgf("impl: was not mounted, lfs zeroed");
#endif
    }

    s_format_erase_expect = (uint32_t)s_block_count;
    if (s_format_erase_expect == 0u) {
        s_format_erase_expect = 1u;
    }
    s_format_erase_done = 0;
    s_manual_format_progress = true;

    if (xTaskCreate(format_progress_task, "lfs_pct", APP_LFS_FORMAT_PROGRESS_STACK, NULL, APP_LFS_FORMAT_PROGRESS_PRIORITY,
                     NULL) != pdPASS) {
        s_manual_format_progress = false;
#if APP_LFS_FORMAT_DEBUG
        lfs_fmt_dbgf("impl: xTaskCreate(lfs_pct) FAILED, no progress task");
#endif
    } else {
#if APP_LFS_FORMAT_DEBUG
        lfs_fmt_dbgf("impl: xTaskCreate(lfs_pct) ok");
#endif
    }

    int er = erase_partition_sectors_yielding();
    if (er != 0) {
        s_manual_format_progress = false;
        vTaskDelay(pdMS_TO_TICKS(APP_LFS_FORMAT_PROGRESS_PERIOD_MS + 80));
        return er;
    }

    s_manual_format_progress = false;
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: pre-erase finished, stopping lfs_pct (delay %ums)", (unsigned)APP_LFS_FORMAT_PROGRESS_PERIOD_MS + 80u);
#endif
    vTaskDelay(pdMS_TO_TICKS(APP_LFS_FORMAT_PROGRESS_PERIOD_MS + 80));

    out_log_printf("fs_format: littlefs format + mount...\r\n");

#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: calling lfs_format()");
#endif
    int err = lfs_format(&s_lfs, &s_cfg);
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: lfs_format() -> %d", err);
#endif

    if (err != 0) {
        return err;
    }

#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: calling lfs_mount()");
#endif
    err = lfs_mount(&s_lfs, &s_cfg);
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: lfs_mount() -> %d", err);
#endif
    if (err != 0) {
        return err;
    }

    s_mounted = true;
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("impl: success, mounted");
#endif
    if (fs_meta_mark_formatted() != 0) {
        out_log_printf("fs_format: WARNING meta write failed\r\n");
    }
    return 0;
}

int app_lfs_format_and_mount(void)
{
    if (s_format_seq_mutex == NULL) {
        s_format_seq_mutex = xSemaphoreCreateMutex();
        if (s_format_seq_mutex == NULL) {
            return LFS_ERR_NOMEM;
        }
    }
    if (s_format_done_sem == NULL) {
        s_format_done_sem = xSemaphoreCreateBinary();
        if (s_format_done_sem == NULL) {
            return LFS_ERR_NOMEM;
        }
    }

    if (xSemaphoreTake(s_format_seq_mutex, portMAX_DELAY) != pdTRUE) {
        return LFS_ERR_IO;
    }

#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("app_lfs_format_and_mount: create worker stack_words=%u", (unsigned)APP_LFS_FORMAT_WORKER_STACK);
#endif
    if (xTaskCreate(app_lfs_format_worker, "lfs_fmt", APP_LFS_FORMAT_WORKER_STACK, NULL, APP_LFS_FORMAT_WORKER_PRIORITY,
                     NULL) != pdPASS) {
#if APP_LFS_FORMAT_DEBUG
        lfs_fmt_dbgf("app_lfs_format_and_mount: worker create FAILED, run impl on caller");
#endif
        int direct = app_lfs_format_and_mount_impl();
        (void)xSemaphoreGive(s_format_seq_mutex);
        return direct;
    }

#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("app_lfs_format_and_mount: waiting on done_sem (shell blocked ok)");
#endif
    (void)xSemaphoreTake(s_format_done_sem, portMAX_DELAY);
    int err = s_format_worker_result;
#if APP_LFS_FORMAT_DEBUG
    lfs_fmt_dbgf("app_lfs_format_and_mount: done err=%d", err);
#endif
    (void)xSemaphoreGive(s_format_seq_mutex);
    return err;
}

bool app_lfs_mounted(void)
{
    return s_mounted;
}

bool app_lfs_err_is_noent(int err)
{
    return err == LFS_ERR_NOENT;
}

int app_lfs_file_read(const char *path, void *buf, size_t cap, size_t *out_len)
{
    if (!s_mounted || path == NULL || buf == NULL || cap == 0) {
        return LFS_ERR_INVAL;
    }

    lfs_file_t f;
    int err = lfs_file_open(&s_lfs, &f, path, LFS_O_RDONLY);
    if (err != 0) {
        return err;
    }

    lfs_ssize_t n = lfs_file_read(&s_lfs, &f, buf, (lfs_size_t)cap);
    (void)lfs_file_close(&s_lfs, &f);

    if (n < 0) {
        return (int)n;
    }
    if (out_len) {
        *out_len = (size_t)n;
    }
    return 0;
}

int app_lfs_file_write(const char *path, const void *data, size_t len)
{
    if (!s_mounted || path == NULL) {
        return LFS_ERR_INVAL;
    }
    if (data == NULL && len > 0) {
        return LFS_ERR_INVAL;
    }

    lfs_file_t f;
    int err = lfs_file_open(&s_lfs, &f, path, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (err != 0) {
        return err;
    }

    if (len > 0) {
        lfs_ssize_t n = lfs_file_write(&s_lfs, &f, data, (lfs_size_t)len);
        if (n < 0) {
            (void)lfs_file_close(&s_lfs, &f);
            return (int)n;
        }
    }

    err = lfs_file_close(&s_lfs, &f);
    return err;
}

int app_lfs_dir_iter(const char *path, app_lfs_dir_iter_cb_t cb, void *user)
{
    if (!s_mounted || path == NULL || cb == NULL) {
        return LFS_ERR_INVAL;
    }

    lfs_dir_t dir;
    int err = lfs_dir_open(&s_lfs, &dir, path);
    if (err != 0) {
        return err;
    }

    for (;;) {
        struct lfs_info info;
        int res = lfs_dir_read(&s_lfs, &dir, &info);
        if (res < 0) {
            (void)lfs_dir_close(&s_lfs, &dir);
            return res;
        }
        if (res == 0) {
            break;
        }
        if (strcmp(info.name, ".") == 0 || strcmp(info.name, "..") == 0) {
            continue;
        }
        app_lfs_dirent_t e = {
            .name = info.name,
            .is_dir = (info.type == LFS_TYPE_DIR),
            .size = (uint32_t)info.size,
        };
        int stop = cb(&e, user);
        if (stop != 0) {
            break;
        }
    }

    (void)lfs_dir_close(&s_lfs, &dir);
    return 0;
}

int app_lfs_cat(const char *path)
{
    if (!s_mounted || path == NULL || path[0] == '\0') {
        return LFS_ERR_INVAL;
    }

    lfs_file_t f;
    int err = lfs_file_open(&s_lfs, &f, path, LFS_O_RDONLY);
    if (err != 0) {
        return err;
    }

    uint8_t buf[128];
    for (;;) {
        lfs_ssize_t n = lfs_file_read(&s_lfs, &f, buf, sizeof(buf));
        if (n < 0) {
            (void)lfs_file_close(&s_lfs, &f);
            return (int)n;
        }
        if (n == 0) {
            break;
        }
        for (lfs_ssize_t i = 0; i < n; i++) {
            putchar_raw(buf[i]);
        }
    }
    (void)lfs_file_close(&s_lfs, &f);
    return 0;
}

static void app_lfs_bootstrap_task(void *param)
{
    (void)param;
    vTaskDelay(pdMS_TO_TICKS(APP_LFS_BOOT_DELAY_MS));
    int e = app_lfs_init();
    if (e != 0) {
        out_log_printf("littlefs mount err %d; first use: run fs_format (wipes tail flash ~1min)\r\n", e);
    }
    s_bootstrap_finished = true;
    if (s_bootstrap_done_sem != NULL) {
        (void)xSemaphoreGive(s_bootstrap_done_sem);
    }
    vTaskDelete(NULL);
}

void app_lfs_wait_bootstrap_done(void)
{
    for (;;) {
        if (s_bootstrap_finished) {
            return;
        }
        if (s_bootstrap_done_sem == NULL) {
            return;
        }
        (void)xSemaphoreTake(s_bootstrap_done_sem, pdMS_TO_TICKS(50));
    }
}

void app_lfs_start_bootstrap_task(void)
{
    if (s_bootstrap_done_sem == NULL) {
        s_bootstrap_done_sem = xSemaphoreCreateBinary();
        if (s_bootstrap_done_sem == NULL) {
            out_log_printf("app_lfs: bootstrap sem OOM\r\n");
            s_bootstrap_finished = true;
            return;
        }
    }
    if (xTaskCreate(app_lfs_bootstrap_task, "lfs_boot", APP_LFS_BOOT_TASK_STACK_WORDS, NULL, APP_LFS_BOOT_TASK_PRIORITY,
                     NULL) != pdPASS) {
        out_log_printf("app_lfs: failed to create bootstrap task\r\n");
        s_bootstrap_finished = true;
        (void)xSemaphoreGive(s_bootstrap_done_sem);
    }
}
