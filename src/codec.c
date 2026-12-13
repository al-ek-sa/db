#include "cedar/codec.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <float.h>

static cedar_status encoder_reserve(cedar_encoder *encoder, size_t extra) {
    size_t required, capacity;
    unsigned char *next;
    if (encoder == NULL) return CEDAR_INVALID_ARGUMENT;
    if (extra > SIZE_MAX - encoder->size) return CEDAR_LIMIT_EXCEEDED;
    required = encoder->size + extra;
    if (required > encoder->maximum) return CEDAR_LIMIT_EXCEEDED;
    if (required <= encoder->capacity) return CEDAR_OK;
    capacity = encoder->capacity == 0 ? 64U : encoder->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2U) { capacity = required; break; }
        capacity *= 2U;
    }
    if (capacity > encoder->maximum) capacity = encoder->maximum;
    if (capacity < required) return CEDAR_LIMIT_EXCEEDED;
    next = (unsigned char *)realloc(encoder->data, capacity);
    if (next == NULL) return CEDAR_OUT_OF_MEMORY;
    encoder->data = next;
    encoder->capacity = capacity;
    return CEDAR_OK;
}

void cedar_encoder_init(cedar_encoder *encoder, size_t maximum_size) {
    if (encoder == NULL) return;
    memset(encoder, 0, sizeof(*encoder));
    encoder->maximum = maximum_size == 0 ? SIZE_MAX : maximum_size;
}

void cedar_encoder_destroy(cedar_encoder *encoder) {
    if (encoder == NULL) return;
    free(encoder->data);
    memset(encoder, 0, sizeof(*encoder));
}

void cedar_encoder_reset(cedar_encoder *encoder) {
    if (encoder != NULL) encoder->size = 0;
}

cedar_slice cedar_encoder_view(const cedar_encoder *encoder) {
    cedar_slice result = {NULL, 0};
    if (encoder != NULL) {
        result.data = encoder->data;
        result.size = encoder->size;
    }
    return result;
}

static cedar_status encode_fixed(cedar_encoder *encoder, uint64_t value,
                                 size_t width) {
    size_t i;
    cedar_status status = encoder_reserve(encoder, width);
    if (status != CEDAR_OK) return status;
    for (i = 0; i < width; ++i)
        encoder->data[encoder->size + i] = (unsigned char)(value >> (i * 8U));
    encoder->size += width;
    return CEDAR_OK;
}

cedar_status cedar_encode_u8(cedar_encoder *e, uint8_t v) {
    return encode_fixed(e, v, 1U);
}
cedar_status cedar_encode_u16(cedar_encoder *e, uint16_t v) {
    return encode_fixed(e, v, 2U);
}
cedar_status cedar_encode_u32(cedar_encoder *e, uint32_t v) {
    return encode_fixed(e, v, 4U);
}
cedar_status cedar_encode_u64(cedar_encoder *e, uint64_t v) {
    return encode_fixed(e, v, 8U);
}
cedar_status cedar_encode_i64(cedar_encoder *e, int64_t v) {
    uint64_t bits;
    memcpy(&bits, &v, sizeof(bits));
    return cedar_encode_u64(e, bits);
}
cedar_status cedar_encode_f64(cedar_encoder *e, double v) {
    uint64_t bits;
    if (sizeof(v) != sizeof(bits) || FLT_RADIX != 2 || DBL_MANT_DIG != 53 ||
        DBL_MAX_EXP != 1024) return CEDAR_INVALID_ARGUMENT;
    memcpy(&bits, &v, sizeof(bits));
    return cedar_encode_u64(e, bits);
}

cedar_status cedar_encode_varuint(cedar_encoder *encoder, uint64_t value) {
    unsigned char bytes[10];
    size_t count = 0, i;
    cedar_status status;
    do {
        unsigned char byte = (unsigned char)(value & UINT64_C(0x7f));
        value >>= 7U;
        if (value != 0) byte |= 0x80U;
        bytes[count++] = byte;
    } while (value != 0);
    status = encoder_reserve(encoder, count);
    if (status != CEDAR_OK) return status;
    for (i = 0; i < count; ++i) encoder->data[encoder->size + i] = bytes[i];
    encoder->size += count;
    return CEDAR_OK;
}

cedar_status cedar_encode_bytes(cedar_encoder *encoder, cedar_slice value) {
    cedar_status status;
    size_t original;
    if (encoder == NULL || (value.size != 0 && value.data == NULL) ||
        value.size > UINT32_MAX) return CEDAR_INVALID_ARGUMENT;
    original = encoder->size;
    status = cedar_encode_u32(encoder, (uint32_t)value.size);
    if (status != CEDAR_OK) return status;
    status = encoder_reserve(encoder, value.size);
    if (status != CEDAR_OK) { encoder->size = original; return status; }
    if (value.size != 0)
        memcpy(encoder->data + encoder->size, value.data, value.size);
    encoder->size += value.size;
    return CEDAR_OK;
}

