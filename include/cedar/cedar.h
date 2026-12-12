#ifndef CEDAR_CEDAR_H
#define CEDAR_CEDAR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CEDAR_VERSION_MAJOR 0
#define CEDAR_VERSION_MINOR 8
#define CEDAR_VERSION_PATCH 0

typedef struct cedar_db cedar_db;

typedef enum cedar_status {
    CEDAR_OK = 0,
    CEDAR_NOT_FOUND,
    CEDAR_INVALID_ARGUMENT,
    CEDAR_OUT_OF_MEMORY,
    CEDAR_IO_ERROR,
    CEDAR_CORRUPT,
    CEDAR_LIMIT_EXCEEDED,
    CEDAR_ALREADY_EXISTS,
    CEDAR_CONFLICT,
    CEDAR_BUSY
} cedar_status;

typedef struct cedar_slice {
    const void *data;
    size_t size;
} cedar_slice;

typedef struct cedar_options {
    size_t max_key_size;
    size_t max_value_size;
    int create_if_missing;
    int read_only;
    int sync_on_write;
} cedar_options;

typedef struct cedar_analysis_report {
    uint64_t records;
    uint64_t key_bytes;
    uint64_t value_bytes;
    uint64_t empty_values;
    uint64_t largest_key;
    uint64_t largest_value;
    uint64_t estimated_index_bytes;
    double average_key_bytes;
    double average_value_bytes;
} cedar_analysis_report;

typedef struct cedar_db_info {
    uint32_t version_major;
    uint32_t version_minor;
    uint32_t version_patch;
    uint64_t wal_bytes;
    uint64_t sequence;
    uint64_t live_records;
    size_t index_capacity;
    size_t max_key_size;
    size_t max_value_size;
    int read_only;
    int sync_on_write;
} cedar_db_info;

typedef struct cedar_integrity_report {
    uint64_t records_checked;
    uint64_t bytes_checked;
    uint64_t last_sequence;
    uint64_t live_records;
} cedar_integrity_report;

typedef struct cedar_kv {
    cedar_slice key;
    cedar_slice value;
} cedar_kv;

typedef struct cedar_stats {
    uint64_t records;
    uint64_t puts;
    uint64_t deletes;
    uint64_t bytes_read;
    uint64_t bytes_written;
    uint64_t sequence;
} cedar_stats;

void cedar_options_init(cedar_options *options);
const char *cedar_status_string(cedar_status status);

cedar_status cedar_open(const char *path, const cedar_options *options,
                        cedar_db **out_db);
void cedar_close(cedar_db *db);

cedar_status cedar_put(cedar_db *db, cedar_slice key, cedar_slice value);
cedar_status cedar_get(cedar_db *db, cedar_slice key,
                       void *buffer, size_t *inout_size);
cedar_status cedar_delete(cedar_db *db, cedar_slice key);
cedar_status cedar_put_if_absent(cedar_db *db, cedar_slice key, cedar_slice value);
cedar_status cedar_compare_exchange(cedar_db *db, cedar_slice key,
                                    cedar_slice expected, cedar_slice desired);
cedar_status cedar_delete_range(cedar_db *db, cedar_slice lower_inclusive,
                                 cedar_slice upper_exclusive,
                                 uint64_t *out_deleted);

/* Iterates in bytewise lexicographic key order. Returning non-zero stops scan. */
typedef int (*cedar_scan_fn)(cedar_slice key, cedar_slice value, void *context);
cedar_status cedar_scan(cedar_db *db, cedar_slice lower_inclusive,
                        cedar_slice upper_exclusive, cedar_scan_fn callback,
                        void *context);

cedar_status cedar_sync(cedar_db *db);
cedar_status cedar_get_stats(cedar_db *db, cedar_stats *out_stats);
cedar_status cedar_get_info(cedar_db *db, cedar_db_info *out_info);
cedar_status cedar_analyze(cedar_db *db, cedar_analysis_report *out_report);

/* Convenience read APIs. cedar_get_alloc allocates *out_value; release it with
 * cedar_free. Empty values are valid and return a NULL pointer with size zero. */
cedar_status cedar_exists(cedar_db *db, cedar_slice key, int *out_exists);
cedar_status cedar_get_alloc(cedar_db *db, cedar_slice key,
                             void **out_value, size_t *out_size);
void cedar_free(void *memory);
cedar_status cedar_count(cedar_db *db, uint64_t *out_count);
cedar_status cedar_count_range(cedar_db *db, cedar_slice lower_inclusive,
                               cedar_slice upper_exclusive, uint64_t *out_count);
cedar_status cedar_count_prefix(cedar_db *db, cedar_slice prefix,
                                uint64_t *out_count);

/* Sequential batch helpers are not transactions: completed reports how many
 * operations reached the WAL before the first error. */
cedar_status cedar_put_many(cedar_db *db, const cedar_kv *items, size_t count,
                            size_t *completed);
cedar_status cedar_delete_many(cedar_db *db, const cedar_slice *keys,
                               size_t count, size_t *completed);
cedar_status cedar_scan_page(cedar_db *db, cedar_slice lower_inclusive,
                             cedar_slice upper_exclusive, uint64_t offset,
                             uint64_t limit, cedar_scan_fn callback,
                             void *context, uint64_t *out_visited);

/* Prefix scan uses bytewise prefix matching and preserves sorted key order. */
cedar_status cedar_scan_prefix(cedar_db *db, cedar_slice prefix,
                               cedar_scan_fn callback, void *context);
cedar_status cedar_scan_reverse(cedar_db *db, cedar_slice lower_inclusive,
                                cedar_slice upper_exclusive,
                                cedar_scan_fn callback, void *context);

/* Maintenance operations. compact rewrites the WAL to the current live set.
 * backup copies a consistent WAL image to destination (which must differ from
 * the database path). verify validates the complete WAL and in-memory index. */
cedar_status cedar_compact(cedar_db *db);
cedar_status cedar_checkpoint(cedar_db *db, const char *snapshot_path);
cedar_status cedar_backup(cedar_db *db, const char *destination);
cedar_status cedar_verify(cedar_db *db, cedar_integrity_report *out_report);
cedar_status cedar_snapshot_export(cedar_db *db, const char *destination);
cedar_status cedar_snapshot_restore(const char *snapshot_path,
                                     const char *database_path,
                                     const cedar_options *options);

#ifdef __cplusplus
}
#endif
#endif
