#include "cedar/cedar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int decode_hex(const char *text, unsigned char **out, size_t *out_size) {
    size_t length = strlen(text), i;
    unsigned char *bytes;
    if ((length & 1U) != 0) return 0;
    bytes = length == 0 ? NULL : (unsigned char *)malloc(length / 2U);
    if (length != 0 && bytes == NULL) return 0;
    for (i = 0; i < length; i += 2U) {
        int high = hex_value(text[i]);
        int low = hex_value(text[i + 1U]);
        if (high < 0 || low < 0) { free(bytes); return 0; }
        bytes[i / 2U] = (unsigned char)((high << 4) | low);
    }
    *out = bytes;
    *out_size = length / 2U;
    return 1;
}

static void print_hex(cedar_slice bytes) {
    size_t i;
    for (i = 0; i < bytes.size; ++i)
        printf("%02x", ((const unsigned char *)bytes.data)[i]);
    putchar('\n');
}

static void usage(const char *program) {
    fprintf(stderr,
        "Usage:\n"
        "  %s put DB KEY VALUE\n"
        "  %s get DB KEY\n"
        "  %s delete DB KEY\n"
        "  %s stats DB\n"
        "  %s check DB\n"
        "  %s scan DB [LOWER] [UPPER]\n"
        "  %s compact DB\n"
        "  %s verify DB\n"
        "  %s backup DB DESTINATION\n"
        "  %s snapshot DB DESTINATION\n"
        "  %s put-hex DB KEYHEX VALUEHEX\n"
        "  %s get-hex DB KEYHEX\n"
        "  %s count DB\n"
        "  %s analyze DB\n",
        program, program, program, program, program, program,
        program, program, program, program, program, program, program, program);
}

static cedar_slice text_slice(const char *text) {
    cedar_slice slice = {text, strlen(text)};
    return slice;
}

static int print_entry(cedar_slice key, cedar_slice value, void *context) {
    (void)context;
    printf("%.*s\t%.*s\n", (int)key.size, (const char *)key.data,
           (int)value.size, (const char *)value.data);
    return 0;
}

