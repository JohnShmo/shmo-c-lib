#ifndef SHMO_COLLECTION_H
#define SHMO_COLLECTION_H

/**
 * @file
 * The collection types.
 *
 * A collection is a sequence of items of one type. It refers to memory that it does not own.
 * A `List` is a collection of items that a function can read but cannot change.
 * An `Array` is a collection of items that a function can change.
 *
 * Each collection has the members `data` and `size`. The member `data` points to the first
 * item. The member `size` is the number of items, and not the number of bytes.
 */

#include "shmo/base.h"

/**
 * Defines the `List` type and the `Array` type of one item type, and their functions.
 * Use it at file scope after the definition of the item type, and put a semicolon after it.
 *
 * For the names `Item` and `item`, the macro defines two types and three functions.
 * The type `ItemList` is a collection of items that a function cannot change.
 * The type `ItemArray` is a collection of items that a function can change.
 * The function `item_list_make(data, size)` makes an `ItemList` from its parts.
 * The function `item_array_make(data, size)` makes an `ItemArray` from its parts.
 * The function `item_list_from_array(array)` gives the items of an `ItemArray` as an `ItemList`.
 *
 * A macro in the two names does not expand.
 *
 * @param type The type of one item.
 * @param typeName The start of each type name, in `PascalCase`.
 * @param functionName The start of each function name, in `snake_case`.
 */
#define COLLECTION_TYPEDEF(type, typeName, functionName)                                  \
    typedef struct typeName##List {                                                       \
        const type* data;                                                                 \
        usize size;                                                                       \
    } typeName##List;                                                                     \
                                                                                          \
    typedef struct typeName##Array {                                                      \
        type* data;                                                                       \
        usize size;                                                                       \
    } typeName##Array;                                                                    \
                                                                                          \
    static inline typeName##List functionName##_list_make(const type* data, usize size) { \
        typeName##List list;                                                              \
                                                                                          \
        list.data = data;                                                                 \
        list.size = size;                                                                 \
        return list;                                                                      \
    }                                                                                     \
                                                                                          \
    static inline typeName##Array functionName##_array_make(type* data, usize size) {     \
        typeName##Array array;                                                            \
                                                                                          \
        array.data = data;                                                                \
        array.size = size;                                                                \
        return array;                                                                     \
    }                                                                                     \
                                                                                          \
    static inline typeName##List functionName##_list_from_array(typeName##Array array) {  \
        return functionName##_list_make(array.data, array.size);                          \
    }                                                                                     \
                                                                                          \
    struct typeName##Array

/** The collections of `u8` values. */
COLLECTION_TYPEDEF(u8, U8, u8);

/** The collections of `u32` values. */
COLLECTION_TYPEDEF(u32, U32, u32);

/** The collections of `u64` values. */
COLLECTION_TYPEDEF(u64, U64, u64);

#endif
