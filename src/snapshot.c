#include "internal.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SNAPSHOT_HEADER_SIZE 24U
#define SNAPSHOT_MAGIC UINT64_C(0x3150414e53444243)
#define SNAPSHOT_VERSION UINT32_C(1)

static cedar_status write_exact(FILE *file, const void *data, size_t size) {
    if (size != 0 && fwrite(data, 1, size, file) != size) return CEDAR_IO_ERROR;
    return CEDAR_OK;
}

static cedar_status read_exact(FILE *file, void *data, size_t size) {
    if (size != 0 && fread(data, 1, size, file) != size) return CEDAR_CORRUPT;
    return CEDAR_OK;
}

cedar_status cedar_snapshot_export(cedar_db *db, const char *destination) {
    FILE *file;
    unsigned char header[SNAPSHOT_HEADER_SIZE];
    size_t i, destination_size;
    char *temporary;
    cedar_status status;
    if (db == NULL || destination == NULL || destination[0] == '\0')
        return CEDAR_INVALID_ARGUMENT;
    if (cedar_path_equal(db->path, destination)) return CEDAR_INVALID_ARGUMENT;
    status = cedar_sync(db);
    if (status != CEDAR_OK) return status;
    destination_size = strlen(destination);
    if (destination_size > SIZE_MAX - 48U) return CEDAR_LIMIT_EXCEEDED;
    temporary = (char *)malloc(destination_size + 48U);
    if (temporary == NULL) return CEDAR_OUT_OF_MEMORY;
    (void)snprintf(temporary, destination_size + 48U, "%s.tmp.%ld", destination,
                   (long)getpid());
    file = fopen(temporary, "wb");
    if (file == NULL) { free(temporary); return CEDAR_IO_ERROR; }
    memset(header, 0, sizeof(header));
    cedar_write_u64(header, SNAPSHOT_MAGIC);
    cedar_write_u32(header + 8, SNAPSHOT_VERSION);
    cedar_write_u64(header + 12, (uint64_t)db->index.size);
    cedar_write_u32(header + 20, cedar_crc32(header, 20U));
    status = write_exact(file, header, sizeof(header));
    for (i = 0; status == CEDAR_OK && i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        unsigned char record_header[8];
        uint32_t crc;
        cedar_write_u32(record_header, (uint32_t)entry->key_size);
        cedar_write_u32(record_header + 4, (uint32_t)entry->value_size);
        /* The record checksum covers a canonical size header and both byte strings. */
        {
            size_t total = sizeof(record_header) + entry->key_size + entry->value_size;
            unsigned char *material = (unsigned char *)malloc(total);
            unsigned char checksum[4];
            if (material == NULL) { status = CEDAR_OUT_OF_MEMORY; break; }
            memcpy(material, record_header, sizeof(record_header));
            memcpy(material + sizeof(record_header), entry->key, entry->key_size);
            if (entry->value_size != 0)
                memcpy(material + sizeof(record_header) + entry->key_size,
                       entry->value, entry->value_size);
            crc = cedar_crc32(material, total);
            free(material);
            cedar_write_u32(checksum, crc);
            status = write_exact(file, record_header, sizeof(record_header));
            if (status == CEDAR_OK)
                status = write_exact(file, entry->key, entry->key_size);
            if (status == CEDAR_OK)
                status = write_exact(file, entry->value, entry->value_size);
            if (status == CEDAR_OK) status = write_exact(file, checksum, sizeof(checksum));
        }
    }
    if (status == CEDAR_OK && fflush(file) != 0) status = CEDAR_IO_ERROR;
    if (status == CEDAR_OK && fsync(fileno(file)) != 0) status = CEDAR_IO_ERROR;
    if (fclose(file) != 0 && status == CEDAR_OK) status = CEDAR_IO_ERROR;
    if (status == CEDAR_OK && rename(temporary, destination) != 0)
        status = CEDAR_IO_ERROR;
    if (status != CEDAR_OK) (void)unlink(temporary);
    free(temporary);
    return status;
}

