#include "internal.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

int cedar_path_equal(const char *left, const char *right) {
    char a[4096], b[4096];
    struct stat left_stat, right_stat;
    if (left == NULL || right == NULL) return 0;
    if (stat(left, &left_stat) == 0 && stat(right, &right_stat) == 0 &&
        left_stat.st_dev == right_stat.st_dev && left_stat.st_ino == right_stat.st_ino)
        return 1;
    if (realpath(left, a) != NULL && realpath(right, b) != NULL)
        return strcmp(a, b) == 0;
    return strcmp(left, right) == 0;
}

static cedar_status copy_stream(FILE *source, FILE *destination) {
    unsigned char buffer[32768];
    for (;;) {
        size_t count = fread(buffer, 1, sizeof(buffer), source);
        if (count != 0 && fwrite(buffer, 1, count, destination) != count)
            return CEDAR_IO_ERROR;
        if (count < sizeof(buffer)) {
            if (ferror(source)) return CEDAR_IO_ERROR;
            break;
        }
    }
    return CEDAR_OK;
}

cedar_status cedar_backup(cedar_db *db, const char *destination) {
    FILE *target;
    cedar_status status;
    char *temporary;
    size_t destination_size;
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
    target = fopen(temporary, "wb");
    if (target == NULL) { free(temporary); return CEDAR_IO_ERROR; }
    if (fseek(db->wal, 0, SEEK_SET) != 0) status = CEDAR_IO_ERROR;
    else status = copy_stream(db->wal, target);
    if (status == CEDAR_OK && fflush(target) != 0) status = CEDAR_IO_ERROR;
    if (status == CEDAR_OK && fsync(fileno(target)) != 0) status = CEDAR_IO_ERROR;
    if (fclose(target) != 0 && status == CEDAR_OK) status = CEDAR_IO_ERROR;
    if (status == CEDAR_OK && rename(temporary, destination) != 0)
        status = CEDAR_IO_ERROR;
    if (status != CEDAR_OK) (void)unlink(temporary);
    free(temporary);
    clearerr(db->wal);
    if (fseek(db->wal, 0, SEEK_END) != 0 && status == CEDAR_OK)
        status = CEDAR_IO_ERROR;
    return status;
}

cedar_status cedar_compact(cedar_db *db) {
    char *temporary;
    size_t path_size;
    FILE *output;
    size_t i;
    cedar_status status = CEDAR_OK;
    uint64_t sequence = 0;
    if (db == NULL) return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_INVALID_ARGUMENT;
    path_size = strlen(db->path);
    if (path_size > SIZE_MAX - 48U) return CEDAR_LIMIT_EXCEEDED;
    temporary = (char *)malloc(path_size + 48U);
    if (temporary == NULL) return CEDAR_OUT_OF_MEMORY;
    (void)snprintf(temporary, path_size + 48U, "%s.compact.%ld", db->path,
                   (long)getpid());
    output = fopen(temporary, "wb");
    if (output == NULL) { free(temporary); return CEDAR_IO_ERROR; }
    for (i = 0; i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        cedar_slice key = {entry->key, entry->key_size};
        cedar_slice value = {entry->value, entry->value_size};
        status = cedar_wal_write_record(output, ++sequence, CEDAR_OP_PUT,
                                         key, value);
        if (status != CEDAR_OK) break;
    }
    if (status == CEDAR_OK && fflush(output) != 0) status = CEDAR_IO_ERROR;
    if (status == CEDAR_OK && fsync(fileno(output)) != 0) status = CEDAR_IO_ERROR;
    if (fclose(output) != 0 && status == CEDAR_OK) status = CEDAR_IO_ERROR;
    if (status != CEDAR_OK) { (void)unlink(temporary); free(temporary); return status; }
    {
        int close_result = fclose(db->wal);
        db->wal = NULL;
        db->wal_locked = 0;
        if (close_result != 0) {
            (void)unlink(temporary);
            free(temporary);
            return CEDAR_IO_ERROR;
        }
    }
    if (rename(temporary, db->path) != 0) {
        db->wal = fopen(db->path, "r+b");
        db->wal_locked = 0;
        if (db->wal != NULL) {
            status = cedar_lock_handle(db->wal, 0);
            if (status == CEDAR_OK) db->wal_locked = 1;
            else { fclose(db->wal); db->wal = NULL; }
        }
        (void)unlink(temporary);
        free(temporary);
        return CEDAR_IO_ERROR;
    }
    free(temporary);
    db->wal = fopen(db->path, "r+b");
    if (db->wal == NULL) return CEDAR_IO_ERROR;
    status = cedar_lock_handle(db->wal, 0);
    if (status != CEDAR_OK) { fclose(db->wal); db->wal = NULL; return status; }
    db->wal_locked = 1;
    db->stats.sequence = sequence;
    db->stats.puts = sequence;
    db->stats.deletes = 0;
    db->stats.bytes_written = 0;
    return CEDAR_OK;
}

