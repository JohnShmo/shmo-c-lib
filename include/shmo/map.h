#ifndef SHMO_MAP_H
#define SHMO_MAP_H

/**
 * @file
 * Maps from a key to a number, in memory from an arena.
 *
 * A `string_map` has keys that are strings, and a `u64_map` has keys that are numbers. The value
 * of each key is a `u64`. The value can be the position of an item in an array of the program.
 *
 * A map keeps its entries in the sequence in which the program added their keys. Read `entries`
 * from position zero to `count` to examine all of them.
 *
 * A map that is full takes a larger block from its arena and copies its entries. The old block
 * stays in the arena until the caller resets it. All blocks together have less than two times the
 * size of the last block. Refer to docs/base-layer.md.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/string_utilities.h"

/** The largest number of entries of a map. */
#define MAP_COUNT_MAX ((usize)1 << 30)

/** One entry of a `string_map`. */
typedef struct string_map_entry {
    /** The key. The map does not copy its bytes. */
    string key;
    /** The value. A program can change it. */
    u64 value;
    /** The hash value of the key. */
    u64 hash;
} string_map_entry;

/** A map from strings to numbers. */
typedef struct string_map {
    /** The entries, in the sequence of their keys. `NULL` shows that `string_map_make` failed. */
    string_map_entry* entries;
    /** The number of entries. */
    usize count;
    /** The number of entries for which the map has memory. */
    usize capacity;
    /** The table that finds the entry of a key. Each slot has the position of an entry plus one, or zero. */
    u32* slots;
    /** The number of slots minus one. The number of slots is a power of two. */
    usize slot_mask;
    /** The arena that gives the memory. */
    arena* memory;
} string_map;

/** One entry of a `u64_map`. */
typedef struct u64_map_entry {
    /** The key. */
    u64 key;
    /** The value. A program can change it. */
    u64 value;
} u64_map_entry;

/** A map from numbers to numbers. */
typedef struct u64_map {
    /** The entries, in the sequence of their keys. `NULL` shows that `u64_map_make` failed. */
    u64_map_entry* entries;
    /** The number of entries. */
    usize count;
    /** The number of entries for which the map has memory. */
    usize capacity;
    /** The table that finds the entry of a key. Each slot has the position of an entry plus one, or zero. */
    u32* slots;
    /** The number of slots minus one. The number of slots is a power of two. */
    usize slot_mask;
    /** The arena that gives the memory. */
    arena* memory;
} u64_map;

/**
 * Makes a map with no entries.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL` or has no block.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the count is larger than `MAP_COUNT_MAX`, or that
 * the size of the memory is too large for a `usize`.
 *
 * @param memory The arena. The map keeps the pointer, and it can take more memory later.
 * @param count The number of keys for which the map takes memory now. Zero is correct.
 * @return The map. Its `entries` are `NULL` on failure.
 */
SHMO_API string_map string_map_make(arena* memory, usize count);

/**
 * Sets the value of a key. A key that the map does not have gets a new entry.
 *
 * The function can fail with these error codes. The map then stays the same.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that `string_map_make` failed, or that the key has
 * bytes and `NULL` data.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the key has bytes in the free bytes of the arena.
 * The codes `ERROR_CODE_ARENA_FULL` and `ERROR_CODE_SIZE_OVERFLOW` show that the map cannot get
 * more memory.
 *
 * @param self The map.
 * @param key The key. Its bytes must stay the same while the map is in use.
 * @param value The value.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 string_map_set(string_map* self, string key, u64 value);

/**
 * Finds the value of a key. A key that the map does not have is not a failure.
 *
 * @param self The map.
 * @param key The key.
 * @param value Receives the value. It does not change if the map does not have the key. It can be `NULL`.
 * @return `TRUE` if the map has the key.
 */
SHMO_API bool32 string_map_find(const string_map* self, string key, u64* value);

/**
 * Makes a map with no entries.
 *
 * The failures are the failures of `string_map_make`.
 *
 * @param memory The arena. The map keeps the pointer, and it can take more memory later.
 * @param count The number of keys for which the map takes memory now. Zero is correct.
 * @return The map. Its `entries` are `NULL` on failure.
 */
SHMO_API u64_map u64_map_make(arena* memory, usize count);

/**
 * Sets the value of a key. A key that the map does not have gets a new entry.
 *
 * The function can fail with these error codes. The map then stays the same.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that `u64_map_make` failed.
 * The codes `ERROR_CODE_ARENA_FULL` and `ERROR_CODE_SIZE_OVERFLOW` show that the map cannot get
 * more memory.
 *
 * @param self The map.
 * @param key The key.
 * @param value The value.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 u64_map_set(u64_map* self, u64 key, u64 value);

/**
 * Finds the value of a key. A key that the map does not have is not a failure.
 *
 * @param self The map.
 * @param key The key.
 * @param value Receives the value. It does not change if the map does not have the key. It can be `NULL`.
 * @return `TRUE` if the map has the key.
 */
SHMO_API bool32 u64_map_find(const u64_map* self, u64 key, u64* value);

#endif
