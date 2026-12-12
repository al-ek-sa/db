#ifndef CEDAR_BYTES_H
#define CEDAR_BYTES_H
#include "cedar.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Hex output size includes the terminating NUL. On a short buffer, *inout_size
 * receives the required capacity and CEDAR_LIMIT_EXCEEDED is returned. */
cedar_status cedar_hex_encode(cedar_slice input, char *output, size_t *inout_size);
cedar_status cedar_hex_decode(const char *input, void **out_bytes, size_t *out_size);
/* Returns CEDAR_NOT_FOUND when an all-0xff prefix has no finite successor. */
cedar_status cedar_prefix_successor(cedar_slice prefix, void *buffer,
                                    size_t *inout_size);
int cedar_bytes_equal(cedar_slice left, cedar_slice right);
int cedar_bytes_compare(cedar_slice left, cedar_slice right);
cedar_status cedar_parse_u64(const char *text, uint64_t *out_value);
cedar_status cedar_parse_i64(const char *text, int64_t *out_value);
cedar_status cedar_format_i64(int64_t value, char *buffer, size_t *inout_size);
cedar_status cedar_format_u64(uint64_t value, char *buffer, size_t *inout_size);
#ifdef __cplusplus
}
#endif
#endif
