#ifndef SHMO_ARRAY_H
#define SHMO_ARRAY_H

/**
 * @file
 * The sort of an array, and the search in an array that has a sequence.
 *
 * `array_sort` and `array_find_first` operate on items of each type. The caller gives the size of one item and a
 * function that compares two items. The other functions find a number. They need no function that compares, thus the
 * compiler can write them in line.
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

/**
 * Finds the first item of an array whose `u32` member is not smaller than a key. The array has the sequence of the
 * member. `ARRAY_FIND_FIRST` calls this function and examines the type of the member.
 *
 * @param items The first item. The value can be `NULL` only if `count` is zero.
 * @param count The number of items.
 * @param size The number of bytes of one item.
 * @param offset The position of the member in an item, in bytes.
 * @param key The key.
 * @return The position, from 0 to `count`.
 */
static inline usize array_find_first_member_u32(const void* items, usize count, usize size, usize offset, u32 key) {
    const u8* bytes = (const u8*)items;
    usize start = 0;
    usize end = count;

    ASSERT((items != NULL) || (count == 0));
    while (start < end) {
        usize middle = start + ((end - start) / 2u);

        if (*(const u32*)(const void*)(bytes + (middle * size) + offset) < key) {
            start = middle + 1u;
        } else {
            end = middle;
        }
    }
    return start;
}

/**
 * Finds the first item of an array whose `u32` member is larger than a key. The array has the sequence of the member.
 * `ARRAY_FIND_AFTER` calls this function and examines the type of the member.
 *
 * @param items The first item. The value can be `NULL` only if `count` is zero.
 * @param count The number of items.
 * @param size The number of bytes of one item.
 * @param offset The position of the member in an item, in bytes.
 * @param key The key. No item is larger than `U32_MAX`.
 * @return The position, from 0 to `count`. It is also the number of the items that are not larger than the key.
 */
static inline usize array_find_after_member_u32(const void* items, usize count, usize size, usize offset, u32 key) {
    return (key == U32_MAX) ? count : array_find_first_member_u32(items, count, size, offset, key + 1u);
}

/**
 * Finds the first number of an array of `u32` values that is not smaller than a key. The numbers are in their sequence.
 *
 * @param items The first number. The value can be `NULL` only if `count` is zero.
 * @param count The number of numbers.
 * @param key The key.
 * @return The position, from 0 to `count`.
 */
static inline usize array_find_first_u32(const u32* items, usize count, u32 key) {
    return array_find_first_member_u32(items, count, sizeof(u32), 0, key);
}

/**
 * Finds the first number of an array of `u64` values that is not smaller than a key. The numbers are in their sequence.
 *
 * @param items The first number. The value can be `NULL` only if `count` is zero.
 * @param count The number of numbers.
 * @param key The key.
 * @return The position, from 0 to `count`.
 */
static inline usize array_find_first_u64(const u64* items, usize count, u64 key) {
    usize start = 0;
    usize end = count;

    ASSERT((items != NULL) || (count == 0));
    while (start < end) {
        usize middle = start + ((end - start) / 2u);

        if (items[middle] < key) {
            start = middle + 1u;
        } else {
            end = middle;
        }
    }
    return start;
}

/**
 * The position of a `u32` member in a struct, in bytes. The comparison of the two pointers has no value: the compiler
 * reports it when the member has a different type. The macro evaluates no argument.
 *
 * @param Type The type of the struct.
 * @param Member The name of the member.
 */
#define ARRAY_MEMBER_OFFSET_U32(Type, Member) \
    (COMPILER_OFFSET_OF(Type, Member) + (0u * sizeof((const u32*)0 == &((const Type*)0)->Member)))

/**
 * The items of an array as a pointer to their type. The compiler reports items of a different type. The macro evaluates
 * `Items` one time.
 *
 * @param Type The type of one item.
 * @param Items The first item.
 */
#define ARRAY_ITEMS_OF(Type, Items) (1 ? (Items) : (const Type*)0)

/**
 * Finds the first item of an array of structs whose `u32` member is not smaller than a key. The array has the sequence
 * of the member. The position is also the place where the key can go into the array.
 *
 * The macro evaluates `Items`, `Count`, and `Key` one time each. `Type` and `Member` have no evaluation.
 *
 * @param Type The type of one item.
 * @param Items The first item. The value can be `NULL` only if `Count` is zero.
 * @param Count The number of items.
 * @param Member The name of the member. Its type is `u32`.
 * @param Key The key, a `u32`.
 */
#define ARRAY_FIND_FIRST(Type, Items, Count, Member, Key)                           \
    array_find_first_member_u32(ARRAY_ITEMS_OF(Type, Items), (Count), sizeof(Type), \
                                ARRAY_MEMBER_OFFSET_U32(Type, Member), (Key))

/**
 * Finds the first item of an array of structs whose `u32` member is larger than a key. The array has the sequence of
 * the member. The position is also the number of the items that are not larger than the key.
 *
 * The macro evaluates `Items`, `Count`, and `Key` one time each. `Type` and `Member` have no evaluation.
 *
 * @param Type The type of one item.
 * @param Items The first item. The value can be `NULL` only if `Count` is zero.
 * @param Count The number of items.
 * @param Member The name of the member. Its type is `u32`.
 * @param Key The key, a `u32`.
 */
#define ARRAY_FIND_AFTER(Type, Items, Count, Member, Key)                           \
    array_find_after_member_u32(ARRAY_ITEMS_OF(Type, Items), (Count), sizeof(Type), \
                                ARRAY_MEMBER_OFFSET_U32(Type, Member), (Key))

#endif
