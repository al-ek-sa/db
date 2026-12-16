#include "internal.h"
#include <stdlib.h>
#include <string.h>

cedar_status cedar_exists(cedar_db *db, cedar_slice key, int *out_exists) {
    int found = 0;
    if (db == NULL || out_exists == NULL || key.data == NULL || key.size == 0)
        return CEDAR_INVALID_ARGUMENT;
    (void)cedar_index_lower_bound(&db->index, key, &found);
    *out_exists = found;
    return CEDAR_OK;
}

cedar_status cedar_get_alloc(cedar_db *db, cedar_slice key,
                             void **out_value, size_t *out_size) {
    int found = 0;
    size_t pos;
    void *copy = NULL;
    if (db == NULL || out_value == NULL || out_size == NULL ||
        key.data == NULL || key.size == 0) return CEDAR_INVALID_ARGUMENT;
    *out_value = NULL;
    *out_size = 0;
    pos = cedar_index_lower_bound(&db->index, key, &found);
    if (!found) return CEDAR_NOT_FOUND;
    if (db->index.items[pos].value_size != 0) {
        copy = malloc(db->index.items[pos].value_size);
        if (copy == NULL) return CEDAR_OUT_OF_MEMORY;
        memcpy(copy, db->index.items[pos].value,
               db->index.items[pos].value_size);
    }
    *out_value = copy;
    *out_size = db->index.items[pos].value_size;
    db->stats.bytes_read += *out_size;
    return CEDAR_OK;
}

void cedar_free(void *memory) { free(memory); }

cedar_status cedar_count(cedar_db *db, uint64_t *out_count) {
    if (db == NULL || out_count == NULL) return CEDAR_INVALID_ARGUMENT;
    *out_count = (uint64_t)db->index.size;
    return CEDAR_OK;
}

cedar_status cedar_scan_prefix(cedar_db *db, cedar_slice prefix,
                               cedar_scan_fn callback, void *context) {
    size_t i;
    if (db == NULL || callback == NULL || prefix.data == NULL || prefix.size == 0)
        return CEDAR_INVALID_ARGUMENT;
    i = cedar_index_lower_bound(&db->index, prefix, NULL);
    for (; i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        if (entry->key_size < prefix.size ||
            memcmp(entry->key, prefix.data, prefix.size) != 0) break;
        if (callback((cedar_slice){entry->key, entry->key_size},
                     (cedar_slice){entry->value, entry->value_size}, context) != 0)
            break;
    }
    return CEDAR_OK;
}

cedar_status cedar_scan_reverse(cedar_db *db, cedar_slice lower, cedar_slice upper,
                                cedar_scan_fn callback, void *context) {
    size_t i;
    if (db == NULL || callback == NULL ||
        (lower.size != 0 && lower.data == NULL) ||
        (upper.size != 0 && upper.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    i = upper.size == 0 ? db->index.size :
        cedar_index_lower_bound(&db->index, upper, NULL);
    while (i != 0) {
        cedar_entry *entry = &db->index.items[--i];
        cedar_slice key = {entry->key, entry->key_size};
        if (upper.size != 0 &&
            cedar_key_compare(key.data, key.size, upper.data, upper.size) >= 0)
            continue;
        if (lower.size != 0 &&
            cedar_key_compare(key.data, key.size, lower.data, lower.size) < 0)
            break;
        if (callback(key, (cedar_slice){entry->value, entry->value_size}, context) != 0)
            break;
    }
    return CEDAR_OK;
}

cedar_status cedar_count_range(cedar_db *db, cedar_slice lower,
                               cedar_slice upper, uint64_t *out_count) {
    size_t begin, end;
    if (db == NULL || out_count == NULL ||
        (lower.size != 0 && lower.data == NULL) ||
        (upper.size != 0 && upper.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    if (lower.size != 0 && upper.size != 0 &&
        cedar_key_compare(lower.data, lower.size, upper.data, upper.size) >= 0) {
        *out_count = 0;
        return CEDAR_OK;
    }
    begin = lower.size == 0 ? 0 : cedar_index_lower_bound(&db->index, lower, NULL);
    end = upper.size == 0 ? db->index.size :
        cedar_index_lower_bound(&db->index, upper, NULL);
    *out_count = (uint64_t)(end - begin);
    return CEDAR_OK;
}

cedar_status cedar_count_prefix(cedar_db *db, cedar_slice prefix,
                                uint64_t *out_count) {
    size_t i;
    uint64_t count = 0;
    if (db == NULL || out_count == NULL || prefix.data == NULL || prefix.size == 0)
        return CEDAR_INVALID_ARGUMENT;
    i = cedar_index_lower_bound(&db->index, prefix, NULL);
    while (i < db->index.size) {
        cedar_entry *entry = &db->index.items[i++];
        if (entry->key_size < prefix.size ||
            memcmp(entry->key, prefix.data, prefix.size) != 0) break;
        ++count;
    }
    *out_count = count;
    return CEDAR_OK;
}
