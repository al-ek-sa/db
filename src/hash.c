#include "cedar/hash.h"

uint64_t cedar_hash64_seeded(cedar_slice bytes, uint64_t seed) {
    const unsigned char *data = (const unsigned char *)bytes.data;
    uint64_t hash = seed;
    size_t i;
    if (bytes.size != 0 && data == NULL) return 0;
    for (i = 0; i < bytes.size; ++i) {
        hash ^= (uint64_t)data[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

uint64_t cedar_hash64(cedar_slice bytes) {
    return cedar_hash64_seeded(bytes, UINT64_C(14695981039346656037));
}
