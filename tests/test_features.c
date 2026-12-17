#include "cedar/cedar.h"
#include "cedar/codec.h"
#include "cedar/hash.h"
#include "cedar/record.h"
#include "cedar/bytes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

static cedar_slice str(const char *text) {
    cedar_slice value = {text, strlen(text)};
    return value;
}

struct collect_state { char keys[16][32]; size_t count; };
static int collect(cedar_slice key, cedar_slice value, void *context) {
    struct collect_state *state = (struct collect_state *)context;
    size_t n = key.size < sizeof(state->keys[0]) - 1U ? key.size : sizeof(state->keys[0]) - 1U;
    (void)value;
    assert(state->count < 16U);
    memcpy(state->keys[state->count], key.data, n);
    state->keys[state->count][n] = '\0';
    state->count++;
    return 0;
}

static void remove_files(void) {
    unlink("features.wal");
    unlink("features.backup");
    unlink("features.snapshot");
    unlink("features.restored");
    unlink("features.wal.lock");
    unlink("features.backup.lock");
    unlink("features.restored.lock");
    unlink("analysis.wal");
    unlink("analysis.wal.lock");
}

static void test_query_and_mutation(void) {
    cedar_options options;
    cedar_db *db = NULL;
    int exists = 0;
    uint64_t count = 0, deleted = 0, visited = 0;
    size_t completed = 0;
    struct collect_state state = {{{0}}, 0};
    cedar_kv pairs[] = {
        { {"p:a", 3}, {"A", 1} },
        { {"p:b", 3}, {"B", 1} },
        { {"q:a", 3}, {"C", 1} },
        { {"q:b", 3}, {"D", 1} }
    };
    cedar_slice keys[] = {{"p:a", 3}, {"p:b", 3}};
    remove_files();
    cedar_options_init(&options);
    assert(cedar_open("features.wal", &options, &db) == CEDAR_OK);
    assert(cedar_put_many(db, pairs, 4, &completed) == CEDAR_OK && completed == 4);
    assert(cedar_count(db, &count) == CEDAR_OK && count == 4);
    assert(cedar_exists(db, str("p:a"), &exists) == CEDAR_OK && exists == 1);
    assert(cedar_exists(db, str("missing"), &exists) == CEDAR_OK && exists == 0);
    assert(cedar_put_if_absent(db, str("p:a"), str("x")) == CEDAR_ALREADY_EXISTS);
    assert(cedar_put_if_absent(db, str("p:c"), str("C")) == CEDAR_OK);
    assert(cedar_compare_exchange(db, str("p:c"), str("bad"), str("new")) == CEDAR_CONFLICT);
    assert(cedar_compare_exchange(db, str("p:c"), str("C"), str("new")) == CEDAR_OK);
    assert(cedar_scan_prefix(db, str("p:"), collect, &state) == CEDAR_OK);
    assert(state.count == 3 && strcmp(state.keys[0], "p:a") == 0);
    memset(&state, 0, sizeof(state));
    assert(cedar_scan_reverse(db, str("p:a"), str("q:z"), collect, &state) == CEDAR_OK);
    assert(state.count == 5 && strcmp(state.keys[0], "q:b") == 0);
    memset(&state, 0, sizeof(state));
    assert(cedar_scan_page(db, str("p:a"), str("z"), 1, 2,
                           collect, &state, &visited) == CEDAR_OK);
    assert(visited == 2 && state.count == 2);
    assert(cedar_delete_many(db, keys, 2, &completed) == CEDAR_OK && completed == 2);
    assert(cedar_delete_range(db, str("q:a"), str("z"), &deleted) == CEDAR_OK);
    assert(deleted == 2);
    assert(cedar_count(db, &count) == CEDAR_OK && count == 1);
    cedar_close(db);
    unlink("features.wal");
}

