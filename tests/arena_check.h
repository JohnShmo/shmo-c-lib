#ifndef SHMO_ARENA_CHECK_H
#define SHMO_ARENA_CHECK_H

/**
 * @file
 * The examination of the functions that have the suffix `_in_arena`.
 *
 * `test_arena_check` calls one function with many different arenas. The function that a test
 * gives to it compares the result with the result of the function that has a destination.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "test.h"

/** The largest number of bytes that a function can take from the arena of a test. */
#define TEST_ARENA_RESULT_MAX KILOBYTES(16)

/** The alignment of the block of each arena of a test. */
#define TEST_ARENA_BLOCK_ALIGNMENT 64
/** The value of each byte that a function did not write. */
#define TEST_ARENA_GUARD 0xA5
/** The number of bytes after an arena that the tests examine. */
#define TEST_ARENA_REST 32

/**
 * Calls a function that has the suffix `_in_arena`.
 *
 * @param memory The arena for the call.
 * @param input The arguments that the test gave to `test_arena_check`.
 * @param result Receives the bytes that the function took. The data is `NULL` if the function failed.
 * @return `FALSE` if the function gave a result that is not correct.
 */
typedef bool32 test_arena_function(arena* memory, const void* input, span* result);

/** The memory of the arenas. `test_arena_make` uses it again for each arena. */
static u8 test_arena_bytes[(2 * TEST_ARENA_RESULT_MAX) + (4 * TEST_ARENA_BLOCK_ALIGNMENT)];
/** The copy of a result during a second call. */
static u8 test_arena_saved[TEST_ARENA_RESULT_MAX];

/** The commit function of the reserved arenas. The block of the tests is always usable. */
static inline bool32 test_arena_commit(span block, usize size) { return (block.data != NULL) && (size <= block.size); }

/**
 * Makes an arena whose first `used` bytes are not free. Each byte of the block and after it gets the guard value.
 */
static inline arena test_arena_make(usize used, usize size, bool32 reserved) {
    u8* start =
        test_arena_bytes + (ALIGN_UP((uptr)test_arena_bytes, TEST_ARENA_BLOCK_ALIGNMENT) - (uptr)test_arena_bytes);
    span block = memory_make_span(start, size);
    arena memory = reserved ? arena_make_reserved(block, test_arena_commit) : arena_make(block);

    memory_fill(start, TEST_ARENA_GUARD, size + TEST_ARENA_REST);
    (void)arena_allocate_uninitialized(&memory, used, 1);
    return memory;
}

/** Tells if each byte of a range of the block of an arena has the guard value. */
static inline bool32 test_arena_is_guard(const arena* memory, usize start, usize end) {
    for (usize index = start; index < end; index += 1) {
        if (memory->data[index] != TEST_ARENA_GUARD) {
            return FALSE;
        }
    }
    return TRUE;
}

/** Examines one call that must give `code` and must not change the arena. */
static inline bool32 test_arena_failure_is(test_arena_function* function, const void* input, arena* memory,
                                           error_code code) {
    span result = memory_make_span(NULL, 0);
    usize used = (memory != NULL) ? memory->used : 0;

    error_code_set(ERROR_CODE_NONE);
    CHECK(function(memory, input, &result));
    CHECK(result.data == NULL);
    CHECK(error_code_get() == code);
    CHECK((memory == NULL) || (memory->used == used));
    return TRUE;
}

/**
 * Examines a function with an arena that has exactly sufficient bytes, more bytes, and one byte less. The arenas have
 * different first free addresses, and have a block that is usable or a block that is only reserved.
 *
 * @param function The function that does the call.
 * @param input The arguments of the call. The call must be correct.
 * @param size The number of bytes that the function must take, without the padding.
 * @param alignment The alignment of the result.
 */
static inline bool32 test_arena_check(test_arena_function* function, const void* input, usize size, usize alignment) {
    static const usize STARTS[] = {0, 1, 24};
    arena none = arena_make(memory_make_span(NULL, 0));

    CHECK(size <= TEST_ARENA_RESULT_MAX);
    CHECK(test_arena_failure_is(function, input, NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_arena_failure_is(function, input, &none, ERROR_CODE_ARGUMENT_INVALID));
    for (usize index = 0; index < (2 * ARRAY_COUNT(STARTS)); index += 1) {
        bool32 reserved = (index % 2) != 0;
        usize used = STARTS[index / 2];
        usize start = ALIGN_UP(used, alignment);
        usize total = start + size;
        arena memory = test_arena_make(used, total, reserved);
        span result = memory_make_span(NULL, 0);
        span next = memory_make_span(NULL, 0);

        /* The arena has exactly sufficient bytes. A success does not change the error code. */
        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK(function(&memory, input, &result));
        CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK((result.data == (memory.data + start)) && (result.size == size));
        CHECK(memory.used == total);
        CHECK(test_arena_is_guard(&memory, 0, start));
        CHECK(test_arena_is_guard(&memory, total, total + TEST_ARENA_REST));

        /* The arena has one byte less. */
        if (total > used) {
            memory = test_arena_make(used, total - 1, reserved);
            CHECK(test_arena_failure_is(function, input, &memory, ERROR_CODE_ARENA_FULL));
            CHECK(test_arena_is_guard(&memory, 0, used));
            CHECK(test_arena_is_guard(&memory, total - 1, total - 1 + TEST_ARENA_REST));
        }

        /* The arena has more bytes. A second result does not change the first result. */
        memory = test_arena_make(used, ALIGN_UP(total, alignment) + size + 1, reserved);
        CHECK(function(&memory, input, &result));
        CHECK((result.data == (memory.data + start)) && (memory.used == total));
        if (size > 0) {
            memory_copy(test_arena_saved, result.data, size);
        }
        CHECK(function(&memory, input, &next));
        CHECK((next.data == (memory.data + ALIGN_UP(total, alignment))) && (next.size == size));
        CHECK((size == 0) || memory_match(test_arena_saved, result.data, size));
    }
    return TRUE;
}

#endif
