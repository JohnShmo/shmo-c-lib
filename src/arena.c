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
    return arena;
}

void* arena_allocate(Arena* arena, usize size, usize alignment) {
    uptr address;
    usize padding;
    usize remaining;
    u8* part;

    if ((arena == NULL) || (arena->data == NULL) || !IS_POWER_OF_TWO(alignment)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return NULL;
    }
    ASSERT(arena->used <= arena->size);

    /* The padding comes from the address, so that the block itself can have each alignment. */
    address = (uptr)(arena->data + arena->used);
    padding = (usize)((alignment - (address & (alignment - 1))) & (alignment - 1));
    remaining = arena->size - arena->used;
    if ((padding > remaining) || (size > (remaining - padding))) {
        error_code_set(ERROR_CODE_ARENA_FULL);
        return NULL;
    }

    part = arena->data + arena->used + padding;
    arena->used += padding + size;
    memory_zero(part, size);
    return part;
}

void* arena_allocate_array(Arena* arena, usize count, usize size, usize alignment) {
    if ((size != 0) && (count > (USIZE_MAX / size))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return NULL;
    }
    return arena_allocate(arena, count * size, alignment);
}

usize arena_mark_get(const Arena* arena) {
    ASSERT(arena != NULL);
    return arena->used;
}

void arena_reset(Arena* arena, usize mark) {
    ASSERT((arena != NULL) && (mark <= arena->used));
    arena->used = mark;
}