static void test_snapshot_backup_compaction(void) {
    cedar_options options;
    cedar_db *db = NULL, *restored = NULL;
    cedar_integrity_report report;
    char value[16];
    size_t size;
    remove_files();
    cedar_options_init(&options);
    assert(cedar_open("features.wal", &options, &db) == CEDAR_OK);
    assert(cedar_put(db, str("one"), str("first")) == CEDAR_OK);
    assert(cedar_put(db, str("two"), str("second")) == CEDAR_OK);
    assert(cedar_delete(db, str("one")) == CEDAR_OK);
    assert(cedar_verify(db, &report) == CEDAR_OK);
    assert(report.records_checked == 3 && report.live_records == 1);
    assert(cedar_backup(db, "features.backup") == CEDAR_OK);
    assert(cedar_snapshot_export(db, "features.snapshot") == CEDAR_OK);
    assert(cedar_snapshot_restore("features.snapshot", "features.restored", &options) == CEDAR_OK);
    assert(cedar_open("features.restored", &options, &restored) == CEDAR_OK);
    size = sizeof(value);
    assert(cedar_get(restored, str("two"), value, &size) == CEDAR_OK);
    assert(size == 6 && memcmp(value, "second", 6) == 0);
    cedar_close(restored);
    assert(cedar_compact(db) == CEDAR_OK);
    assert(cedar_verify(db, &report) == CEDAR_OK);
    assert(report.records_checked == 1 && report.live_records == 1);
    cedar_close(db);
    options.read_only = 1;
    assert(cedar_open("features.restored", &options, &restored) == CEDAR_OK);
    size = sizeof(value);
    assert(cedar_get(restored, str("two"), value, &size) == CEDAR_OK);
    assert(cedar_put(restored, str("blocked"), str("no")) == CEDAR_INVALID_ARGUMENT);
    cedar_close(restored);
    options.read_only = 0;
    assert(cedar_open("features.backup", &options, &restored) == CEDAR_OK);
    size = sizeof(value);
    assert(cedar_get(restored, str("two"), value, &size) == CEDAR_OK);
    cedar_close(restored);
    remove_files();
}

static void test_codec(void) {
    cedar_encoder encoder;
    cedar_decoder decoder;
    cedar_slice input, bytes;
    uint8_t u8;
    uint16_t u16;
    uint32_t u32;
    uint64_t u64, var;
    int64_t i64;
    double f64;
    cedar_encoder_init(&encoder, 1024);
    assert(cedar_encode_u8(&encoder, 0xa5U) == CEDAR_OK);
    assert(cedar_encode_u16(&encoder, 0x1234U) == CEDAR_OK);
    assert(cedar_encode_u32(&encoder, 0x12345678U) == CEDAR_OK);
    assert(cedar_encode_u64(&encoder, UINT64_C(0x1020304050607080)) == CEDAR_OK);
    assert(cedar_encode_i64(&encoder, INT64_C(-9000000000)) == CEDAR_OK);
    assert(cedar_encode_f64(&encoder, 3.141592653589793) == CEDAR_OK);
    assert(cedar_encode_varuint(&encoder, UINT64_MAX) == CEDAR_OK);
    assert(cedar_encode_bytes(&encoder, str("payload")) == CEDAR_OK);
    input = cedar_encoder_view(&encoder);
    cedar_decoder_init(&decoder, input);
    assert(cedar_decode_u8(&decoder, &u8) == CEDAR_OK && u8 == 0xa5U);
    assert(cedar_decode_u16(&decoder, &u16) == CEDAR_OK && u16 == 0x1234U);
    assert(cedar_decode_u32(&decoder, &u32) == CEDAR_OK && u32 == 0x12345678U);
    assert(cedar_decode_u64(&decoder, &u64) == CEDAR_OK && u64 == UINT64_C(0x1020304050607080));
    assert(cedar_decode_i64(&decoder, &i64) == CEDAR_OK && i64 == INT64_C(-9000000000));
    assert(cedar_decode_f64(&decoder, &f64) == CEDAR_OK && f64 > 3.14 && f64 < 3.15);
    assert(cedar_decode_varuint(&decoder, &var) == CEDAR_OK && var == UINT64_MAX);
    assert(cedar_decode_bytes(&decoder, &bytes) == CEDAR_OK);
    assert(bytes.size == 7 && memcmp(bytes.data, "payload", 7) == 0);
    assert(cedar_decoder_remaining(&decoder) == 0);
    assert(cedar_hash64(str("same")) == cedar_hash64(str("same")));
    assert(cedar_hash64(str("same")) != cedar_hash64(str("different")));
    cedar_encoder_reset(&encoder);
    assert(cedar_encode_u64(&encoder, 1) == CEDAR_OK);
    cedar_encoder_destroy(&encoder);
}


