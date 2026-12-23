/**
 * @file
 * The hash functions.
 */

#include "shmo/hash.h"

/* The multiplier of the function FNV-1a of 64 bits. */
#define HASH_MULTIPLIER ((u64)0x00000100000001B3u)

u64 hash_add_bytes(u64 hash, const void* data, usize size) {
    const u8* bytes = (const u8*)data;

    ASSERT((data != NULL) || (size == 0));
    for (usize index = 0; index < size; index += 1) {
        hash ^= bytes[index];
        hash *= HASH_MULTIPLIER;
    }
    return hash;
}

u64 hash_add_u64(u64 hash, u64 value) {
    /* The last steps of the generator SplitMix64. Each bit of the input changes about one half of
     * the bits of the result. */
    hash ^= value;
    hash ^= hash >> 30;
    hash *= (u64)0xBF58476D1CE4E5B9u;
    hash ^= hash >> 27;
    hash *= (u64)0x94D049BB133111EBu;
    hash ^= hash >> 31;
    return hash;
}
