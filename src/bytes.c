#include "cedar/bytes.h"
#include <stdlib.h>
#include <string.h>

static const char hex_digits[] = "0123456789abcdef";

cedar_status cedar_hex_encode(cedar_slice input, char *output, size_t *inout_size) {
    size_t required, i;
    if (inout_size == NULL || (input.size != 0 && input.data == NULL))
        return CEDAR_INVALID_ARGUMENT;
    if (input.size > (SIZE_MAX - 1U) / 2U) return CEDAR_LIMIT_EXCEEDED;
    required = input.size * 2U + 1U;
    if (output == NULL || *inout_size < required) {
        *inout_size = required;
        return CEDAR_LIMIT_EXCEEDED;
    }
    for (i = 0; i < input.size; ++i) {
        unsigned char byte = ((const unsigned char *)input.data)[i];
        output[i * 2U] = hex_digits[byte >> 4U];
        output[i * 2U + 1U] = hex_digits[byte & 0x0fU];
    }
    output[required - 1U] = '\0';
    *inout_size = required;
    return CEDAR_OK;
}

static int digit_value(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

cedar_status cedar_hex_decode(const char *input, void **out_bytes, size_t *out_size) {
    size_t length, i;
    unsigned char *result;
    if (input == NULL || out_bytes == NULL || out_size == NULL)
        return CEDAR_INVALID_ARGUMENT;
    *out_bytes = NULL;
    *out_size = 0;
    length = strlen(input);
    if ((length & 1U) != 0) return CEDAR_INVALID_ARGUMENT;
    result = length == 0 ? NULL : (unsigned char *)malloc(length / 2U);
    if (length != 0 && result == NULL) return CEDAR_OUT_OF_MEMORY;
    for (i = 0; i < length; i += 2U) {
        int high = digit_value(input[i]);
        int low = digit_value(input[i + 1U]);
        if (high < 0 || low < 0) { free(result); return CEDAR_INVALID_ARGUMENT; }
        result[i / 2U] = (unsigned char)((high << 4) | low);
    }
    *out_bytes = result;
    *out_size = length / 2U;
    return CEDAR_OK;
}

cedar_status cedar_prefix_successor(cedar_slice prefix, void *buffer,
                                    size_t *inout_size) {
    size_t i;
    unsigned char *output = (unsigned char *)buffer;
    if (inout_size == NULL || prefix.data == NULL || prefix.size == 0)
        return CEDAR_INVALID_ARGUMENT;
    i = prefix.size;
    while (i != 0 && ((const unsigned char *)prefix.data)[i - 1U] == 0xffU)
        --i;
    if (i == 0) { *inout_size = 0; return CEDAR_NOT_FOUND; }
    if (buffer == NULL || *inout_size < prefix.size) {
        *inout_size = prefix.size;
        return CEDAR_LIMIT_EXCEEDED;
    }
    memcpy(output, prefix.data, prefix.size);
    output[i - 1U]++;
    *inout_size = i;
    return CEDAR_OK;
}

int cedar_bytes_equal(cedar_slice left, cedar_slice right) {
    if (left.size != right.size) return 0;
    if (left.size == 0) return 1;
    if (left.data == NULL || right.data == NULL) return 0;
    return memcmp(left.data, right.data, left.size) == 0;
}

int cedar_bytes_compare(cedar_slice left, cedar_slice right) {
    size_t common = left.size < right.size ? left.size : right.size;
    int result;
    if (common != 0 && (left.data == NULL || right.data == NULL))
        return (left.data != NULL) - (right.data != NULL);
    result = common == 0 ? 0 : memcmp(left.data, right.data, common);
    if (result != 0) return result;
    return (left.size > right.size) - (left.size < right.size);
}


cedar_status cedar_parse_u64(const char *text, uint64_t *out_value) {
    uint64_t value = 0;
    size_t i = 0;
    if (text == NULL || out_value == NULL || text[0] == '\0')
        return CEDAR_INVALID_ARGUMENT;
    if (text[0] == '+') i++;
    if (text[i] == '\0') return CEDAR_INVALID_ARGUMENT;
    for (; text[i] != '\0'; ++i) {
        unsigned digit;
        if (text[i] < '0' || text[i] > '9') return CEDAR_INVALID_ARGUMENT;
        digit = (unsigned)(text[i] - '0');
        if (value > (UINT64_MAX - digit) / 10U) return CEDAR_LIMIT_EXCEEDED;
        value = value * 10U + digit;
    }
    *out_value = value;
    return CEDAR_OK;
}

cedar_status cedar_format_u64(uint64_t value, char *buffer, size_t *inout_size) {
    char temporary[21];
    size_t count = 0, required, i;
    if (inout_size == NULL) return CEDAR_INVALID_ARGUMENT;
    do {
        temporary[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0);
    required = count + 1U;
    if (buffer == NULL || *inout_size < required) {
        *inout_size = required;
        return CEDAR_LIMIT_EXCEEDED;
    }
    for (i = 0; i < count; ++i) buffer[i] = temporary[count - i - 1U];
    buffer[count] = '\0';
    *inout_size = required;
    return CEDAR_OK;
}


cedar_status cedar_parse_i64(const char *text, int64_t *out_value) {
    uint64_t magnitude = 0;
    uint64_t limit;
    size_t i = 0;
    int negative = 0;
    if (text == NULL || out_value == NULL || text[0] == '\0')
        return CEDAR_INVALID_ARGUMENT;
    if (text[i] == '-' || text[i] == '+') {
        negative = text[i] == '-';
        ++i;
    }
    if (text[i] == '\0') return CEDAR_INVALID_ARGUMENT;
    limit = negative ? (uint64_t)INT64_MAX + 1U : (uint64_t)INT64_MAX;
    for (; text[i] != '\0'; ++i) {
        unsigned digit;
        if (text[i] < '0' || text[i] > '9') return CEDAR_INVALID_ARGUMENT;
        digit = (unsigned)(text[i] - '0');
        if (magnitude > (limit - digit) / 10U) return CEDAR_LIMIT_EXCEEDED;
        magnitude = magnitude * 10U + digit;
    }
    if (negative && magnitude == (uint64_t)INT64_MAX + 1U) *out_value = INT64_MIN;
    else *out_value = negative ? -(int64_t)magnitude : (int64_t)magnitude;
    return CEDAR_OK;
}

cedar_status cedar_format_i64(int64_t value, char *buffer, size_t *inout_size) {
    char temporary[22];
    size_t count = 0, required, i;
    uint64_t magnitude;
    int negative = value < 0;
    if (inout_size == NULL) return CEDAR_INVALID_ARGUMENT;
    magnitude = negative ? (uint64_t)(-(value + 1)) + 1U : (uint64_t)value;
    do {
        temporary[count++] = (char)('0' + (magnitude % 10U));
        magnitude /= 10U;
    } while (magnitude != 0);
    if (negative) temporary[count++] = '-';
    required = count + 1U;
    if (buffer == NULL || *inout_size < required) {
        *inout_size = required;
        return CEDAR_LIMIT_EXCEEDED;
    }
    for (i = 0; i < count; ++i) buffer[i] = temporary[count - i - 1U];
    buffer[count] = '\0';
    *inout_size = required;
    return CEDAR_OK;
}