static void test_record_codec_and_bytes(void) {
    cedar_encoder encoder, projected_encoder;
    cedar_decoder decoder, projected_decoder;
    cedar_field fields[7];
    cedar_field *decoded = NULL, *projected = NULL;
    cedar_field selected;
    size_t decoded_count = 0, projected_count = 0;
    size_t projection[] = {1, 6};
    cedar_slice row;
    int comparison = 0;
    char hex[64];
    size_t hex_size = sizeof(hex);
    void *binary = NULL;
    size_t binary_size = 0;
    size_t prefix_size = 8;
    unsigned char prefix_out[8];
    uint64_t number = 0;
    int64_t signed_number = 0;
    char number_text[32];
    size_t number_capacity = sizeof(number_text);
    cedar_encoder_init(&encoder, 4096);
    memset(fields, 0, sizeof(fields));
    fields[0].type = CEDAR_FIELD_NULL;
    fields[1].type = CEDAR_FIELD_BOOL; fields[1].value.boolean = 1;
    fields[2].type = CEDAR_FIELD_INT64; fields[2].value.integer = INT64_MIN;
    fields[3].type = CEDAR_FIELD_UINT64; fields[3].value.unsigned_integer = UINT64_MAX;
    fields[4].type = CEDAR_FIELD_FLOAT64; fields[4].value.real = 2.5;
    fields[5].type = CEDAR_FIELD_BYTES; fields[5].value.bytes = str("\0binary");
    fields[5].value.bytes.size = 7;
    fields[6].type = CEDAR_FIELD_STRING; fields[6].value.bytes = str("cedar");
    assert(cedar_row_encode(&encoder, fields, 7) == CEDAR_OK);
    row = cedar_encoder_view(&encoder);
    cedar_decoder_init(&decoder, row);
    assert(cedar_row_decode(&decoder, &decoded, &decoded_count) == CEDAR_OK);
    assert(decoded_count == 7);
    assert(decoded[0].type == CEDAR_FIELD_NULL);
    assert(decoded[1].value.boolean == 1);
    assert(decoded[2].value.integer == INT64_MIN);
    assert(decoded[3].value.unsigned_integer == UINT64_MAX);
    assert(decoded[4].value.real == 2.5);
    assert(decoded[5].value.bytes.size == 7);
    assert(decoded[6].value.bytes.size == 5);
    assert(cedar_field_compare(&fields[2], &decoded[2], &comparison) && comparison == 0);
    assert(cedar_row_validate(row) == CEDAR_OK);
    assert(cedar_row_field_at(row, 6, &selected) == CEDAR_OK);
    assert(selected.type == CEDAR_FIELD_STRING && selected.value.bytes.size == 5);
    assert(cedar_row_compare(row, row, &comparison) == CEDAR_OK && comparison == 0);
    cedar_encoder_init(&projected_encoder, 256);
    assert(cedar_row_project(row, projection, 2, &projected_encoder) == CEDAR_OK);
    cedar_decoder_init(&projected_decoder, cedar_encoder_view(&projected_encoder));
    assert(cedar_row_decode(&projected_decoder, &projected, &projected_count) == CEDAR_OK);
    assert(projected_count == 2 && projected[0].type == CEDAR_FIELD_BOOL);
    assert(projected[1].type == CEDAR_FIELD_STRING);
    cedar_row_free(projected);
    cedar_encoder_destroy(&projected_encoder);
    cedar_row_free(decoded);
    cedar_encoder_destroy(&encoder);
    assert(cedar_hex_encode(str("abc"), hex, &hex_size) == CEDAR_OK);
    assert(strcmp(hex, "616263") == 0);
    assert(cedar_hex_decode(hex, &binary, &binary_size) == CEDAR_OK);
    assert(binary_size == 3 && memcmp(binary, "abc", 3) == 0);
    free(binary);
    assert(cedar_prefix_successor(str("ab\xff"), prefix_out, &prefix_size) == CEDAR_OK);
    assert(prefix_size == 2 && memcmp(prefix_out, "ac", 2) == 0);
    prefix_size = sizeof(prefix_out);
    assert(cedar_prefix_successor(str("\xff"), NULL, &prefix_size) == CEDAR_NOT_FOUND);
    assert(cedar_parse_u64("18446744073709551615", &number) == CEDAR_OK);
    assert(number == UINT64_MAX);
    assert(cedar_parse_i64("-9223372036854775808", &signed_number) == CEDAR_OK);
    assert(signed_number == INT64_MIN);
    assert(cedar_format_i64(INT64_MIN, number_text, &number_capacity) == CEDAR_OK);
    assert(strcmp(number_text, "-9223372036854775808") == 0);
}

