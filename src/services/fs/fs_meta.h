/**
 * Flash FS META sector (MAGIC/VERSION/FLAGS/CRC).
 * Stored outside littlefs data area so it is readable even when mount fails.
 */
#ifndef FS_META_H
#define FS_META_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t magic[8];   /* "P2WLFS\0\1" */
    uint32_t version;   /* layout/schema version */
    uint32_t flags;     /* bit0: formatted */
    uint32_t crc32;     /* CRC32 of bytes [0..crc32) with crc32 field set to 0 */
} fs_meta_record_t;

#define FS_META_FLAG_FORMATTED (1u << 0)

/** Read raw record from META (returns 0 on success). */
int fs_meta_read(fs_meta_record_t *out);

/** Validate record (magic + crc). */
bool fs_meta_is_valid(const fs_meta_record_t *r);

/**
 * Write record to META:
 * - erase META sector(s)
 * - program header bytes
 * Returns 0 on success.
 */
int fs_meta_write(const fs_meta_record_t *r);

/** Convenience: write a "formatted" record with current version. */
int fs_meta_mark_formatted(void);

#endif

