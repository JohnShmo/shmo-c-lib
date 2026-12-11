/**
 * @file
 * Tests of the arena.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 */

#include "shmo/arena.h"

#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "test.h"

#define TEST_GUARD 0xA5
#define TEST_BLOCK_SIZE 256
#define TEST_BLOCK_ALIGNMENT 64

static u8 testBytes[TEST_BLOCK_SIZE + TEST_BLOCK_ALIGNMENT];

/* The first byte of the test block. Its address is a multiple of `TEST_BLOCK_ALIGNMENT`. */
static u8* test_start(void) { return testBytes + (ALIGN_UP((uptr)testBytes, TEST_BLOCK_ALIGNMENT) - (uptr)testBytes); }

/* Gives an arena for a part of the test block, with each byte of the block set to the guard value. */
static Arena test_arena_prepare(usize offset, usize size) {
    memory_fill(testBytes, TEST_GUARD, sizeof(testBytes));
    return arena_make(memory_span_make(test_start() + offset, size));
}

/* Tells if each byte of a part is zero. */
static bool32 test_is_zero(const u8* part, usize size) {
    for (usize index = 0; index < size; index += 1) {
        if (part[index] != 0) {
            return FALSE;
        }
    }
    return TRUE;
}

/* Tells if the arena did not change. */
static bool32 test_arena_is(const Arena* arena, const u8* data, usize size, usize used) {
    return (arena->data == data) && (arena->size == size) && (arena->used == used);
}

static bool32 test_make(void) {
    Arena arena = test_arena_prepare(0, 100);

    CHECK(test_arena_is(&arena, test_start(), 100, 0));
    CHECK(arena_mark_get(&arena) == 0);

    /* A block that has no data gives an arena that has no bytes. */
    arena = arena_make(memory_span_make(NULL, 100));
    CHECK(test_arena_is(&arena, NULL, 0, 0));
    return TRUE;
}

static bool32 test_parts(void) {
    static const usize ALIGNMENTS[] = {1, 2, 4, 8, 16, 32, 1, 64, 2};
    Arena arena = test_arena_prepare(0, TEST_BLOCK_SIZE);
    usize end = 0;

    error_code_set(ERROR_CODE_RANGE_INVALID);
    for (usize index = 0; index < ARRAY_COUNT(ALIGNMENTS); index += 1) {
        usize alignment = ALIGNMENTS[index];
        usize size = index + 1;
        u8* part = (u8*)arena_allocate(&arena, size, alignment);
        usize offset = (usize)(part - test_start());

        CHECK(part != NULL);
        CHECK(((uptr)part % alignment) == 0);
        CHECK(offset >= end);
        CHECK((offset - end) < alignment);
        CHECK(arena.used == offset + size);
        CHECK(test_is_zero(part, size));
        /* The arena does not write after the part. */
        CHECK(test_start()[offset + size] == TEST_GUARD);
        memory_fill(part, 0x11, size);
        end = offset + size;
    }
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    return TRUE;
}

static bool32 test_alignment_from_address(void) {
    /* The block starts at an odd address. */
    Arena arena = test_arena_prepare(1, 64);
    u8* first = (u8*)arena_allocate(&arena, 1, 1);
    u8* second = (u8*)arena_allocate(&arena, 8, 8);

    CHECK(first == test_start() + 1);
    CHECK(second == test_start() + 8);
    CHECK(arena.used == 15);
    return TRUE;
}

static bool32 test_adjacent(void) {
    Arena arena = test_arena_prepare(3, 32);
    u8* first = (u8*)arena_allocate(&arena, 3, 1);
    u8* second = (u8*)arena_allocate(&arena, 5, 1);
    u8* third = (u8*)arena_allocate(&arena, 0, 1);
    u8* fourth = (u8*)arena_allocate(&arena, 2, 1);

    CHECK(second == first + 3);
    CHECK(third == second + 5);
    CHECK(fourth == third);
    CHECK(arena.used == 10);
    return TRUE;
}

