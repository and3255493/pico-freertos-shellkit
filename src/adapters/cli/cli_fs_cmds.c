/**
 * littleFS：Letter Shell / FreeRTOS+CLI 共用
 */
#include "pico.h"

#include "hardware/flash.h"
#include "pico/stdio.h"

#include "app_lfs.h"
#include "cli_fs_cmds.h"
#include "out_shell.h"

#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"

static int fs_ls_print_cb(const app_lfs_dirent_t *e, void *user)
{
    (void)user;
    const char *tag = (e != NULL && e->is_dir) ? "DIR" : "FILE";
    unsigned long sz = (e != NULL) ? (unsigned long)e->size : 0ul;
    const char *name = (e != NULL && e->name != NULL) ? e->name : "";
    out_shell_printf("%s %8lu  %s\r\n", tag, sz, name);
    return 0;
}

int shell_cmd_fs_info(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    uint32_t off = 0, sz = 0, blocks = 0;
    app_lfs_partition_info(&off, &sz, &blocks);
    out_shell_printf("littlefs partition: flash_off=0x%08lX size=%lu blocks=%lu block_size=%u\r\n",
                     (unsigned long)off, (unsigned long)sz, (unsigned long)blocks, (unsigned)FLASH_SECTOR_SIZE);
    out_shell_printf("mounted: %s\r\n", app_lfs_mounted() ? "yes" : "no");
    return 0;
}

int shell_cmd_fs_ls(int argc, char *argv[])
{
    if (!app_lfs_mounted()) {
        out_shell_printf("littlefs not mounted\r\n");
        return -1;
    }

    const char *dirpath = "/";
    if (argc >= 2 && argv[1][0] != '\0') {
        dirpath = argv[1];
    }

    int err = app_lfs_dir_iter(dirpath, fs_ls_print_cb, NULL);
    if (err != 0) {
        out_shell_printf("ls failed %d\r\n", err);
        return -1;
    }
    return 0;
}

int shell_cmd_fs_format(int argc, char *argv[])
{
    bool confirmed = false;
    if (argc >= 2 && argv[1] != NULL) {
        if (strcmp(argv[1], "--yes") == 0 || strcmp(argv[1], "YES") == 0) {
            confirmed = true;
        }
    }
    if (!confirmed) {
        out_shell_printf("DANGER: fs_format wipes the littlefs area.\r\n");
        out_shell_printf("usage: fs_format --yes\r\n");
        return -1;
    }

    out_shell_printf("fs_format: erasing littlefs area (progress ~250ms), then format+mount; USB may stutter.\r\n");
    int e = app_lfs_format_and_mount();
    if (e != 0) {
        out_shell_printf("fs_format failed: %d\r\n", e);
        return -1;
    }
    out_shell_printf("fs_format ok\r\n");
    return 0;
}

int shell_cmd_fs_cat(int argc, char *argv[])
{
    if (argc < 2 || argv[1][0] == '\0') {
        out_shell_printf("usage: cat <path>\r\n");
        return -1;
    }

    if (!app_lfs_mounted()) {
        out_shell_printf("littlefs not mounted\r\n");
        return -1;
    }
    int err = app_lfs_cat(argv[1]);
    if (err != 0) {
        out_shell_printf("cat failed %d\r\n", err);
        return -1;
    }
    out_shell_printf("\r\n");
    return 0;
}
