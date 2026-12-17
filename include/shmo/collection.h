#ifndef SHMO_COLLECTION_H
#define SHMO_COLLECTION_H

/**
 * @file
 * The collection types.
 *
 * A collection is a sequence of items of one type. It refers to memory that it does not own.
 * A `list` is a collection of items that a function can read but cannot change.
 * An `array` is a collection of items that a function can change.
 *
 * Each collection has the members `data` and `size`. The member `data` points to the first
 * item. The member `size` is the number of items, and not the number of bytes.
 */

#include "shmo/base.h"

/**
 * Defines the `list` type and the `array` type of one item type, and their functions.
 * Use it at file scope after the definition of the item type, and put a semicolon after it.
 *
 * For the name `item`, the macro defines two types and three functions.
 * The type `item_list` is a collection of items that a function cannot change.
 * The type `item_array` is a collection of items that a function can change.
 * The function `item_list_make(data, size)` makes an `item_list` from its parts.
 * The function `item_array_make(data, size)` makes an `item_array` from its parts.
 * The function `item_list_from_array(array)` gives the items of an `item_array` as an `item_list`.
 *
 * A macro in the name does not expand.
 *
 * @param Type The type of one item.
 * @param Name The start of each type name and of each function name.
 */
#define COLLECTION_TYPEDEF(Type, Name)                                         \
    typedef struct Name##_list {                                               \
        const Type* data;                                                      \
        usize size;                                                            \
    } Name##_list;                                                             \
                                                                               \
    typedef struct Name##_array {                                              \
        Type* data;                                                            \
        usize size;                                                            \
    } Name##_array;                                                            \
                                                                               \
    static inline Name##_list Name##_list_make(const Type* data, usize size) { \
        Name##_list list;                                                      \
                                                                               \
        list.data = data;                                                      \
        list.size = size;                                                      \
        return list;                                                           \
    }                                                                          \
                                                                               \
    static inline Name##_array Name##_array_make(Type* data, usize size) {     \
        Name##_array array;                                                    \
                                                                               \
        array.data = data;                                                     \
        array.size = size;                                                     \
        return array;                                                          \
    }                                                                          \
                                                                               \
    static inline Name##_list Name##_list_from_array(Name##_array array) {     \
        return Name##_list_make(array.data, array.size);                       \
    }                                                                          \
                                                                               \
    struct Name##_array

/** The collections of `u8` values. */
COLLECTION_TYPEDEF(u8, u8);

/** The collections of `u32` values. */
COLLECTION_TYPEDEF(u32, u32);

/** The collections of `u64` values. */
COLLECTION_TYPEDEF(u64, u64);

#endif
