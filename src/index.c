#include "internal.h"
#include <stdlib.h>
#include <string.h>

int cedar_key_compare(const void *a, size_t as, const void *b, size_t bs) {
    size_t common = as < bs ? as : bs;
    int result = common == 0 ? 0 : memcmp(a, b, common);
    if (result != 0) return result;
    return (as > bs) - (as < bs);
}

size_t cedar_index_lower_bound(const cedar_index *index, cedar_slice key, int *found) {
    size_t lo = 0, hi = index->size;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2U;
        int cmp = cedar_key_compare(index->items[mid].key, index->items[mid].key_size,
                                    key.data, key.size);
        if (cmp < 0) lo = mid + 1U;
        else hi = mid;
    }
    if (found != NULL) {
        *found = lo < index->size &&
            cedar_key_compare(index->items[lo].key, index->items[lo].key_size,
                              key.data, key.size) == 0;
    }
    return lo;
}

static cedar_status reserve(cedar_index *index, size_t need) {
    size_t cap;
    cedar_entry *next;
    if (need <= index->capacity) return CEDAR_OK;
    cap = index->capacity == 0 ? 16U : index->capacity;
    while (cap < need) {
        if (cap > SIZE_MAX / 2U) return CEDAR_LIMIT_EXCEEDED;
        cap *= 2U;
    }
    if (cap > SIZE_MAX / sizeof(*next)) return CEDAR_LIMIT_EXCEEDED;
    next = (cedar_entry *)realloc(index->items, cap * sizeof(*next));
    if (next == NULL) return CEDAR_OUT_OF_MEMORY;
    index->items = next;
    index->capacity = cap;
    return CEDAR_OK;
}


cedar_status cedar_index_prepare_set(cedar_index *index, cedar_slice key,
                                     cedar_slice value, cedar_prepared_entry *prepared) {
    int found = 0;
    cedar_status status;
    if (index == NULL || prepared == NULL || key.size == 0 || key.data == NULL ||
        (value.size != 0 && value.data == NULL)) return CEDAR_INVALID_ARGUMENT;
    memset(prepared, 0, sizeof(*prepared));
    prepared->key = (unsigned char *)malloc(key.size);
    if (prepared->key == NULL) return CEDAR_OUT_OF_MEMORY;
    memcpy(prepared->key, key.data, key.size);
    if (value.size != 0) {
        prepared->value = (unsigned char *)malloc(value.size);
        if (prepared->value == NULL) {
            free(prepared->key); memset(prepared, 0, sizeof(*prepared));
            return CEDAR_OUT_OF_MEMORY;
        }
        memcpy(prepared->value, value.data, value.size);
    }
    prepared->key_size = key.size;
    prepared->value_size = value.size;
    (void)cedar_index_lower_bound(index, key, &found);
    if (!found) {
        status = reserve(index, index->size + 1U);
        if (status != CEDAR_OK) cedar_index_discard_prepared(prepared);
        return status;
    }
    return CEDAR_OK;
}

void cedar_index_apply_set(cedar_index *index, cedar_prepared_entry *prepared) {
    cedar_slice key = {prepared->key, prepared->key_size};
    int found = 0;
    size_t pos = cedar_index_lower_bound(index, key, &found);
    if (found) {
        free(index->items[pos].key);
        free(index->items[pos].value);
        index->items[pos].key = prepared->key;
        index->items[pos].key_size = prepared->key_size;
        index->items[pos].value = prepared->value;
        index->items[pos].value_size = prepared->value_size;
    } else {
        memmove(&index->items[pos + 1U], &index->items[pos],
                (index->size - pos) * sizeof(index->items[0]));
        index->items[pos].key = prepared->key;
        index->items[pos].key_size = prepared->key_size;
        index->items[pos].value = prepared->value;
        index->items[pos].value_size = prepared->value_size;
        index->size++;
    }
    memset(prepared, 0, sizeof(*prepared));
}

void cedar_index_discard_prepared(cedar_prepared_entry *prepared) {
    if (prepared == NULL) return;
    free(prepared->key);
    free(prepared->value);
    memset(prepared, 0, sizeof(*prepared));
}

cedar_status cedar_index_set(cedar_index *index, cedar_slice key, cedar_slice value) {
    int found = 0;
    size_t pos = cedar_index_lower_bound(index, key, &found);
    unsigned char *new_key = NULL, *new_value = NULL;
    cedar_status status;
    if (key.size != 0) {
        new_key = (unsigned char *)malloc(key.size);
        if (new_key == NULL) return CEDAR_OUT_OF_MEMORY;
        memcpy(new_key, key.data, key.size);
    }
    if (value.size != 0) {
        new_value = (unsigned char *)malloc(value.size);
        if (new_value == NULL) { free(new_key); return CEDAR_OUT_OF_MEMORY; }
        memcpy(new_value, value.data, value.size);
    }
    if (found) {
        free(index->items[pos].key);
        free(index->items[pos].value);
        index->items[pos].key = new_key;
        index->items[pos].key_size = key.size;
        index->items[pos].value = new_value;
        index->items[pos].value_size = value.size;
        return CEDAR_OK;
    }
    status = reserve(index, index->size + 1U);
    if (status != CEDAR_OK) { free(new_key); free(new_value); return status; }
    memmove(&index->items[pos + 1U], &index->items[pos],
            (index->size - pos) * sizeof(index->items[0]));
    index->items[pos].key = new_key;
    index->items[pos].key_size = key.size;
    index->items[pos].value = new_value;
    index->items[pos].value_size = value.size;
    index->size++;
    return CEDAR_OK;
}

cedar_status cedar_index_remove(cedar_index *index, cedar_slice key) {
    int found = 0;
    size_t pos = cedar_index_lower_bound(index, key, &found);
    if (!found) return CEDAR_NOT_FOUND;
    free(index->items[pos].key);
    free(index->items[pos].value);
    memmove(&index->items[pos], &index->items[pos + 1U],
            (index->size - pos - 1U) * sizeof(index->items[0]));
    index->size--;
    return CEDAR_OK;
}

void cedar_index_destroy(cedar_index *index) {
    size_t i;
    for (i = 0; i < index->size; ++i) {
        free(index->items[i].key);
        free(index->items[i].value);
    }
    free(index->items);
    memset(index, 0, sizeof(*index));
}
