#include "internal.h"

cedar_status cedar_put_many(cedar_db *db, const cedar_kv *items, size_t count,
                            size_t *completed) {
    size_t i;
    cedar_status status = CEDAR_OK;
    if (db == NULL || completed == NULL || (count != 0 && items == NULL))
        return CEDAR_INVALID_ARGUMENT;
    *completed = 0;
    for (i = 0; i < count; ++i) {
        status = cedar_put(db, items[i].key, items[i].value);
        if (status != CEDAR_OK) break;
        ++*completed;
    }
    return status;
}

cedar_status cedar_delete_many(cedar_db *db, const cedar_slice *keys,
                               size_t count, size_t *completed) {
    size_t i;
    cedar_status status = CEDAR_OK;
    if (db == NULL || completed == NULL || (count != 0 && keys == NULL))
        return CEDAR_INVALID_ARGUMENT;
    *completed = 0;
    for (i = 0; i < count; ++i) {
        status = cedar_delete(db, keys[i]);
        if (status != CEDAR_OK) break;
        ++*completed;
    }
    return status;
}