static bool32 test_full(void) {
    Arena arena = test_arena_prepare(0, 16);
    u8* part;

    part = (u8*)arena_allocate(&arena, 16, 8);
    CHECK(part == test_start());

    /* A part of zero bytes at the end of the block is correct. */
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&arena, 0, 1);
    CHECK(part == test_start() + 16);
    CHECK(error_code_get() == ERROR_CODE_NONE);

    part = (u8*)arena_allocate(&arena, 1, 1);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&arena, test_start(), 16, 16));
    CHECK(test_start()[16] == TEST_GUARD);

    /* The padding alone is too large. */
    arena = test_arena_prepare(0, 10);
    CHECK(arena_allocate(&arena, 9, 1) != NULL);
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&arena, 0, 16);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&arena, test_start(), 10, 9));

    /* The part fits, but not with its padding. */
    arena = test_arena_prepare(0, 16);
    CHECK(arena_allocate(&arena, 1, 1) != NULL);
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&arena, 9, 8);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&arena, test_start(), 16, 1));
    CHECK(arena_allocate(&arena, 8, 8) == test_start() + 8);

    /* The largest size. */
    arena = test_arena_prepare(0, 16);
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&arena, USIZE_MAX, 1);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&arena, test_start(), 16, 0));

    /* An arena that has no bytes. */
    arena = test_arena_prepare(0, 0);
    CHECK(arena_allocate(&arena, 0, 1) == test_start());
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&arena, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    return TRUE;
}

static bool32 test_arguments(void) {
    static const usize ALIGNMENTS[] = {0, 3, 6, 12, 24, USIZE_MAX};
    Arena arena = test_arena_prepare(0, 64);
    Arena empty = arena_make(memory_span_make(NULL, 0));

    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(NULL, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));

    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&empty, 0, 1) == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));

    for (usize index = 0; index < ARRAY_COUNT(ALIGNMENTS); index += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(arena_allocate(&arena, 1, ALIGNMENTS[index]) == NULL);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        CHECK(test_arena_is(&arena, test_start(), 64, 0));
    }
    return TRUE;
}

static bool32 test_arrays(void) {
    Arena arena = test_arena_prepare(0, TEST_BLOCK_SIZE);
    u8* first = (u8*)arena_allocate(&arena, 1, 1);
    u64* number = ARENA_ALLOCATE(&arena, u64);
    u32* numbers = ARENA_ALLOCATE_ARRAY(&arena, u32, 5);
    u16* none = ARENA_ALLOCATE_ARRAY(&arena, u16, 0);

    CHECK(first == test_start());
    CHECK(((uptr)number % COMPILER_ALIGN_OF(u64)) == 0);
    CHECK((u8*)numbers == (u8*)number + sizeof(u64));
    CHECK(test_is_zero((const u8*)numbers, 5 * sizeof(u32)));
    CHECK((u8*)none == (u8*)(numbers + 5));

    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_array(&arena, (USIZE_MAX / 4) + 1, 4, 4) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(arena.used == (usize)((u8*)none - test_start()));

    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_array(&arena, USIZE_MAX / 4, 4, 4) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);

    /* A count of zero and an object of zero bytes do not overflow. */
    CHECK(arena_allocate_array(&arena, 0, USIZE_MAX, 1) != NULL);
    CHECK(arena_allocate_array(&arena, USIZE_MAX, 0, 1) != NULL);
    return TRUE;
}

static bool32 test_reset(void) {
    Arena arena = test_arena_prepare(0, 64);
    u8* first = (u8*)arena_allocate(&arena, 4, 1);
    usize mark = arena_mark_get(&arena);
    u8* second = (u8*)arena_allocate(&arena, 20, 4);
    u8* again;

    CHECK((first != NULL) && (second != NULL));
    CHECK(mark == 4);
    memory_fill(first, 0x22, 4);
    memory_fill(second, 0x33, 20);

    arena_reset(&arena, mark);
    CHECK(arena.used == 4);

    /* The arena gives the same bytes again, and each byte is zero. */
    again = (u8*)arena_allocate(&arena, 20, 4);
    CHECK(again == second);
    CHECK(test_is_zero(again, 20));
    CHECK(first[3] == 0x22);

    arena_reset(&arena, 0);
    CHECK(arena_mark_get(&arena) == 0);
    CHECK(arena_allocate(&arena, 64, 1) == first);
    return TRUE;
}

static TestFunction* const TESTS[] = {
    test_make,   test_parts, test_alignment_from_address, test_adjacent, test_full, test_arguments,
    test_arrays, test_reset,
};

i32 main(StringList args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
