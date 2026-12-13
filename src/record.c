#include "cedar/record.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define CEDAR_ROW_MAX_FIELDS 4096U

static cedar_status encode_field(cedar_encoder *encoder, const cedar_field *field) {
    cedar_status status;
    if (field == NULL) return CEDAR_INVALID_ARGUMENT;
    status = cedar_encode_u8(encoder, (uint8_t)field->type);
    if (status != CEDAR_OK) return status;
    switch (field->type) {
        case CEDAR_FIELD_NULL:
            return CEDAR_OK;
        case CEDAR_FIELD_BOOL:
            if (field->value.boolean != 0 && field->value.boolean != 1)
                return CEDAR_INVALID_ARGUMENT;
            return cedar_encode_u8(encoder, (uint8_t)field->value.boolean);
        case CEDAR_FIELD_INT64:
            return cedar_encode_i64(encoder, field->value.integer);
        case CEDAR_FIELD_UINT64:
            return cedar_encode_u64(encoder, field->value.unsigned_integer);
        case CEDAR_FIELD_FLOAT64:
            return cedar_encode_f64(encoder, field->value.real);
        case CEDAR_FIELD_BYTES:
        case CEDAR_FIELD_STRING:
            return cedar_encode_bytes(encoder, field->value.bytes);
        default:
            return CEDAR_INVALID_ARGUMENT;
    }
}

cedar_status cedar_row_encode(cedar_encoder *encoder,
                              const cedar_field *fields, size_t count) {
    size_t i;
    size_t original;
    cedar_status status;
    if (encoder == NULL || (count != 0 && fields == NULL) ||
        count > CEDAR_ROW_MAX_FIELDS || count > UINT16_MAX)
        return CEDAR_INVALID_ARGUMENT;
    original = encoder->size;
    status = cedar_encode_u16(encoder, CEDAR_RECORD_FORMAT_VERSION);
    if (status == CEDAR_OK) status = cedar_encode_u16(encoder, (uint16_t)count);
    for (i = 0; status == CEDAR_OK && i < count; ++i)
        status = encode_field(encoder, &fields[i]);
    if (status != CEDAR_OK) encoder->size = original;
    return status;
}

static cedar_status decode_field(cedar_decoder *decoder, cedar_field *field) {
    uint8_t type;
    cedar_status status = cedar_decode_u8(decoder, &type);
    if (status != CEDAR_OK) return status;
    field->type = (cedar_field_type)type;
    switch (field->type) {
        case CEDAR_FIELD_NULL:
            return CEDAR_OK;
        case CEDAR_FIELD_BOOL: {
            uint8_t value;
            status = cedar_decode_u8(decoder, &value);
            if (status != CEDAR_OK) return status;
            if (value > 1U) return CEDAR_CORRUPT;
            field->value.boolean = (int)value;
            return CEDAR_OK;
        }
        case CEDAR_FIELD_INT64:
            return cedar_decode_i64(decoder, &field->value.integer);
        case CEDAR_FIELD_UINT64:
            return cedar_decode_u64(decoder, &field->value.unsigned_integer);
        case CEDAR_FIELD_FLOAT64:
            return cedar_decode_f64(decoder, &field->value.real);
        case CEDAR_FIELD_BYTES:
        case CEDAR_FIELD_STRING:
            return cedar_decode_bytes(decoder, &field->value.bytes);
        default:
            return CEDAR_CORRUPT;
    }
}

cedar_status cedar_row_decode(cedar_decoder *decoder,
                              cedar_field **out_fields, size_t *out_count) {
    uint16_t version, count;
    cedar_field *fields = NULL;
    size_t i;
    cedar_status status;
    size_t start;
    if (decoder == NULL || out_fields == NULL || out_count == NULL)
        return CEDAR_INVALID_ARGUMENT;
    *out_fields = NULL;
    *out_count = 0;
    start = decoder->position;
    status = cedar_decode_u16(decoder, &version);
    if (status == CEDAR_OK) status = cedar_decode_u16(decoder, &count);
    if (status != CEDAR_OK) { decoder->position = start; return status; }
    if (version != CEDAR_RECORD_FORMAT_VERSION || count > CEDAR_ROW_MAX_FIELDS) {
        decoder->position = start;
        return CEDAR_CORRUPT;
    }
    if (count != 0) {
        fields = (cedar_field *)calloc(count, sizeof(*fields));
        if (fields == NULL) { decoder->position = start; return CEDAR_OUT_OF_MEMORY; }
    }
    for (i = 0; i < count; ++i) {
        status = decode_field(decoder, &fields[i]);
        if (status != CEDAR_OK) {
            free(fields);
            decoder->position = start;
            return status;
        }
    }
    *out_fields = fields;
    *out_count = count;
    return CEDAR_OK;
}

void cedar_row_free(cedar_field *fields) { free(fields); }

