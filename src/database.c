#include "internal.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int valid_slice(cedar_slice slice) {
    return slice.size == 0 || slice.data != NULL;
}

cedar_status cedar_open(const char *path, const cedar_options *options,
                        cedar_db **out_db) {
    cedar_options defaults;
    cedar_db *db;
    const char *mode;
    cedar_status status;
    if (path == NULL || out_db == NULL) return CEDAR_INVALID_ARGUMENT;
    *out_db = NULL;
    cedar_options_init(&defaults);
    if (options == NULL) options = &defaults;
    if (options->max_key_size == 0 || options->max_value_size == 0 ||
        (options->create_if_missing != 0 && options->create_if_missing != 1) ||
        (options->read_only != 0 && options->read_only != 1) ||
        (options->sync_on_write != 0 && options->sync_on_write != 1))
        return CEDAR_INVALID_ARGUMENT;
    mode = options->read_only ? "rb" : "r+b";
    db = (cedar_db *)calloc(1, sizeof(*db));
    if (db == NULL) return CEDAR_OUT_OF_MEMORY;
    db->path = (char *)malloc(strlen(path) + 1U);
    db->lock_path = (char *)malloc(strlen(path) + 6U);
    if (db->path == NULL || db->lock_path == NULL) {
        free(db->path); free(db->lock_path); free(db);
        return CEDAR_OUT_OF_MEMORY;
    }
    strcpy(db->path, path);
    (void)snprintf(db->lock_path, strlen(path) + 6U, "%s.lock", path);
    db->options = *options;
    db->read_only = options->read_only;
    db->wal = fopen(path, mode);
    if (db->wal == NULL && !options->read_only && options->create_if_missing)
        db->wal = fopen(path, "w+b");
    if (db->wal == NULL) {
        free(db->path); free(db->lock_path); free(db);
        return CEDAR_IO_ERROR;
    }
    db->lock_stream = fopen(db->lock_path, db->read_only ? "rb" : "a+b");
    if (db->lock_stream != NULL) {
        status = cedar_lock_handle(db->lock_stream, db->read_only);
    } else if (db->read_only) {
        /* Compatibility with databases created before persistent lock files. */
        status = cedar_lock_handle(db->wal, 1);
    } else {
        status = CEDAR_IO_ERROR;
    }
    if (status == CEDAR_OK) {
        cedar_status wal_lock_status = cedar_lock_handle(db->wal, db->read_only);
        if (wal_lock_status != CEDAR_OK) status = wal_lock_status;
        else db->wal_locked = 1;
    }
    if (status != CEDAR_OK) {
        if (db->lock_stream != NULL) {
            cedar_unlock_handle(db->lock_stream);
            fclose(db->lock_stream);
        }
        fclose(db->wal); free(db->path); free(db->lock_path); free(db);
        return status;
    }
    status = cedar_wal_recover(db);
    if (status != CEDAR_OK) {
        if (db->wal_locked) cedar_unlock_handle(db->wal);
        if (db->lock_stream != NULL) {
            cedar_unlock_handle(db->lock_stream);
            fclose(db->lock_stream);
        }
        fclose(db->wal); cedar_index_destroy(&db->index);
        free(db->path); free(db->lock_path); free(db);
        return status;
    }
    *out_db = db;
    return CEDAR_OK;
}

void cedar_close(cedar_db *db) {
    if (db == NULL) return;
    if (!db->read_only) (void)cedar_sync(db);
    if (db->wal != NULL && db->wal_locked) cedar_unlock_handle(db->wal);
    if (db->lock_stream != NULL) {
        cedar_unlock_handle(db->lock_stream);
        fclose(db->lock_stream);
    }
    if (db->wal != NULL) fclose(db->wal);
    cedar_index_destroy(&db->index);
    free(db->path);
    free(db->lock_path);
    free(db);
}

