/**
 * 片内 Flash 尾部 littleFS（分区起始于固件 __flash_binary_end 向上对齐 4KiB）
 */
#ifndef APP_LFS_H
#define APP_LFS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * 仅 lfs_mount；失败返回错误码。手动 fs_format 见 app_lfs_format_and_mount。
 * APP_LFS_AUTO_FORMAT=1 时对任意 mount 失败都 format（不推荐）。
 */
int app_lfs_init(void);

/**
 * 创建低优先级任务：先延时再 app_lfs_init()，避免与 USB 枚举及 cyw43 初始化抢时间。
 * 任务结束时（无论 mount 成败）会发信号，见 app_lfs_wait_bootstrap_done。
 */
void app_lfs_start_bootstrap_task(void);

/**
 * 阻塞直到上述引导任务完成一次 mount 尝试（成功或失败均会返回）。
 * 须在 app_lfs_start_bootstrap_task() 之后调用；未创建引导任务时立即返回。
 * 多任务可安全调用：不依赖单次二值信号量 Take（晚启动的 wifi_auto 等与 shell 并行等待）。
 */
void app_lfs_wait_bootstrap_done(void);

/**
 * 擦除分区并重建文件系统后 mount；执行期间按扇区擦除进度打印百分比（约 block_count 步）。
 */
int app_lfs_format_and_mount(void);

bool app_lfs_mounted(void);

/** Littlefs error helpers without exposing lfs.h */
bool app_lfs_err_is_noent(int err);

void app_lfs_partition_info(uint32_t *flash_offset_out, uint32_t *size_bytes_out, uint32_t *block_count_out);

int app_lfs_file_read(const char *path, void *buf, size_t cap, size_t *out_len);
int app_lfs_file_write(const char *path, const void *data, size_t len);

typedef struct {
    const char *name;
    bool is_dir;
    uint32_t size;
} app_lfs_dirent_t;

typedef int (*app_lfs_dir_iter_cb_t)(const app_lfs_dirent_t *e, void *user);

/** Iterate directory entries; callback return non-zero to stop early. */
int app_lfs_dir_iter(const char *path, app_lfs_dir_iter_cb_t cb, void *user);

/** Print file to console (putchar_raw); returns 0 on success. */
int app_lfs_cat(const char *path);

#endif
