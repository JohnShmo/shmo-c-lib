#ifndef SHMO_ARRAY_H
#define SHMO_ARRAY_H

/**
 * @file
 * The sort of an array, and the search in an array that has a sequence.
 *
 * The functions operate on items of each type. The caller gives the size of one item and a
 * function that compares two items.
 */

#include "shmo/arena.h"
#include "shmo/base.h"

/**
 * A function that compares two items.
 *
 * @param left The first item.
 * @param right The second item.
 * @param context The pointer that the caller gave together with the function.
 * @return A negative number if `left` comes before `right`, a positive number if it comes after
 *         `right`, or zero if the sequence does not separate them.
 */
typedef i32 array_compare_function(const void* left, const void* right, const void* context);

/**
 * Puts the items of an array in a sequence. The sort is stable: items that the sequence does not
 * separate keep their positions relative to each other.
 *
 * The number of comparisons increases as `count` times its logarithm. An array that already has
 * the sequence needs only one comparison for each item. The arena gives memory for one half of the
 * items, and the padding before it. The function gives the memory back before it returns.
 *
 * The function can fail with these error codes. The array then stays the same.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL` or has no block, or that the
 * function `compare` is `NULL`. It also shows that `size` is zero, or that `items` is `NULL` and
 * `count` is not zero.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the array has bytes in the free bytes of the arena.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that `count` times `size` is too large for a `usize`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the work.
 * @param items The first item.
 * @param count The number of items.
 * @param size The number of bytes of one item.
 * @param compare The function that compares two items.
 * @param context A pointer for `compare`. It can be `NULL`.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 array_sort(arena* memory, void* items, usize count, usize size, array_compare_function* compare,
                           const void* context);

/**
 * Finds the first item of an array that does not come before a key. The array has the sequence of
 * `compare`.
 *
 * The position is also the place where the key can go into the array. The array has the key only
 * if the position is smaller than `count` and the item there is equal to the key.
 *
 * @param items The first item. The value can be `NULL` only if `count` is zero.
 * @param count The number of items.
 * @param size The number of bytes of one item.
 * @param key The key. The function gives it to `compare` as the second item.
 * @param compare The function that compares an item with the key.
 * @param context A pointer for `compare`. It can be `NULL`.
 * @return The position, from 0 to `count`.
 */
SHMO_API usize array_find_first(const void* items, usize count, usize size, const void* key,
                                array_compare_function* compare, const void* context);

#endif
