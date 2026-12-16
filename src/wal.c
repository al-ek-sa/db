#include "internal.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>

static cedar_status write_all(FILE *file, const unsigned char *data, size_t size) {
    if (size != 0 && fwrite(data, 1, size, file) != size) return CEDAR_IO_ERROR;
    return CEDAR_OK;
}

cedar_status cedar_wal_append(cedar_db *db, uint16_t operation,
                              cedar_slice key, cedar_slice value) {
    unsigned char header[CEDAR_HEADER_SIZE];
    unsigned char *payload;
    size_t payload_size;
    uint32_t crc;
    off_t old_end = -1;
    cedar_status status;
    if (db->stats.sequence == UINT64_MAX) return CEDAR_LIMIT_EXCEEDED;
    if (key.size > SIZE_MAX - value.size) return CEDAR_LIMIT_EXCEEDED;
    payload_size = key.size + value.size;
    if (payload_size > SIZE_MAX - sizeof(header)) return CEDAR_LIMIT_EXCEEDED;
    payload = payload_size == 0 ? NULL : (unsigned char *)malloc(payload_size);
    if (payload_size != 0 && payload == NULL) return CEDAR_OUT_OF_MEMORY;
    if (key.size != 0) memcpy(payload, key.data, key.size);
    if (value.size != 0) memcpy(payload + key.size, value.data, value.size);

    memset(header, 0, sizeof(header));
    cedar_write_u32(header, CEDAR_WAL_MAGIC);
    cedar_write_u16(header + 4, CEDAR_WAL_VERSION);
    cedar_write_u16(header + 6, operation);
    cedar_write_u32(header + 8, (uint32_t)key.size);
    cedar_write_u32(header + 12, (uint32_t)value.size);
    cedar_write_u64(header + 16, db->stats.sequence + 1U);
    crc = cedar_crc32(payload, payload_size);
    cedar_write_u32(header + 24, crc);
    cedar_write_u32(header + 28, cedar_crc32(header, 28U));

    if (fseeko(db->wal, 0, SEEK_END) != 0) status = CEDAR_IO_ERROR;
    else if ((old_end = ftello(db->wal)) < 0) status = CEDAR_IO_ERROR;
    else {
        status = write_all(db->wal, header, sizeof(header));
        if (status == CEDAR_OK) status = write_all(db->wal, payload, payload_size);
        if (status == CEDAR_OK && db->options.sync_on_write && fflush(db->wal) != 0)
            status = CEDAR_IO_ERROR;
        if (status == CEDAR_OK && db->options.sync_on_write && fsync(fileno(db->wal)) != 0)
            status = CEDAR_IO_ERROR;
    }
    if (status != CEDAR_OK && old_end >= 0) {
        clearerr(db->wal);
        (void)fflush(db->wal);
        (void)ftruncate(fileno(db->wal), old_end);
        (void)fseeko(db->wal, 0, SEEK_END);
        if (db->options.sync_on_write) (void)fsync(fileno(db->wal));
    }
    free(payload);
    if (status == CEDAR_OK) {
        db->stats.sequence++;
        db->stats.bytes_written += sizeof(header) + payload_size;
    }
    return status;
}

