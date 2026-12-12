#ifndef CEDAR_CODEC_H
#define CEDAR_CODEC_H

#include "cedar.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct cedar_encoder {
    unsigned char *data;
    size_t size;
    size_t capacity;
    size_t maximum;
} cedar_encoder;

typedef struct cedar_decoder {
    const unsigned char *data;
    size_t size;
    size_t position;
} cedar_decoder;

void cedar_encoder_init(cedar_encoder *encoder, size_t maximum_size);
void cedar_encoder_destroy(cedar_encoder *encoder);
void cedar_encoder_reset(cedar_encoder *encoder);
cedar_slice cedar_encoder_view(const cedar_encoder *encoder);
cedar_status cedar_encode_u8(cedar_encoder *encoder, uint8_t value);
cedar_status cedar_encode_u16(cedar_encoder *encoder, uint16_t value);
cedar_status cedar_encode_u32(cedar_encoder *encoder, uint32_t value);
cedar_status cedar_encode_u64(cedar_encoder *encoder, uint64_t value);
cedar_status cedar_encode_i64(cedar_encoder *encoder, int64_t value);
cedar_status cedar_encode_f64(cedar_encoder *encoder, double value);
cedar_status cedar_encode_varuint(cedar_encoder *encoder, uint64_t value);
cedar_status cedar_encode_bytes(cedar_encoder *encoder, cedar_slice value);
cedar_status cedar_encode_string(cedar_encoder *encoder, const char *value);

void cedar_decoder_init(cedar_decoder *decoder, cedar_slice input);
size_t cedar_decoder_remaining(const cedar_decoder *decoder);
cedar_status cedar_decode_u8(cedar_decoder *decoder, uint8_t *out_value);
cedar_status cedar_decode_u16(cedar_decoder *decoder, uint16_t *out_value);
cedar_status cedar_decode_u32(cedar_decoder *decoder, uint32_t *out_value);
cedar_status cedar_decode_u64(cedar_decoder *decoder, uint64_t *out_value);
cedar_status cedar_decode_i64(cedar_decoder *decoder, int64_t *out_value);
cedar_status cedar_decode_f64(cedar_decoder *decoder, double *out_value);
cedar_status cedar_decode_varuint(cedar_decoder *decoder, uint64_t *out_value);
cedar_status cedar_decode_bytes(cedar_decoder *decoder, cedar_slice *out_value);
cedar_status cedar_decode_string(cedar_decoder *decoder, cedar_slice *out_value);
cedar_status cedar_decoder_skip(cedar_decoder *decoder, size_t count);

#ifdef __cplusplus
}
#endif
#endif
