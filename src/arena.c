/**
 * @file
 * The arena: a block of memory that gives its bytes in parts.
 */

#include "shmo/arena.h"

#include "shmo/error_code.h"

Arena arena_make(Span block) {
    Arena arena;

    arena.data = (u8*)block.data;
    arena.size = (block.data != NULL) ? block.size : 0;
    arena.used = 0;
    arena.reserved = 0;
    arena.commit = NULL;
    return arena;
}

Arena arena_make_reserved(Span block, ArenaCommitFunction commit) {
    Arena arena = arena_make(block);

    arena.reserved = arena.size;
    arena.size = 0;
    arena.commit = commit;
    return arena;
}

/* Makes the usable bytes of a reserved arena reach an end that is not after the block. */
static bool32 arena_commit(Arena* arena, usize end) {
    Span block = memory_span_make(arena->data, arena->reserved);
    usize rest = end % ARENA_COMMIT_UNIT;
    usize needed = end;
    usize doubled;

    ASSERT(arena->commit != NULL);
    if (rest != 0) {
        needed = ((arena->reserved - end) > (ARENA_COMMIT_UNIT - rest)) ? (end + (ARENA_COMMIT_UNIT - rest))
                                                                        : arena->reserved;
    }
    doubled = (arena->size > (arena->reserved / 2)) ? arena->reserved : (arena->size * 2);
    if (doubled > needed) {
        ErrorCode code = error_code_get();

        if (arena->commit(block, doubled)) {
            arena->size = doubled;
            return TRUE;
        }
        /* The bytes of the part can still become usable. The refusal of the larger size is not a failure. */
        error_code_set(code);
    }
    if (!arena->commit(block, needed)) {
        return FALSE;
    }
    arena->size = needed;
    return TRUE;
}

void* arena_allocate_uninitialized(Arena* arena, usize size, usize alignment) {
    uptr address;
    usize limit;
    usize padding;
    usize remaining;
    usize end;
    u8* part;

    if ((arena == NULL) || (arena->data == NULL) || !IS_POWER_OF_TWO(alignment)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return NULL;
    }
    limit = (arena->commit != NULL) ? arena->reserved : arena->size;
    ASSERT((arena->used <= arena->size) && (arena->size <= limit));

    /* The padding comes from the address, so that the block itself can have each alignment. */
    address = (uptr)(arena->data + arena->used);
    padding = (usize)((alignment - (address & (alignment - 1))) & (alignment - 1));
    remaining = limit - arena->used;
    if ((padding > remaining) || (size > (remaining - padding))) {
        error_code_set(ERROR_CODE_ARENA_FULL);
        return NULL;
    }

    end = arena->used + padding + size;
    if ((end > arena->size) && !arena_commit(arena, end)) {
        error_code_set(ERROR_CODE_ARENA_FULL);
        return NULL;
    }
    part = arena->data + arena->used + padding;
    arena->used = end;
    return part;
}

void* arena_allocate(Arena* arena, usize size, usize alignment) {
    void* part = arena_allocate_uninitialized(arena, size, alignment);

    if (part != NULL) {
        memory_zero(part, size);
    }
    return part;
}

void* arena_allocate_array(Arena* arena, usize count, usize size, usize alignment) {
    if ((size != 0) && (count > (USIZE_MAX / size))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return NULL;
    }
    return arena_allocate(arena, count * size, alignment);
}

void* arena_allocate_array_uninitialized(Arena* arena, usize count, usize size, usize alignment) {
    if ((size != 0) && (count > (USIZE_MAX / size))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return NULL;
    }
    return arena_allocate_uninitialized(arena, count * size, alignment);
}

usize arena_mark_get(const Arena* arena) {
    ASSERT(arena != NULL);
    return arena->used;
}

void arena_reset(Arena* arena, usize mark) {
    ASSERT((arena != NULL) && (mark <= arena->used));
    arena->used = mark;
}