cedar_status cedar_verify(cedar_db *db, cedar_integrity_report *report) {
    unsigned char header[CEDAR_HEADER_SIZE];
    off_t valid_end = 0;
    uint64_t last_sequence = 0;
    uint64_t checked = 0;
    uint64_t bytes = 0;
    size_t i;
    cedar_index replay;
    cedar_status replay_status = CEDAR_OK;
    if (db == NULL || report == NULL) return CEDAR_INVALID_ARGUMENT;
    memset(report, 0, sizeof(*report));
    memset(&replay, 0, sizeof(replay));
    for (i = 0; i < db->index.size; ++i) {
        cedar_entry *entry = &db->index.items[i];
        if (entry->key == NULL || entry->key_size == 0 ||
            entry->key_size > db->options.max_key_size ||
            entry->value_size > db->options.max_value_size ||
            (entry->value_size != 0 && entry->value == NULL)) return CEDAR_CORRUPT;
        if (i != 0 && cedar_key_compare(db->index.items[i - 1].key,
            db->index.items[i - 1].key_size, entry->key, entry->key_size) >= 0)
            return CEDAR_CORRUPT;
    }
    if (fseek(db->wal, 0, SEEK_SET) != 0) return CEDAR_IO_ERROR;
    for (;;) {
        size_t got = fread(header, 1, sizeof(header), db->wal);
        uint32_t key_size, value_size;
        uint16_t op;
        uint64_t sequence;
        size_t payload_size;
        unsigned char *payload;
        if (got == 0 && feof(db->wal)) break;
        if (got != sizeof(header)) { clearerr(db->wal); replay_status = CEDAR_CORRUPT; break; }
        if (cedar_read_u32(header) != CEDAR_WAL_MAGIC ||
            cedar_read_u16(header + 4) != CEDAR_WAL_VERSION ||
            cedar_read_u32(header + 28) != cedar_crc32(header, 28U))
            { replay_status = CEDAR_CORRUPT; break; }
        op = cedar_read_u16(header + 6);
        key_size = cedar_read_u32(header + 8);
        value_size = cedar_read_u32(header + 12);
        sequence = cedar_read_u64(header + 16);
        if ((op != CEDAR_OP_PUT && op != CEDAR_OP_DELETE) || key_size == 0 ||
            key_size > db->options.max_key_size ||
            value_size > db->options.max_value_size ||
            (op == CEDAR_OP_DELETE && value_size != 0) ||
            sequence <= last_sequence) { replay_status = CEDAR_CORRUPT; break; }
        payload_size = (size_t)key_size + (size_t)value_size;
        if (payload_size < key_size) { replay_status = CEDAR_CORRUPT; break; }
        payload = (unsigned char *)malloc(payload_size);
        if (payload == NULL) { replay_status = CEDAR_OUT_OF_MEMORY; break; }
        if (fread(payload, 1, payload_size, db->wal) != payload_size) {
            free(payload); clearerr(db->wal); replay_status = CEDAR_CORRUPT; break;
        }
        if (cedar_crc32(payload, payload_size) != cedar_read_u32(header + 24)) {
            free(payload); replay_status = CEDAR_CORRUPT; break;
        }
        {
            cedar_slice key = {payload, key_size};
            cedar_slice value = {payload + key_size, value_size};
            if (op == CEDAR_OP_PUT)
                replay_status = cedar_index_set(&replay, key, value);
            else {
                replay_status = cedar_index_remove(&replay, key);
                if (replay_status == CEDAR_NOT_FOUND) replay_status = CEDAR_OK;
            }
        }
        free(payload);
        if (replay_status != CEDAR_OK) break;
        last_sequence = sequence;
        checked++;
        bytes += (uint64_t)sizeof(header) + (uint64_t)payload_size;
        valid_end = ftello(db->wal);
        if (valid_end < 0) {
            cedar_index_destroy(&replay);
            return CEDAR_IO_ERROR;
        }
    }
    clearerr(db->wal);
    if (fseek(db->wal, 0, SEEK_END) != 0) {
        cedar_index_destroy(&replay);
        return CEDAR_IO_ERROR;
    }
    if (replay_status != CEDAR_OK || (uint64_t)last_sequence != db->stats.sequence ||
        replay.size != db->index.size) {
        cedar_index_destroy(&replay);
        return replay_status == CEDAR_OK ? CEDAR_CORRUPT : replay_status;
    }
    for (i = 0; i < replay.size; ++i) {
        cedar_entry *a = &replay.items[i];
        cedar_entry *b = &db->index.items[i];
        if (a->key_size != b->key_size || a->value_size != b->value_size ||
            memcmp(a->key, b->key, a->key_size) != 0 ||
            (a->value_size != 0 && memcmp(a->value, b->value, a->value_size) != 0)) {
            cedar_index_destroy(&replay);
            return CEDAR_CORRUPT;
        }
    }
    cedar_index_destroy(&replay);
    report->records_checked = checked;
    report->bytes_checked = bytes;
    report->last_sequence = last_sequence;
    report->live_records = (uint64_t)db->index.size;
    (void)valid_end;
    return CEDAR_OK;
}


cedar_status cedar_checkpoint(cedar_db *db, const char *snapshot_path) {
    cedar_status status;
    if (db == NULL || snapshot_path == NULL) return CEDAR_INVALID_ARGUMENT;
    if (db->read_only) return CEDAR_INVALID_ARGUMENT;
    status = cedar_snapshot_export(db, snapshot_path);
    if (status != CEDAR_OK) return status;
    return cedar_compact(db);
}