int cedar_field_compare(const cedar_field *left, const cedar_field *right,
                        int *out_comparison) {
    int result = 0;
    if (left == NULL || right == NULL || out_comparison == NULL) return 0;
    if (left->type != right->type) {
        *out_comparison = (left->type > right->type) - (left->type < right->type);
        return 1;
    }
    switch (left->type) {
        case CEDAR_FIELD_NULL:
            result = 0;
            break;
        case CEDAR_FIELD_BOOL:
            result = (left->value.boolean > right->value.boolean) -
                     (left->value.boolean < right->value.boolean);
            break;
        case CEDAR_FIELD_INT64:
            result = (left->value.integer > right->value.integer) -
                     (left->value.integer < right->value.integer);
            break;
        case CEDAR_FIELD_UINT64:
            result = (left->value.unsigned_integer > right->value.unsigned_integer) -
                     (left->value.unsigned_integer < right->value.unsigned_integer);
            break;
        case CEDAR_FIELD_FLOAT64:
            if (isnan(left->value.real) || isnan(right->value.real)) {
                if (isnan(left->value.real) && isnan(right->value.real)) {
                    uint64_t a, b;
                    memcpy(&a, &left->value.real, sizeof(a));
                    memcpy(&b, &right->value.real, sizeof(b));
                    result = (a > b) - (a < b);
                } else result = isnan(left->value.real) ? 1 : -1;
            } else if (left->value.real < right->value.real) result = -1;
            else if (left->value.real > right->value.real) result = 1;
            else result = 0;
            break;
        case CEDAR_FIELD_BYTES:
        case CEDAR_FIELD_STRING: {
            size_t common;
            if ((left->value.bytes.size != 0 && left->value.bytes.data == NULL) ||
                (right->value.bytes.size != 0 && right->value.bytes.data == NULL))
                return 0;
            common = left->value.bytes.size < right->value.bytes.size ?
                            left->value.bytes.size : right->value.bytes.size;
            int cmp = common == 0 ? 0 : memcmp(left->value.bytes.data,
                                               right->value.bytes.data, common);
            if (cmp != 0) result = cmp;
            else result = (left->value.bytes.size > right->value.bytes.size) -
                          (left->value.bytes.size < right->value.bytes.size);
            break;
        }
        default:
            return 0;
    }
    *out_comparison = result;
    return 1;
}


cedar_status cedar_row_validate(cedar_slice encoded_row) {
    cedar_decoder decoder;
    cedar_field *fields = NULL;
    size_t count = 0;
    cedar_status status;
    cedar_decoder_init(&decoder, encoded_row);
    status = cedar_row_decode(&decoder, &fields, &count);
    if (status == CEDAR_OK && cedar_decoder_remaining(&decoder) != 0)
        status = CEDAR_CORRUPT;
    cedar_row_free(fields);
    return status;
}

cedar_status cedar_row_field_at(cedar_slice encoded_row, size_t index,
                                cedar_field *out_field) {
    cedar_decoder decoder;
    cedar_field *fields = NULL;
    size_t count = 0;
    cedar_status status;
    if (out_field == NULL) return CEDAR_INVALID_ARGUMENT;
    cedar_decoder_init(&decoder, encoded_row);
    status = cedar_row_decode(&decoder, &fields, &count);
    if (status != CEDAR_OK) return status;
    if (cedar_decoder_remaining(&decoder) != 0) status = CEDAR_CORRUPT;
    else if (index >= count) status = CEDAR_NOT_FOUND;
    else *out_field = fields[index];
    cedar_row_free(fields);
    return status;
}

cedar_status cedar_row_project(cedar_slice encoded_row, const size_t *indices,
                               size_t index_count, cedar_encoder *output) {
    cedar_decoder decoder;
    cedar_field *fields = NULL;
    cedar_field *selected = NULL;
    size_t count = 0, i;
    cedar_status status;
    if (output == NULL || (index_count != 0 && indices == NULL) ||
        index_count > CEDAR_ROW_MAX_FIELDS)
        return CEDAR_INVALID_ARGUMENT;
    cedar_decoder_init(&decoder, encoded_row);
    status = cedar_row_decode(&decoder, &fields, &count);
    if (status != CEDAR_OK) return status;
    if (cedar_decoder_remaining(&decoder) != 0) {
        cedar_row_free(fields);
        return CEDAR_CORRUPT;
    }
    if (index_count != 0) {
        selected = (cedar_field *)malloc(index_count * sizeof(*selected));
        if (selected == NULL) { cedar_row_free(fields); return CEDAR_OUT_OF_MEMORY; }
    }
    for (i = 0; i < index_count; ++i) {
        if (indices[i] >= count) { status = CEDAR_NOT_FOUND; break; }
        selected[i] = fields[indices[i]];
    }
    if (i == index_count) status = cedar_row_encode(output, selected, index_count);
    free(selected);
    cedar_row_free(fields);
    return status;
}

cedar_status cedar_row_compare(cedar_slice left_row, cedar_slice right_row,
                               int *out_comparison) {
    cedar_decoder left_decoder, right_decoder;
    cedar_field *left_fields = NULL, *right_fields = NULL;
    size_t left_count = 0, right_count = 0, i, common;
    cedar_status status;
    int comparison = 0;
    if (out_comparison == NULL) return CEDAR_INVALID_ARGUMENT;
    cedar_decoder_init(&left_decoder, left_row);
    cedar_decoder_init(&right_decoder, right_row);
    status = cedar_row_decode(&left_decoder, &left_fields, &left_count);
    if (status == CEDAR_OK)
        status = cedar_row_decode(&right_decoder, &right_fields, &right_count);
    if (status == CEDAR_OK &&
        (cedar_decoder_remaining(&left_decoder) != 0 ||
         cedar_decoder_remaining(&right_decoder) != 0)) status = CEDAR_CORRUPT;
    common = left_count < right_count ? left_count : right_count;
    for (i = 0; status == CEDAR_OK && i < common; ++i) {
        if (!cedar_field_compare(&left_fields[i], &right_fields[i], &comparison))
            status = CEDAR_INVALID_ARGUMENT;
        else if (comparison != 0) break;
    }
    if (status == CEDAR_OK && comparison == 0)
        comparison = (left_count > right_count) - (left_count < right_count);
    cedar_row_free(left_fields);
    cedar_row_free(right_fields);
    if (status == CEDAR_OK) *out_comparison = comparison;
    return status;
}