static int kv_main(int argc, char **argv) {
    cedar_options options;
    cedar_db *db = NULL;
    cedar_status status;
    const char *command;
    if (argc < 3) { usage(argv[0]); return 2; }
    command = argv[1];
    cedar_options_init(&options);
    status = cedar_open(argv[2], &options, &db);
    if (status != CEDAR_OK) {
        fprintf(stderr, "open: %s\n", cedar_status_string(status));
        return 1;
    }
    if (strcmp(command, "put") == 0 && argc == 5) {
        status = cedar_put(db, text_slice(argv[3]), text_slice(argv[4]));
    } else if (strcmp(command, "get") == 0 && argc == 4) {
        size_t size = 0;
        status = cedar_get(db, text_slice(argv[3]), NULL, &size);
        if (status == CEDAR_OK) {
            char *value = (char *)malloc(size + 1U);
            if (value == NULL) status = CEDAR_OUT_OF_MEMORY;
            else {
                size_t capacity = size;
                status = cedar_get(db, text_slice(argv[3]), value, &capacity);
                if (status == CEDAR_OK) { value[capacity] = '\0'; puts(value); }
                free(value);
            }
        }
    } else if (strcmp(command, "delete") == 0 && argc == 4) {
        status = cedar_delete(db, text_slice(argv[3]));
    } else if (strcmp(command, "stats") == 0 && argc == 3) {
        cedar_stats stats;
        status = cedar_get_stats(db, &stats);
        if (status == CEDAR_OK)
            printf("records=%llu puts=%llu deletes=%llu sequence=%llu\n",
                   (unsigned long long)stats.records,
                   (unsigned long long)stats.puts,
                   (unsigned long long)stats.deletes,
                   (unsigned long long)stats.sequence);
    } else if (strcmp(command, "check") == 0 && argc == 3) {
        cedar_integrity_report report;
        status = cedar_verify(db, &report);
        if (status == CEDAR_OK)
            printf("OK: %llu WAL records, %llu live records, %llu bytes\n",
                   (unsigned long long)report.records_checked,
                   (unsigned long long)report.live_records,
                   (unsigned long long)report.bytes_checked);
    } else if (strcmp(command, "scan") == 0 && argc >= 3 && argc <= 5) {
        cedar_slice lower = argc >= 4 ? text_slice(argv[3]) : (cedar_slice){NULL, 0};
        cedar_slice upper = argc >= 5 ? text_slice(argv[4]) : (cedar_slice){NULL, 0};
        status = cedar_scan(db, lower, upper, print_entry, NULL);
    } else if (strcmp(command, "compact") == 0 && argc == 3) {
        status = cedar_compact(db);
    } else if (strcmp(command, "verify") == 0 && argc == 3) {
        cedar_integrity_report report;
        status = cedar_verify(db, &report);
        if (status == CEDAR_OK)
            printf("verified=%llu bytes=%llu sequence=%llu live=%llu\n",
                   (unsigned long long)report.records_checked,
                   (unsigned long long)report.bytes_checked,
                   (unsigned long long)report.last_sequence,
                   (unsigned long long)report.live_records);
    } else if (strcmp(command, "backup") == 0 && argc == 4) {
        status = cedar_backup(db, argv[3]);
    } else if (strcmp(command, "snapshot") == 0 && argc == 4) {
        status = cedar_snapshot_export(db, argv[3]);
    } else if (strcmp(command, "put-hex") == 0 && argc == 5) {
        unsigned char *key_data = NULL, *value_data = NULL;
        size_t key_size = 0, value_size = 0;
        if (!decode_hex(argv[3], &key_data, &key_size) ||
            !decode_hex(argv[4], &value_data, &value_size)) status = CEDAR_INVALID_ARGUMENT;
        else status = cedar_put(db, (cedar_slice){key_data, key_size},
                                (cedar_slice){value_data, value_size});
        free(key_data); free(value_data);
    } else if (strcmp(command, "get-hex") == 0 && argc == 4) {
        unsigned char *key_data = NULL;
        size_t key_size = 0, value_size = 0;
        void *value_data = NULL;
        if (!decode_hex(argv[3], &key_data, &key_size)) status = CEDAR_INVALID_ARGUMENT;
        else {
            status = cedar_get_alloc(db, (cedar_slice){key_data, key_size},
                                     &value_data, &value_size);
            if (status == CEDAR_OK) print_hex((cedar_slice){value_data, value_size});
        }
        free(key_data); cedar_free(value_data);
    } else if (strcmp(command, "count") == 0 && argc == 3) {
        uint64_t count = 0;
        status = cedar_count(db, &count);
        if (status == CEDAR_OK) printf("%llu\n", (unsigned long long)count);
    } else if (strcmp(command, "analyze") == 0 && argc == 3) {
        cedar_analysis_report report;
        status = cedar_analyze(db, &report);
        if (status == CEDAR_OK)
            printf("records=%llu key_bytes=%llu value_bytes=%llu estimated_memory=%llu\n",
                   (unsigned long long)report.records,
                   (unsigned long long)report.key_bytes,
                   (unsigned long long)report.value_bytes,
                   (unsigned long long)report.estimated_index_bytes);
    } else {
        usage(argv[0]);
        cedar_close(db);
        return 2;
    }
    cedar_close(db);
    if (status != CEDAR_OK) {
        fprintf(stderr, "%s\n", cedar_status_string(status));
        return 1;
    }
    return 0;
}

int cedar_sql_shell(const char *path);

int main(int argc, char **argv) {
    if (argc == 1) return cedar_sql_shell("cedar.db");
    if (strcmp(argv[1], "sql") == 0) {
        if (argc > 3) { fprintf(stderr, "Usage: %s sql [DATABASE_FILE]\n", argv[0]); return 2; }
        return cedar_sql_shell(argc == 3 ? argv[2] : "cedar.db");
    }
    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0) {
        puts("CedarDB 0.8.0 (native SQL + embedded WAL engine)");
        return 0;
    }
    return kv_main(argc, argv);
}
