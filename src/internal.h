#ifndef CEDAR_INTERNAL_H
#define CEDAR_INTERNAL_H

#include "cedar/cedar.h"
#include <stdio.h>
#include <stdint.h>

#define CEDAR_WAL_MAGIC UINT32_C(0x43444231)
#define CEDAR_WAL_VERSION UINT16_C(1)
#define CEDAR_OP_PUT UINT16_C(1)
#define CEDAR_OP_DELETE UINT16_C(2)
#define CEDAR_HEADER_SIZE 32U

typedef struct cedar_entry {
    unsigned char *key;
    size_t key_size;
    unsigned char *value;
    size_t value_size;
} cedar_entry;

typedef struct cedar_index {
    cedar_entry *items;
    size_t size;
    size_t capacity;
} cedar_index;

typedef struct cedar_prepared_entry {
    unsigned char *key;
    unsigned char *value;
    size_t key_size;
    size_t value_size;
} cedar_prepared_entry;

struct cedar_db {
    FILE *wal;
    FILE *lock_stream;
    char *path;
    char *lock_path;
    cedar_options options;
    cedar_index index;
    cedar_stats stats;
    int read_only;
    int wal_locked;
};

uint32_t cedar_crc32(const void *data, size_t size);
int cedar_key_compare(const void *a, size_t as, const void *b, size_t bs);
size_t cedar_index_lower_bound(const cedar_index *index, cedar_slice key, int *found);
cedar_status cedar_index_set(cedar_index *index, cedar_slice key, cedar_slice value);
cedar_status cedar_index_prepare_set(cedar_index *index, cedar_slice key,
                                     cedar_slice value, cedar_prepared_entry *prepared);
void cedar_index_apply_set(cedar_index *index, cedar_prepared_entry *prepared);
void cedar_index_discard_prepared(cedar_prepared_entry *prepared);
cedar_status cedar_index_remove(cedar_index *index, cedar_slice key);
void cedar_index_destroy(cedar_index *index);

cedar_status cedar_wal_append(cedar_db *db, uint16_t operation,
                              cedar_slice key, cedar_slice value);
cedar_status cedar_wal_recover(cedar_db *db);

static inline uint16_t cedar_read_u16(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline uint32_t cedar_read_u32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t cedar_read_u64(const unsigned char *p) {
    return (uint64_t)cedar_read_u32(p) | ((uint64_t)cedar_read_u32(p + 4) << 32);
}
static inline void cedar_write_u16(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v & 0xffU); p[1] = (unsigned char)(v >> 8);
}
static inline void cedar_write_u32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}
static inline void cedar_write_u64(unsigned char *p, uint64_t v) {
    cedar_write_u32(p, (uint32_t)v); cedar_write_u32(p + 4, (uint32_t)(v >> 32));
}
#endif

/* Shared WAL codec used by recovery, verification and compaction. */
cedar_status cedar_wal_write_record(FILE *file, uint64_t sequence,
                                    uint16_t operation, cedar_slice key,
                                    cedar_slice value);
int cedar_path_equal(const char *left, const char *right);
cedar_status cedar_lock_handle(FILE *file, int read_only);
void cedar_unlock_handle(FILE *file);
