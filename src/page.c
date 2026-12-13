#include "internal.h"

cedar_status cedar_scan_page(cedar_db *db, cedar_slice lower,
                             cedar_slice upper, uint64_t offset,
                             uint64_t limit, cedar_scan_fn callback,
                             void *context, uint64_t *out_visited) {
    size_t i;
    uint64_t skipped = 0;
    uint64_t visited = 0;
    if (db == NULL || callback == NULL || out_visited == NULL ||
        (lower.size != 0 && lower.data == NULL) ||
        (upper.size != 0 && upper.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    *out_visited = 0;
    i = lower.size == 0 ? 0 : cedar_index_lower_bound(&db->index, lower, NULL);
    for (; i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        cedar_slice key = {entry->key, entry->key_size};
        cedar_slice value = {entry->value, entry->value_size};
        if (lower.size != 0 && cedar_key_compare(key.data, key.size,
                                                 lower.data, lower.size) < 0)
            continue;
        if (upper.size != 0 && cedar_key_compare(key.data, key.size,
                                                 upper.data, upper.size) >= 0)
            break;
        if (skipped < offset) { ++skipped; continue; }
        if (limit != 0 && visited >= limit) break;
        ++visited;
        if (callback(key, value, context) != 0) break;
    }
    *out_visited = visited;
    return CEDAR_OK;
}
