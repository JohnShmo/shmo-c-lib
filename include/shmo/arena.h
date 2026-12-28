#ifndef SHMO_ARENA_H
#define SHMO_ARENA_H

/**
 * @file
 * The arena: a block of memory that gives its bytes in parts, from the start to the end.
 *
 * The caller owns the block, and gives it to `arena_make`. A function that cannot know the
 * size of its result before it does the work gets an `arena*` as its first parameter. It takes
 * the memory for its result from the arena. Refer to docs/interface-rules.md.
 *
 * A reserved block can also make an arena. `arena_make_reserved` gets the block and a function
 * that makes bytes of the block usable. The arena calls that function when it needs more bytes.
 *
 * Each byte of a part is zero. A part stays correct until the caller resets the arena to a mark
 * before the part. Two parts that have the alignment 1 and that follow each other are adjacent.
 */

#include "shmo/base.h"
#include "shmo/memory_utilities.h"

/**
 * An arena from `arena_make_reserved` asks for a multiple of this number of bytes, or for all
 * bytes of its block.
 */
#define ARENA_COMMIT_UNIT KILOBYTES(64)

/**
 * A function that makes the first bytes of a block usable. `platform_memory_commit` has this
 * type.
 *
 * @param block The block of the arena.
 * @param size The number of bytes from the start of the block that must be usable.
 * @return `TRUE` on success. `FALSE` on failure.
 */
typedef bool32 (*arena_commit_function)(span block, usize size);

/**
 * A block of memory that gives its bytes in parts.
 *
 * An arena that has no commit function uses only its `size` bytes. Thus an arena that has its
 * `data` and its `size`, and zero in each other member, is equal to an arena from `arena_make`.
 */
typedef struct arena {
    /** The first byte of the block. */
    u8* data;
    /** The number of usable bytes at the start of the block. */
    usize size;
    /** The number of bytes from the start of the block to the first free byte. */
    usize used;
    /** The number of bytes in a reserved block. Zero for an arena from `arena_make`. */
    usize reserved;
    /** The function that makes more bytes of a reserved block usable, or `NULL`. */
    arena_commit_function commit;
} arena;

/** Gives a part for one object of a type, or `NULL` on failure. */
#define ARENA_ALLOCATE(Arena, Type) ((Type*)arena_allocate((Arena), sizeof(Type), COMPILER_ALIGN_OF(Type)))

/** Gives a part for `Count` objects of a type, or `NULL` on failure. */
#define ARENA_ALLOCATE_ARRAY(Arena, Type, Count) \
    ((Type*)arena_allocate_array((Arena), (Count), sizeof(Type), COMPILER_ALIGN_OF(Type)))

/** Gives a part for `Count` objects of a type whose bytes the caller writes, or `NULL` on failure. */
#define ARENA_ALLOCATE_ARRAY_UNINITIALIZED(Arena, Type, Count) \
    ((Type*)arena_allocate_array_uninitialized((Arena), (Count), sizeof(Type), COMPILER_ALIGN_OF(Type)))

/**
 * Makes an arena from a block. All bytes of the block are free and usable. The arena has no
 * commit function.
 *
 * @param block The block. The caller keeps it until it stops the use of the arena.
 * @return The arena.
 */
SHMO_API arena arena_make(span block);

/**
 * Makes an arena from a reserved block. All bytes of the block are free, and no byte is usable.
 * The member `size` of the arena starts at zero, and the member `reserved` has the size of the
 * block.
 *
 * When a part needs bytes after the usable bytes, the arena calls the commit function. It asks
 * for two times the usable bytes. If the part needs more bytes, or if the function fails, the
 * arena asks for the bytes of the part. It rounds that number up to a multiple of
 * `ARENA_COMMIT_UNIT`. The arena does not ask for more bytes than the block has.
 *
 * @param block The block. The caller keeps it until it stops the use of the arena.
 * @param commit The function that makes bytes of the block usable. `NULL` gives an arena that
 *        cannot make bytes usable.
 * @return The arena.
 */
SHMO_API arena arena_make_reserved(span block, arena_commit_function commit);

