#ifndef SHMO_MEMORY_UTILITIES_H
#define SHMO_MEMORY_UTILITIES_H

/**
 * @file
 * Operations on blocks of bytes.
 */

#include "shmo/base.h"

/**
 * A block of bytes that a function can write. The caller of a function owns the block and
 * gives it to the function as a destination.
 */
typedef struct span {
    /** The first byte. */
    void* data;
    /** The number of bytes. */
    usize size;
} span;

/** Gives a `span` that contains all bytes of an array. The argument must not be a pointer. */
#define SPAN_FROM_ARRAY(Array) memory_span_make((Array), sizeof(Array))

/**
 * Makes a `span` from its parts.
 *
 * @param data The first byte of the block.
 * @param size The number of bytes.
 * @return The `span`.
 */
static inline span memory_span_make(void* data, usize size) {
    span result;

    result.data = data;
    result.size = size;
    return result;
}

/**
 * Tells if two blocks have one or more bytes in common.
 *
 * @param left The first block.
 * @param left_size The number of bytes in the first block.
 * @param right The second block.
 * @param right_size The number of bytes in the second block.
 * @return `TRUE` if the blocks overlap, and `FALSE` if not. A block that has no bytes does not
 *         overlap a different block.
 */
static inline bool32 memory_overlap(const void* left, usize left_size, const void* right, usize right_size) {
    uptr first = (uptr)left;
    uptr second = (uptr)right;

    if ((left_size == 0) || (right_size == 0)) {
        return FALSE;
    }
    return (first < second) ? ((second - first) < left_size) : ((first - second) < right_size);
}

/**
 * Copies bytes between two blocks that do not overlap.
 *
 * @param destination The block that receives the bytes.
 * @param source The block that supplies the bytes.
 * @param size The number of bytes.
 */
static inline void memory_copy(void* destination, const void* source, usize size) {
    COMPILER_MEMORY_COPY(destination, source, size);
}

/**
 * Copies bytes between two blocks that can overlap.
 *
 * @param destination The block that receives the bytes.
 * @param source The block that supplies the bytes.
 * @param size The number of bytes.
 */
static inline void memory_move(void* destination, const void* source, usize size) {
    COMPILER_MEMORY_MOVE(destination, source, size);
}

/**
 * Sets each byte of a block to one value.
 *
 * @param destination The block that receives the value.
 * @param value The value of each byte.
 * @param size The number of bytes.
 */
static inline void memory_fill(void* destination, u8 value, usize size) {
    COMPILER_MEMORY_FILL(destination, value, size);
}

/**
 * Sets each byte of a block to zero.
 *
 * @param destination The block that receives the zeros.
 * @param size The number of bytes.
 */
static inline void memory_zero(void* destination, usize size) { COMPILER_MEMORY_FILL(destination, 0, size); }

/**
 * Compares two blocks byte by byte. Each byte is an unsigned number.
 *
 * @param left The first block.
 * @param right The second block.
 * @param size The number of bytes.
 * @return Zero if the blocks are equal. A negative number if the first byte that is different
 *         is smaller in `left`. A positive number if it is larger in `left`.
 */
static inline i32 memory_compare(const void* left, const void* right, usize size) {
    return COMPILER_MEMORY_COMPARE(left, right, size);
}

/**
 * Tells if two blocks contain the same bytes.
 *
 * @param left The first block.
 * @param right The second block.
 * @param size The number of bytes.
 * @return `TRUE` if all bytes are equal, and `FALSE` if not.
 */
static inline bool32 memory_match(const void* left, const void* right, usize size) {
    return COMPILER_MEMORY_COMPARE(left, right, size) == 0;
}

#endif
