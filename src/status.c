#include "cedar/cedar.h"

void cedar_options_init(cedar_options *options) {
    if (options == NULL) return;
    options->max_key_size = 1024U * 1024U;
    options->max_value_size = 16U * 1024U * 1024U;
    options->create_if_missing = 1;
    options->read_only = 0;
    options->sync_on_write = 1;
}

const char *cedar_status_string(cedar_status status) {
    switch (status) {
        case CEDAR_OK: return "success";
        case CEDAR_NOT_FOUND: return "not found";
        case CEDAR_INVALID_ARGUMENT: return "invalid argument";
        case CEDAR_OUT_OF_MEMORY: return "out of memory";
        case CEDAR_IO_ERROR: return "I/O error";
        case CEDAR_CORRUPT: return "database is corrupt";
        case CEDAR_LIMIT_EXCEEDED: return "configured limit exceeded";
        case CEDAR_ALREADY_EXISTS: return "key already exists";
        case CEDAR_CONFLICT: return "value does not match expected value";
        case CEDAR_BUSY: return "database is locked by another process";
        default: return "unknown status";
    }
}