cedar_status cedar_put(cedar_db *db, cedar_slice key, cedar_slice value) {
    cedar_status status;
    cedar_prepared_entry prepared;
    if (db == NULL || !valid_slice(key) || !valid_slice(value))
        return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_INVALID_ARGUMENT;
    if (key.size == 0 || key.size > db->options.max_key_size ||
        value.size > db->options.max_value_size ||
        key.size > UINT32_MAX || value.size > UINT32_MAX)
        return CEDAR_LIMIT_EXCEEDED;
    status = cedar_index_prepare_set(&db->index, key, value, &prepared);
    if (status != CEDAR_OK) return status;
    status = cedar_wal_append(db, CEDAR_OP_PUT, key, value);
    if (status != CEDAR_OK) {
        cedar_index_discard_prepared(&prepared);
        return status;
    }
    cedar_index_apply_set(&db->index, &prepared);
    db->stats.records = db->index.size;
    db->stats.puts++;
    return CEDAR_OK;
}

cedar_status cedar_get(cedar_db *db, cedar_slice key,
                       void *buffer, size_t *inout_size) {
    int found = 0;
    size_t pos;
    if (db == NULL || !valid_slice(key) || inout_size == NULL || key.size == 0)
        return CEDAR_INVALID_ARGUMENT;
    pos = cedar_index_lower_bound(&db->index, key, &found);
    if (!found) return CEDAR_NOT_FOUND;
    if (buffer == NULL || *inout_size < db->index.items[pos].value_size) {
        *inout_size = db->index.items[pos].value_size;
        return buffer == NULL ? CEDAR_OK : CEDAR_LIMIT_EXCEEDED;
    }
    if (db->index.items[pos].value_size != 0)
        memcpy(buffer, db->index.items[pos].value, db->index.items[pos].value_size);
    *inout_size = db->index.items[pos].value_size;
    db->stats.bytes_read += *inout_size;
    return CEDAR_OK;
}

cedar_status cedar_delete(cedar_db *db, cedar_slice key) {
    cedar_status status;
    int found = 0;
    if (db == NULL || !valid_slice(key) || key.size == 0)
        return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_INVALID_ARGUMENT;
    (void)cedar_index_lower_bound(&db->index, key, &found);
    if (!found) return CEDAR_NOT_FOUND;
    status = cedar_wal_append(db, CEDAR_OP_DELETE, key, (cedar_slice){NULL, 0});
    if (status != CEDAR_OK) return status;
    status = cedar_index_remove(&db->index, key);
    if (status == CEDAR_OK) {
        db->stats.records = db->index.size;
        db->stats.deletes++;
    }
    return status;
}

cedar_status cedar_scan(cedar_db *db, cedar_slice lower, cedar_slice upper,
                        cedar_scan_fn callback, void *context) {
    size_t i;
    if (db == NULL || callback == NULL || !valid_slice(lower) || !valid_slice(upper))
        return CEDAR_INVALID_ARGUMENT;
    if (lower.size != 0 && upper.size != 0 &&
        cedar_key_compare(lower.data, lower.size, upper.data, upper.size) >= 0)
        return CEDAR_OK;
    i = lower.size == 0 ? 0 : cedar_index_lower_bound(&db->index, lower, NULL);
    for (; i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        cedar_slice key = {entry->key, entry->key_size};
        cedar_slice value = {entry->value, entry->value_size};
        if (upper.size != 0 &&
            cedar_key_compare(key.data, key.size, upper.data, upper.size) >= 0) break;
        if (callback(key, value, context) != 0) break;
    }
    return CEDAR_OK;
}

cedar_status cedar_sync(cedar_db *db) {
    if (db == NULL) return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_OK;
    if (fflush(db->wal) != 0) return CEDAR_IO_ERROR;
    if (fsync(fileno(db->wal)) != 0) return CEDAR_IO_ERROR;
    return CEDAR_OK;
}

cedar_status cedar_get_stats(cedar_db *db, cedar_stats *out_stats) {
    if (db == NULL || out_stats == NULL) return CEDAR_INVALID_ARGUMENT;
    *out_stats = db->stats;
    out_stats->records = db->index.size;
    return CEDAR_OK;
}
