#include "cedar/cedar.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

static cedar_slice s(const char *p) {
    cedar_slice x = {p, strlen(p)};
    return x;
}

static int count_rows(cedar_slice key, cedar_slice value, void *context) {
    size_t *count = (size_t *)context;
    (void)key; (void)value;
    (*count)++;
    return 0;
}

int main(void) {
    const char *path = "cedardb_test.wal";
    cedar_options options;
    cedar_db *db = NULL;
    cedar_status st;
    char value[64];
    size_t size;
    cedar_stats stats;
    size_t rows = 0;

    unlink(path);
    cedar_options_init(&options);
    st = cedar_open(path, &options, &db);
    assert(st == CEDAR_OK && db != NULL);

    assert(cedar_put(db, s("alpha"), s("one")) == CEDAR_OK);
    assert(cedar_put(db, s("beta"), s("two")) == CEDAR_OK);
    assert(cedar_put(db, s("gamma"), s("three")) == CEDAR_OK);

    size = sizeof(value);
    assert(cedar_get(db, s("beta"), value, &size) == CEDAR_OK);
    assert(size == 3 && memcmp(value, "two", 3) == 0);

    assert(cedar_put(db, s("beta"), s("updated")) == CEDAR_OK);
    assert(cedar_delete(db, s("alpha")) == CEDAR_OK);
    assert(cedar_get(db, s("alpha"), value, &size) == CEDAR_NOT_FOUND);

    assert(cedar_scan(db, (cedar_slice){NULL, 0},
                      (cedar_slice){NULL, 0}, count_rows, &rows) == CEDAR_OK);
    assert(rows == 2);
    assert(cedar_get_stats(db, &stats) == CEDAR_OK);
    assert(stats.records == 2);
    assert(cedar_sync(db) == CEDAR_OK);
    cedar_close(db);

    /* Simulate a torn final write: writable recovery must discard the tail. */
    {
        int fd = open(path, O_WRONLY | O_APPEND);
        const unsigned char torn[] = {0x43, 0x44, 0x42};
        assert(fd >= 0);
        assert(write(fd, torn, sizeof(torn)) == (ssize_t)sizeof(torn));
        assert(close(fd) == 0);
    }

    db = NULL;
    assert(cedar_open(path, &options, &db) == CEDAR_OK);
    size = sizeof(value);
    assert(cedar_get(db, s("beta"), value, &size) == CEDAR_OK);
    assert(size == 7 && memcmp(value, "updated", 7) == 0);
    assert(cedar_get(db, s("gamma"), value, &size) == CEDAR_OK);
    cedar_close(db);
    unlink(path);
    unlink("cedardb_test.wal.lock");
    puts("CedarDB tests: OK");
    return 0;
}
