/**
 * @file
 * The arena: a block of memory that gives its bytes in parts.
 */

#include "shmo/arena.h"

#include "shmo/error_code.h"

arena arena_make(span block) {
    arena memory;

    memory.data = (u8*)block.data;
    memory.size = (block.data != NULL) ? block.size : 0;
    memory.used = 0;
    memory.reserved = 0;
    memory.commit = NULL;
    return memory;
}

arena arena_make_reserved(span block, arena_commit_function commit) {
    arena memory = arena_make(block);

    memory.reserved = memory.size;
    memory.size = 0;
    memory.commit = commit;
    return memory;
}

/* Gives the number of bytes that the arena can give, from the start of its block. */
static usize arena_get_limit(const arena* self) { return (self->commit != NULL) ? self->reserved : self->size; }

/* Makes the usable bytes of a reserved arena reach an end that is not after the block. */
static bool32 arena_commit(arena* self, usize end) {
    span block = memory_make_span(self->data, self->reserved);
    usize rest = end % ARENA_COMMIT_UNIT;
    usize needed = end;
    usize doubled;

    ASSERT(self->commit != NULL);
    if (rest != 0) {
        needed =
            ((self->reserved - end) > (ARENA_COMMIT_UNIT - rest)) ? (end + (ARENA_COMMIT_UNIT - rest)) : self->reserved;
    }
    doubled = (self->size > (self->reserved / 2)) ? self->reserved : (self->size * 2);
    if (doubled > needed) {
        error_code code = error_code_get();

        if (self->commit(block, doubled)) {
            self->size = doubled;
            return TRUE;
        }
        /* The bytes of the part can still become usable. The refusal of the larger size is not a failure. */
        error_code_set(code);
    }
    if (!self->commit(block, needed)) {
        return FALSE;
    }
    self->size = needed;
    return TRUE;
}

void* arena_allocate_uninitialized(arena* self, usize size, usize alignment) {
    uptr address;
    usize limit;
    usize padding;
    usize remaining;
    usize end;
    u8* part;

    if ((self == NULL) || (self->data == NULL) || !IS_POWER_OF_TWO(alignment)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return NULL;
    }
    limit = arena_get_limit(self);
    ASSERT((self->used <= self->size) && (self->size <= limit));

    /* The padding comes from the address, so that the block itself can have each alignment. */
    address = (uptr)(self->data + self->used);
    padding = (usize)((alignment - (address & (alignment - 1))) & (alignment - 1));
    remaining = limit - self->used;
    if ((padding > remaining) || (size > (remaining - padding))) {
        error_code_set(ERROR_CODE_ARENA_FULL);
        return NULL;
    }

    end = self->used + padding + size;
    if ((end > self->size) && !arena_commit(self, end)) {
        error_code_set(ERROR_CODE_ARENA_FULL);
        return NULL;
    }
    part = self->data + self->used + padding;
    self->used = end;
    return part;
}

void* arena_allocate(arena* self, usize size, usize alignment) {
    void* part = arena_allocate_uninitialized(self, size, alignment);

    if (part != NULL) {
        memory_zero(part, size);
    }
    return part;
}

void* arena_allocate_array(arena* self, usize count, usize size, usize alignment) {
    if ((size != 0) && (count > (USIZE_MAX / size))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return NULL;
    }
    return arena_allocate(self, count * size, alignment);
}

void* arena_allocate_array_uninitialized(arena* self, usize count, usize size, usize alignment) {
    if ((size != 0) && (count > (USIZE_MAX / size))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return NULL;
    }
    return arena_allocate_uninitialized(self, count * size, alignment);
}

span arena_get_free(const arena* self) {
    if ((self == NULL) || (self->data == NULL)) {
        return memory_make_span(NULL, 0);
    }
    return memory_make_span(self->data + self->used, arena_get_limit(self) - self->used);
}

usize arena_get_mark(const arena* self) {
    ASSERT(self != NULL);
    return self->used;
}

/*
 * Makes free the bytes from a new end to the old end. A debug build writes the pattern into them: a use after that
 * finds the pattern, not the old values.
 */
static void arena_end_set(arena* self, usize end) {
#if BUILD_DEBUG
    memory_fill(self->data + end, ARENA_FREE_PATTERN, self->used - end);
#endif
    self->used = end;
}

void arena_reset(arena* self, usize mark) {
    ASSERT((self != NULL) && (mark <= self->used));
    if (mark < self->used) {
        arena_end_set(self, mark);
    }
}

void* arena_reset_keep(arena* self, usize mark, const void* part, usize size, usize alignment) {
    usize start;

    ASSERT((self != NULL) && (mark <= self->used) && IS_POWER_OF_TWO(alignment));
    if (part == NULL) {
        arena_reset(self, mark);
        return NULL;
    }
    start = (usize)(ALIGN_UP((uptr)(self->data + mark), alignment) - (uptr)self->data);
    ASSERT(((const u8*)part >= (self->data + start)) && (size <= (usize)((self->data + self->used) - (const u8*)part)));
    memory_move(self->data + start, part, size);
    arena_end_set(self, start + size);
    return self->data + start;
}