cedar_status cedar_encode_string(cedar_encoder *encoder, const char *value) {
    cedar_slice slice;
    if (value == NULL) return CEDAR_INVALID_ARGUMENT;
    slice.data = value;
    slice.size = strlen(value);
    return cedar_encode_bytes(encoder, slice);
}

void cedar_decoder_init(cedar_decoder *decoder, cedar_slice input) {
    if (decoder == NULL) return;
    decoder->data = (const unsigned char *)input.data;
    decoder->size = input.size;
    decoder->position = 0;
}

size_t cedar_decoder_remaining(const cedar_decoder *decoder) {
    if (decoder == NULL || decoder->position > decoder->size) return 0;
    return decoder->size - decoder->position;
}

static cedar_status decode_fixed(cedar_decoder *decoder, uint64_t *value,
                                 size_t width) {
    size_t i;
    uint64_t result = 0;
    if (decoder == NULL || value == NULL || decoder->data == NULL ||
        cedar_decoder_remaining(decoder) < width) return CEDAR_CORRUPT;
    for (i = 0; i < width; ++i)
        result |= (uint64_t)decoder->data[decoder->position + i] << (i * 8U);
    decoder->position += width;
    *value = result;
    return CEDAR_OK;
}

cedar_status cedar_decode_u8(cedar_decoder *d, uint8_t *v) {
    uint64_t x; cedar_status s;
    if (v == NULL) return CEDAR_INVALID_ARGUMENT;
    s = decode_fixed(d, &x, 1U); if (s == CEDAR_OK) *v = (uint8_t)x; return s;
}
cedar_status cedar_decode_u16(cedar_decoder *d, uint16_t *v) {
    uint64_t x; cedar_status s;
    if (v == NULL) return CEDAR_INVALID_ARGUMENT;
    s = decode_fixed(d, &x, 2U); if (s == CEDAR_OK) *v = (uint16_t)x; return s;
}
cedar_status cedar_decode_u32(cedar_decoder *d, uint32_t *v) {
    uint64_t x; cedar_status s;
    if (v == NULL) return CEDAR_INVALID_ARGUMENT;
    s = decode_fixed(d, &x, 4U); if (s == CEDAR_OK) *v = (uint32_t)x; return s;
}
cedar_status cedar_decode_u64(cedar_decoder *d, uint64_t *v) {
    return decode_fixed(d, v, 8U);
}
cedar_status cedar_decode_i64(cedar_decoder *d, int64_t *v) {
    uint64_t x; cedar_status s;
    if (v == NULL) return CEDAR_INVALID_ARGUMENT;
    s = cedar_decode_u64(d, &x); if (s == CEDAR_OK) memcpy(v, &x, sizeof(x)); return s;
}
cedar_status cedar_decode_f64(cedar_decoder *d, double *v) {
    uint64_t x; cedar_status s;
    if (v == NULL || sizeof(*v) != sizeof(x) || FLT_RADIX != 2 ||
        DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024) return CEDAR_INVALID_ARGUMENT;
    s = cedar_decode_u64(d, &x); if (s == CEDAR_OK) memcpy(v, &x, sizeof(x)); return s;
}

cedar_status cedar_decode_varuint(cedar_decoder *decoder, uint64_t *out_value) {
    uint64_t value = 0;
    unsigned shift = 0;
    size_t start;
    if (decoder == NULL || out_value == NULL || decoder->data == NULL)
        return CEDAR_INVALID_ARGUMENT;
    start = decoder->position;
    while (decoder->position < decoder->size && shift < 70U) {
        unsigned char byte = decoder->data[decoder->position++];
        if (shift == 63U && (byte & 0x7eU) != 0) {
            decoder->position = start;
            return CEDAR_CORRUPT;
        }
        value |= (uint64_t)(byte & 0x7fU) << shift;
        if ((byte & 0x80U) == 0) { *out_value = value; return CEDAR_OK; }
        shift += 7U;
    }
    decoder->position = start;
    return CEDAR_CORRUPT;
}

cedar_status cedar_decode_bytes(cedar_decoder *decoder, cedar_slice *out_value) {
    uint32_t size;
    cedar_status status;
    if (decoder == NULL || out_value == NULL) return CEDAR_INVALID_ARGUMENT;
    status = cedar_decode_u32(decoder, &size);
    if (status != CEDAR_OK) return status;
    if (cedar_decoder_remaining(decoder) < size) {
        decoder->position -= 4U;
        return CEDAR_CORRUPT;
    }
    out_value->data = decoder->data + decoder->position;
    out_value->size = size;
    decoder->position += size;
    return CEDAR_OK;
}

cedar_status cedar_decode_string(cedar_decoder *decoder, cedar_slice *out_value) {
    return cedar_decode_bytes(decoder, out_value);
}

cedar_status cedar_decoder_skip(cedar_decoder *decoder, size_t count) {
    if (decoder == NULL) return CEDAR_INVALID_ARGUMENT;
    if (cedar_decoder_remaining(decoder) < count) return CEDAR_CORRUPT;
    decoder->position += count;
    return CEDAR_OK;
}
