#include "internal.h"
#include <stdlib.h>
#include <string.h>

cedar_status cedar_put_if_absent(cedar_db *db, cedar_slice key, cedar_slice value) {
    int exists = 0;
    cedar_status status;
    if (db == NULL || key.data == NULL || key.size == 0 ||
        (value.size != 0 && value.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    status = cedar_exists(db, key, &exists);
    if (status != CEDAR_OK) return status;
    if (exists) return CEDAR_ALREADY_EXISTS;
    return cedar_put(db, key, value);
}

cedar_status cedar_compare_exchange(cedar_db *db, cedar_slice key,
                                    cedar_slice expected, cedar_slice desired) {
    int found = 0;
    size_t pos;
    if (db == NULL || key.data == NULL || key.size == 0 ||
        (expected.size != 0 && expected.data == NULL) ||
        (desired.size != 0 && desired.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_INVALID_ARGUMENT;
    pos = cedar_index_lower_bound(&db->index, key, &found);
    if (!found) return CEDAR_NOT_FOUND;
    if (db->index.items[pos].value_size != expected.size ||
        (expected.size != 0 && memcmp(db->index.items[pos].value,
                                      expected.data, expected.size) != 0))
        return CEDAR_CONFLICT;
    return cedar_put(db, key, desired);
}

cedar_status cedar_delete_range(cedar_db *db, cedar_slice lower,
                                cedar_slice upper, uint64_t *out_deleted) {
    uint64_t deleted = 0;
    size_t i = 0;
    if (db == NULL || out_deleted == NULL ||
        (lower.size != 0 && lower.data == NULL) ||
        (upper.size != 0 && upper.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_INVALID_ARGUMENT;
    if (lower.size != 0 && upper.size != 0 &&
        cedar_key_compare(lower.data, lower.size, upper.data, upper.size) >= 0)
        return CEDAR_INVALID_ARGUMENT;
    while (i < db->index.size) {
        cedar_entry *entry = &db->index.items[i];
        cedar_slice key = {entry->key, entry->key_size};
        int below = lower.size != 0 &&
            cedar_key_compare(key.data, key.size, lower.data, lower.size) < 0;
        int above = upper.size != 0 &&
            cedar_key_compare(key.data, key.size, upper.data, upper.size) >= 0;
        cedar_status status;
        if (below) { ++i; continue; }
        if (above) break;
        status = cedar_wal_append(db, CEDAR_OP_DELETE, key,
                                  (cedar_slice){NULL, 0});
        if (status != CEDAR_OK) { *out_deleted = deleted; return status; }
        status = cedar_index_remove(&db->index, key);
        if (status != CEDAR_OK) { *out_deleted = deleted; return status; }
        deleted++;
        db->stats.deletes++;
    }
    db->stats.records = db->index.size;
    *out_deleted = deleted;
    return CEDAR_OK;
}
