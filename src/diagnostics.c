#include "internal.h"
#include <sys/stat.h>
#include <string.h>

cedar_status cedar_get_info(cedar_db *db, cedar_db_info *out_info) {
    struct stat metadata;
    if (db == NULL || out_info == NULL) return CEDAR_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    if (fstat(fileno(db->wal), &metadata) != 0) return CEDAR_IO_ERROR;
    out_info->version_major = CEDAR_VERSION_MAJOR;
    out_info->version_minor = CEDAR_VERSION_MINOR;
    out_info->version_patch = CEDAR_VERSION_PATCH;
    out_info->wal_bytes = metadata.st_size < 0 ? 0 : (uint64_t)metadata.st_size;
    out_info->sequence = db->stats.sequence;
    out_info->live_records = (uint64_t)db->index.size;
    out_info->index_capacity = db->index.capacity;
    out_info->max_key_size = db->options.max_key_size;
    out_info->max_value_size = db->options.max_value_size;
    out_info->read_only = db->read_only;
    out_info->sync_on_write = db->options.sync_on_write;
    return CEDAR_OK;
}

cedar_status cedar_analyze(cedar_db *db, cedar_analysis_report *out_report) {
    size_t i;
    uint64_t estimated = 0;
    if (db == NULL || out_report == NULL) return CEDAR_INVALID_ARGUMENT;
    memset(out_report, 0, sizeof(*out_report));
    out_report->records = (uint64_t)db->index.size;
    for (i = 0; i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        uint64_t key_size = (uint64_t)entry->key_size;
        uint64_t value_size = (uint64_t)entry->value_size;
        if (UINT64_MAX - out_report->key_bytes < key_size ||
            UINT64_MAX - out_report->value_bytes < value_size)
            return CEDAR_LIMIT_EXCEEDED;
        out_report->key_bytes += key_size;
        out_report->value_bytes += value_size;
        if (value_size == 0) out_report->empty_values++;
        if (key_size > out_report->largest_key) out_report->largest_key = key_size;
        if (value_size > out_report->largest_value) out_report->largest_value = value_size;
        if (UINT64_MAX - estimated < key_size + value_size + sizeof(cedar_entry))
            return CEDAR_LIMIT_EXCEEDED;
        estimated += key_size + value_size + sizeof(cedar_entry);
    }
    if (db->index.capacity > UINT64_MAX / sizeof(cedar_entry) ||
        estimated > UINT64_MAX -
            (uint64_t)(db->index.capacity * sizeof(cedar_entry)))
        return CEDAR_LIMIT_EXCEEDED;
    out_report->estimated_index_bytes = estimated +
        (uint64_t)(db->index.capacity * sizeof(cedar_entry));
    if (out_report->records != 0) {
        out_report->average_key_bytes = (double)out_report->key_bytes /
                                        (double)out_report->records;
        out_report->average_value_bytes = (double)out_report->value_bytes /
                                          (double)out_report->records;
    }
    return CEDAR_OK;
}