cedar_status cedar_wal_recover(cedar_db *db) {
    unsigned char header[CEDAR_HEADER_SIZE];
    off_t valid_end = 0;
    for (;;) {
        size_t got = fread(header, 1, sizeof(header), db->wal);
        uint32_t key_size, value_size, payload_crc;
        uint16_t version, operation;
        uint64_t sequence;
        size_t payload_size;
        unsigned char *payload;
        cedar_slice key, value;
        cedar_status status;
        if (got == 0 && feof(db->wal)) break;
        if (got != sizeof(header)) {
            clearerr(db->wal);
            if (!db->read_only && ftruncate(fileno(db->wal), valid_end) != 0)
                return CEDAR_IO_ERROR;
            break; /* incomplete tail is discarded for writable opens */
        }
        if (cedar_read_u32(header) != CEDAR_WAL_MAGIC ||
            cedar_read_u32(header + 28) != cedar_crc32(header, 28U))
            return CEDAR_CORRUPT;
        version = cedar_read_u16(header + 4);
        operation = cedar_read_u16(header + 6);
        key_size = cedar_read_u32(header + 8);
        value_size = cedar_read_u32(header + 12);
        sequence = cedar_read_u64(header + 16);
        payload_crc = cedar_read_u32(header + 24);
        if (version != CEDAR_WAL_VERSION ||
            (operation != CEDAR_OP_PUT && operation != CEDAR_OP_DELETE) ||
            key_size == 0 ||
            (operation == CEDAR_OP_DELETE && value_size != 0) ||
            sequence <= db->stats.sequence)
            return CEDAR_CORRUPT;
        payload_size = (size_t)key_size + (size_t)value_size;
        if (payload_size < key_size ||
            key_size > db->options.max_key_size ||
            value_size > db->options.max_value_size)
            return CEDAR_CORRUPT;
        payload = payload_size == 0 ? NULL : (unsigned char *)malloc(payload_size);
        if (payload_size != 0 && payload == NULL) return CEDAR_OUT_OF_MEMORY;
        if (payload_size != 0 && fread(payload, 1, payload_size, db->wal) != payload_size) {
            free(payload);
            clearerr(db->wal);
            if (!db->read_only && ftruncate(fileno(db->wal), valid_end) != 0)
                return CEDAR_IO_ERROR;
            break; /* incomplete tail is discarded for writable opens */
        }
        if (cedar_crc32(payload, payload_size) != payload_crc) {
            free(payload);
            return CEDAR_CORRUPT;
        }
        key.data = payload; key.size = key_size;
        value.data = payload == NULL ? NULL : payload + key_size;
        value.size = value_size;
        if (operation == CEDAR_OP_PUT)
            status = cedar_index_set(&db->index, key, value);
        else
            status = cedar_index_remove(&db->index, key);
        free(payload);
        if (operation == CEDAR_OP_DELETE && status == CEDAR_NOT_FOUND) status = CEDAR_OK;
        if (status != CEDAR_OK) return status;
        db->stats.sequence = sequence;
        {
            off_t current = ftello(db->wal);
            if (current < 0) return CEDAR_IO_ERROR;
            valid_end = current;
        }
        if (operation == CEDAR_OP_PUT) db->stats.puts++;
        else db->stats.deletes++;
    }
    db->stats.records = db->index.size;
    if (fseek(db->wal, 0, SEEK_END) != 0) return CEDAR_IO_ERROR;
    return CEDAR_OK;
}

cedar_status cedar_wal_write_record(FILE *file, uint64_t sequence,
                                    uint16_t operation, cedar_slice key,
                                    cedar_slice value) {
    unsigned char header[CEDAR_HEADER_SIZE];
    unsigned char *payload;
    size_t payload_size;
    if (file == NULL || key.data == NULL || key.size == 0 ||
        (value.size != 0 && value.data == NULL) ||
        (operation != CEDAR_OP_PUT && operation != CEDAR_OP_DELETE) ||
        (operation == CEDAR_OP_DELETE && value.size != 0) ||
        key.size > UINT32_MAX || value.size > UINT32_MAX)
        return CEDAR_INVALID_ARGUMENT;
    if (key.size > SIZE_MAX - value.size) return CEDAR_LIMIT_EXCEEDED;
    payload_size = key.size + value.size;
    payload = (unsigned char *)malloc(payload_size);
    if (payload == NULL) return CEDAR_OUT_OF_MEMORY;
    memcpy(payload, key.data, key.size);
    if (value.size != 0) memcpy(payload + key.size, value.data, value.size);
    memset(header, 0, sizeof(header));
    cedar_write_u32(header, CEDAR_WAL_MAGIC);
    cedar_write_u16(header + 4, CEDAR_WAL_VERSION);
    cedar_write_u16(header + 6, operation);
    cedar_write_u32(header + 8, (uint32_t)key.size);
    cedar_write_u32(header + 12, (uint32_t)value.size);
    cedar_write_u64(header + 16, sequence);
    cedar_write_u32(header + 24, cedar_crc32(payload, payload_size));
    cedar_write_u32(header + 28, cedar_crc32(header, 28U));
    if (fwrite(header, 1, sizeof(header), file) != sizeof(header) ||
        fwrite(payload, 1, payload_size, file) != payload_size) {
        free(payload);
        return CEDAR_IO_ERROR;
    }
    free(payload);
    return CEDAR_OK;
}
