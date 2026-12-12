#ifndef CEDAR_HASH_H
#define CEDAR_HASH_H
#include "cedar.h"
#ifdef __cplusplus
extern "C" {
#endif
uint64_t cedar_hash64(cedar_slice bytes);
uint64_t cedar_hash64_seeded(cedar_slice bytes, uint64_t seed);
#ifdef __cplusplus
}
#endif
#endif