static void test_analysis_and_counts(void) {
    cedar_options options;
    cedar_db *db = NULL;
    cedar_analysis_report analysis;
    cedar_db_info info;
    uint64_t count = 0;
    unlink("analysis.wal");
    cedar_options_init(&options);
    options.sync_on_write = 0;
    assert(cedar_open("analysis.wal", &options, &db) == CEDAR_OK);
    assert(cedar_put(db, str("a:1"), str("one")) == CEDAR_OK);
    assert(cedar_put(db, str("a:2"), str("")) == CEDAR_OK);
    assert(cedar_put(db, str("b:1"), str("three")) == CEDAR_OK);
    assert(cedar_count_range(db, str("a"), str("b"), &count) == CEDAR_OK && count == 2);
    assert(cedar_count_prefix(db, str("a:"), &count) == CEDAR_OK && count == 2);
    assert(cedar_analyze(db, &analysis) == CEDAR_OK);
    assert(analysis.records == 3 && analysis.empty_values == 1);
    assert(analysis.largest_key == 3 && analysis.largest_value == 5);
    assert(cedar_get_info(db, &info) == CEDAR_OK);
    assert(info.live_records == 3 && info.wal_bytes > 0);
    cedar_close(db);
    unlink("analysis.wal");
    unlink("analysis.wal.lock");
}

static void test_locking(void) {
    cedar_options options;
    cedar_db *db = NULL;
    pid_t child;
    int status;
    unlink("features.wal");
    cedar_options_init(&options);
    assert(cedar_open("features.wal", &options, &db) == CEDAR_OK);
    child = fork();
    assert(child >= 0);
    if (child == 0) {
        cedar_db *other = NULL;
        cedar_status result = cedar_open("features.wal", &options, &other);
        if (other != NULL) cedar_close(other);
        _exit(result == CEDAR_BUSY ? 0 : 1);
    }
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    cedar_close(db);
    unlink("features.wal");
    unlink("features.wal.lock");
}

int main(void) {
    test_query_and_mutation();
    test_snapshot_backup_compaction();
    test_codec();
    test_record_codec_and_bytes();
    test_analysis_and_counts();
    test_locking();
    puts("CedarDB feature tests: OK");
    return 0;
}
