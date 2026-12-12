#ifndef CEDAR_RECORD_H
#define CEDAR_RECORD_H

#include "codec.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CEDAR_RECORD_FORMAT_VERSION 1U

typedef enum cedar_field_type {
    CEDAR_FIELD_NULL = 0,
    CEDAR_FIELD_BOOL = 1,
    CEDAR_FIELD_INT64 = 2,
    CEDAR_FIELD_UINT64 = 3,
    CEDAR_FIELD_FLOAT64 = 4,
    CEDAR_FIELD_BYTES = 5,
    CEDAR_FIELD_STRING = 6
} cedar_field_type;

typedef struct cedar_field {
    cedar_field_type type;
    union {
        int boolean;
        int64_t integer;
        uint64_t unsigned_integer;
        double real;
        cedar_slice bytes;
    } value;
} cedar_field;

/* Rows are portable little-endian records. Variable-width values are borrowed
 * by the decoder from its input buffer and remain valid while that buffer lives. */
cedar_status cedar_row_encode(cedar_encoder *encoder,
                              const cedar_field *fields, size_t count);
cedar_status cedar_row_decode(cedar_decoder *decoder,
                              cedar_field **out_fields, size_t *out_count);
void cedar_row_free(cedar_field *fields);
cedar_status cedar_row_validate(cedar_slice encoded_row);
cedar_status cedar_row_field_at(cedar_slice encoded_row, size_t index,
                                cedar_field *out_field);
cedar_status cedar_row_project(cedar_slice encoded_row, const size_t *indices,
                               size_t index_count, cedar_encoder *output);
cedar_status cedar_row_compare(cedar_slice left_row, cedar_slice right_row,
                               int *out_comparison);
int cedar_field_compare(const cedar_field *left, const cedar_field *right,
                        int *out_comparison);

#ifdef __cplusplus
}
#endif
#endif