cedar_status cedar_snapshot_restore(const char *snapshot_path,
                                     const char *database_path,
                                     const cedar_options *options) {
    FILE *file;
    unsigned char header[SNAPSHOT_HEADER_SIZE];
    cedar_options defaults;
    cedar_db *db = NULL;
    uint64_t count, i;
    unsigned char *previous_key = NULL;
    size_t previous_key_size = 0;
    cedar_status status;
    if (snapshot_path == NULL || database_path == NULL ||
        snapshot_path[0] == '\0' || database_path[0] == '\0' ||
        cedar_path_equal(snapshot_path, database_path)) return CEDAR_INVALID_ARGUMENT;
    if (access(database_path, F_OK) == 0) return CEDAR_INVALID_ARGUMENT;
    file = fopen(snapshot_path, "rb");
    if (file == NULL) return CEDAR_IO_ERROR;
    status = read_exact(file, header, sizeof(header));
    if (status != CEDAR_OK || cedar_read_u64(header) != SNAPSHOT_MAGIC ||
        cedar_read_u32(header + 8) != SNAPSHOT_VERSION ||
        cedar_read_u32(header + 20) != cedar_crc32(header, 20U)) {
        fclose(file);
        return CEDAR_CORRUPT;
    }
    count = cedar_read_u64(header + 12);
    cedar_options_init(&defaults);
    if (options != NULL) defaults = *options;
    defaults.create_if_missing = 1;
    defaults.read_only = 0;
    status = cedar_open(database_path, &defaults, &db);
    if (status != CEDAR_OK) { fclose(file); return status; }
    for (i = 0; i < count; ++i) {
        unsigned char record_header[8], checksum[4];
        uint32_t key_size, value_size;
        size_t total;
        unsigned char *material;
        cedar_slice key, value;
        status = read_exact(file, record_header, sizeof(record_header));
        if (status != CEDAR_OK) break;
        key_size = cedar_read_u32(record_header);
        value_size = cedar_read_u32(record_header + 4);
        if (key_size == 0 || key_size > defaults.max_key_size ||
            value_size > defaults.max_value_size ||
            (size_t)key_size > SIZE_MAX - (size_t)value_size - sizeof(record_header)) {
            status = CEDAR_CORRUPT;
            break;
        }
        total = sizeof(record_header) + (size_t)key_size + (size_t)value_size;
        material = (unsigned char *)malloc(total);
        if (material == NULL) { status = CEDAR_OUT_OF_MEMORY; break; }
        memcpy(material, record_header, sizeof(record_header));
        status = read_exact(file, material + sizeof(record_header),
                            (size_t)key_size + (size_t)value_size);
        if (status == CEDAR_OK) status = read_exact(file, checksum, sizeof(checksum));
        if (status == CEDAR_OK && cedar_read_u32(checksum) != cedar_crc32(material, total))
            status = CEDAR_CORRUPT;
        if (status == CEDAR_OK) {
            key.data = material + sizeof(record_header);
            key.size = key_size;
            value.data = (const unsigned char *)key.data + key_size;
            value.size = value_size;
            if (previous_key != NULL &&
                cedar_key_compare(previous_key, previous_key_size,
                                  key.data, key.size) >= 0) {
                status = CEDAR_CORRUPT;
            } else {
                unsigned char *next_key = (unsigned char *)malloc(key.size);
                if (next_key == NULL) status = CEDAR_OUT_OF_MEMORY;
                else {
                    memcpy(next_key, key.data, key.size);
                    free(previous_key);
                    previous_key = next_key;
                    previous_key_size = key.size;
                    status = cedar_put(db, key, value);
                }
            }
        }
        free(material);
        if (status != CEDAR_OK) break;
    }
    if (status == CEDAR_OK) {
        int extra = fgetc(file);
        if (extra != EOF || ferror(file)) status = CEDAR_CORRUPT;
    }
    fclose(file);
    free(previous_key);
    cedar_close(db);
    if (status != CEDAR_OK) (void)unlink(database_path);
    return status;
}
