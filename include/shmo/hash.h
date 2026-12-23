#ifndef SHMO_HASH_H
#define SHMO_HASH_H

/**
 * @file
 * Hash values for tables.
 *
 * Equal inputs give equal hash values, on each processor and in each run. A person who selects
 * the inputs can thus find many inputs that have one hash value. Do not use these functions for
 * a signature or for a password.
 */

#include "shmo/base.h"
#include "shmo/string_utilities.h"

/** The hash value of no bytes. A hash value of more than one part starts with this value. */
#define HASH_START ((u64)0xCBF29CE484222325u)

/**
 * Adds bytes to a hash value. This is the function FNV-1a of 64 bits.
 *
 * The parts of a sequence of bytes give the same hash value as one part that has all the bytes.
 *
 * @param hash The hash value of the bytes before, or `HASH_START`.
 * @param data The bytes. The value can be `NULL` only if `size` is zero.
 * @param size The number of bytes.
 * @return The new hash value.
 */
SHMO_API u64 hash_add_bytes(u64 hash, const void* data, usize size);

/**
 * Adds a number to a hash value. The function is faster than `hash_add_bytes`, and it gives a
 * different hash value.
 *
 * @param hash The hash value of the parts before, or `HASH_START`.
 * @param value The number.
 * @return The new hash value.
 */
SHMO_API u64 hash_add_u64(u64 hash, u64 value);

/**
 * Gives the hash value of a string.
 *
 * @param text The string.
 * @return The hash value of the bytes of the string.
 */
static inline u64 hash_string(string text) { return hash_add_bytes(HASH_START, text.data, text.size); }

#endif
