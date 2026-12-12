#include "cedar/cedar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    cedar_options options;
    cedar_db *db = NULL;
    const char key_text[] = "customer:1001";
    const char value_text[] = "Grace Hopper";
    cedar_slice key = {key_text, sizeof(key_text) - 1U};
    cedar_slice value = {value_text, sizeof(value_text) - 1U};
    cedar_status status;
    size_t required = 0;
    char *result;

    cedar_options_init(&options);
    status = cedar_open("customers.cdb", &options, &db);
    if (status != CEDAR_OK) {
        fprintf(stderr, "open: %s\n", cedar_status_string(status));
        return EXIT_FAILURE;
    }

    status = cedar_put(db, key, value);
    if (status != CEDAR_OK) {
        fprintf(stderr, "put: %s\n", cedar_status_string(status));
        cedar_close(db);
        return EXIT_FAILURE;
    }

    status = cedar_get(db, key, NULL, &required);
    if (status != CEDAR_OK) {
        fprintf(stderr, "get size: %s\n", cedar_status_string(status));
        cedar_close(db);
        return EXIT_FAILURE;
    }

    result = (char *)malloc(required + 1U);
    if (result == NULL) {
        cedar_close(db);
        return EXIT_FAILURE;
    }

    status = cedar_get(db, key, result, &required);
    if (status == CEDAR_OK) {
        result[required] = '\0';
        printf("%s\n", result);
    } else {
        fprintf(stderr, "get: %s\n", cedar_status_string(status));
    }

    free(result);
    cedar_close(db);
    return status == CEDAR_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