/**
 * Takes a part from the free bytes of an arena. Each byte of the part is zero.
 *
 * The part starts at the first free address that the alignment permits. The bytes between the
 * last part and the new part are not free after the call.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`, that its data is
 * `NULL`, or that the alignment is not a power of two.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes for the part.
 * The code also shows that the commit function cannot make the bytes of the part usable.
 *
 * @param arena The arena.
 * @param size The number of bytes of the part. Zero gives an address and takes no bytes.
 * @param alignment The alignment of the part in bytes. It must be a power of two.
 * @return The first byte of the part, or `NULL` on failure. On failure, the arena does not change.
 */
SHMO_API void* arena_allocate(arena* self, usize size, usize alignment);

/**
 * Takes a part for a number of objects from the free bytes of an arena.
 *
 * The function can fail with the error codes of `arena_allocate`, and with this error code.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the size of the part is too large for a `usize`.
 *
 * @param arena The arena.
 * @param count The number of objects.
 * @param size The number of bytes of one object.
 * @param alignment The alignment of one object in bytes. It must be a power of two.
 * @return The first byte of the part, or `NULL` on failure. On failure, the arena does not change.
 */
SHMO_API void* arena_allocate_array(arena* self, usize count, usize size, usize alignment);

/**
 * Takes a part from the free bytes of an arena, as `arena_allocate` does, but does not set its bytes. A byte of the
 * part can hold a value from an earlier part. Use it only for a part whose bytes the caller writes before it reads
 * them.
 *
 * The function can fail with the error codes of `arena_allocate`.
 *
 * @param arena The arena.
 * @param size The number of bytes of the part. Zero gives an address and takes no bytes.
 * @param alignment The alignment of the part in bytes. It must be a power of two.
 * @return The first byte of the part, or `NULL` on failure. On failure, the arena does not change.
 */
SHMO_API void* arena_allocate_uninitialized(arena* self, usize size, usize alignment);

/**
 * Takes a part for a number of objects from the free bytes of an arena, as `arena_allocate_array` does, but does not
 * set its bytes. Use it only for a part whose bytes the caller writes before it reads them.
 *
 * The function can fail with the error codes of `arena_allocate_array`.
 *
 * @param arena The arena.
 * @param count The number of objects.
 * @param size The number of bytes of one object.
 * @param alignment The alignment of one object in bytes. It must be a power of two.
 * @return The first byte of the part, or `NULL` on failure. On failure, the arena does not change.
 */
SHMO_API void* arena_allocate_array_uninitialized(arena* self, usize count, usize size, usize alignment);

/**
 * Gives the free bytes of an arena. The next part comes from these bytes, and the function does not take them. In an
 * arena from `arena_make_reserved`, some of the bytes can be not usable yet.
 *
 * @param self The arena, or `NULL`.
 * @return The free bytes. An arena that is `NULL` or that has no block gives a `span` that has `NULL` data.
 */
SHMO_API span arena_get_free(const arena* self);

/**
 * Gives the mark of the free bytes of an arena. `arena_reset` with the mark makes free each
 * part that the arena gives after this call.
 *
 * @param arena The arena.
 * @return The mark.
 */
SHMO_API usize arena_get_mark(const arena* self);

/** The value that a debug build writes into each byte of a part that goes back to its arena. */
#define ARENA_FREE_PATTERN 0xA5

/**
 * Makes free each part that an arena gave after a mark. A debug build writes `ARENA_FREE_PATTERN` into the bytes of
 * these parts. Thus a use of such a part after the call does not find its old values.
 *
 * @param arena The arena.
 * @param mark A mark that `arena_get_mark` gave for this arena. It must not be after the
 *        mark of the free bytes.
 */
SHMO_API void arena_reset(arena* self, usize mark);

/**
 * Makes free each part that an arena gave after a mark, but keeps the bytes of one result. The bytes move to the start
 * of the free bytes. Thus only the pointer that the function gives is correct after the call.
 *
 * @param self The arena.
 * @param mark A mark that `arena_get_mark` gave for this arena. It must not be after the
 *        mark of the free bytes.
 * @param part The first byte of the result, in a part that the arena gave after the mark. `NULL` keeps nothing.
 * @param size The number of the bytes of the result.
 * @param alignment The alignment of the result in bytes. It must be a power of two, and `part` must have it.
 * @return The new place of the result, or `NULL` if `part` is `NULL`.
 */
SHMO_API void* arena_reset_keep(arena* self, usize mark, const void* part, usize size, usize alignment);

#endif
