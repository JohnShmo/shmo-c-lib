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

/* The block of the reserved arenas. The commit function of the tests does not change the
 * access rights of its pages. Thus each byte of the block is usable. */
#define TEST_RESERVED_SIZE KILOBYTES(512)
static u8 testReserved[TEST_RESERVED_SIZE];

/* The sizes that the commit function of the tests got, and the number of calls. */
static usize testCommitSizes[8];
static usize testCommitCount;

/* The commit function of the tests refuses a size that is larger than this value. */
static usize testCommitLimit;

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

/* A commit function that keeps the size of each call. It refuses a size that is larger than the
 * limit or than the block. */
static bool32 test_commit(Span block, usize size) {
    if (testCommitCount < ARRAY_COUNT(testCommitSizes)) {
        testCommitSizes[testCommitCount] = size;
    }
    testCommitCount += 1;
    if ((block.data != testReserved) || (size > block.size) || (size > testCommitLimit)) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return FALSE;
    }
    return TRUE;
}

/* Gives a reserved arena for the first bytes of the reserved block, with each byte of the block
 * set to the guard value. */
static Arena test_reserved_prepare(usize size, usize limit) {
    memory_fill(testReserved, TEST_GUARD, sizeof(testReserved));
    testCommitCount = 0;
    testCommitLimit = limit;
    return arena_make_reserved(memory_span_make(testReserved, size), test_commit);
}

/* Tells if the calls of the commit function got these sizes. */
static bool32 test_commits_are(const usize* sizes, usize count) {
    if (testCommitCount != count) {
        return FALSE;
    }
    for (usize index = 0; index < count; index += 1) {
        if (testCommitSizes[index] != sizes[index]) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_make(void) {
    Arena arena = test_arena_prepare(0, 100);

    CHECK(test_arena_is(&arena, test_start(), 100, 0));
    CHECK(arena_mark_get(&arena) == 0);

    /* The arena has no reserved block and no commit function. */
    CHECK((arena.reserved == 0) && (arena.commit == NULL));

    /* A block that has no data gives an arena that has no bytes. */
    arena = arena_make(memory_span_make(NULL, 100));
    CHECK(test_arena_is(&arena, NULL, 0, 0));
    CHECK((arena.reserved == 0) && (arena.commit == NULL));
    return TRUE;
}

/* A program can make an arena from its members, and it can make the member `size` smaller. */
static bool32 test_members(void) {
    Arena arena;
    u8* part;

    memory_fill(testBytes, TEST_GUARD, sizeof(testBytes));
    memory_zero(&arena, sizeof(arena));
    arena.data = test_start();
    arena.size = 16;
    part = (u8*)arena_allocate(&arena, 16, 1);
    CHECK((part == test_start()) && test_is_zero(part, 16) && (test_start()[16] == TEST_GUARD));
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&arena, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));

    arena = test_arena_prepare(0, 64);
    CHECK(arena_allocate(&arena, 8, 1) == test_start());
    arena.size = arena.used + 4;
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&arena, 5, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&arena, test_start(), 12, 8));
    CHECK(arena_allocate(&arena, 4, 1) == test_start() + 8);
    CHECK(test_start()[12] == TEST_GUARD);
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

/* A part with no initial bytes keeps the bytes of an earlier part. Its failures are those of a usual part. */
static bool32 test_uninitialized(void) {
    Arena arena = test_arena_prepare(0, 64);
    usize mark = arena_mark_get(&arena);
    u8* first = (u8*)arena_allocate(&arena, 8, 1);
    u8* again;
    u32* numbers;

    memory_fill(first, 0x5A, 8);
    arena_reset(&arena, mark);
    again = (u8*)arena_allocate_uninitialized(&arena, 8, 1);
    CHECK((again == first) && (again[0] == 0x5A) && (again[7] == 0x5A));
    numbers = ARENA_ALLOCATE_ARRAY_UNINITIALIZED(&arena, u32, 2);
    CHECK((numbers != NULL) && (((uptr)numbers % COMPILER_ALIGN_OF(u32)) == 0));
    CHECK(arena.used == (usize)((u8*)(numbers + 2) - test_start()));

    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_uninitialized(&arena, 64, 1) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);
    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_uninitialized(&arena, 1, 3) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_array_uninitialized(&arena, (USIZE_MAX / 4) + 1, 4, 4) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(arena.used == (usize)((u8*)(numbers + 2) - test_start()));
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

static bool32 test_reserved_make(void) {
    Arena arena = test_reserved_prepare(KILOBYTES(100), USIZE_MAX);

    CHECK(test_arena_is(&arena, testReserved, 0, 0));
    CHECK((arena.reserved == KILOBYTES(100)) && (arena.commit == test_commit));

    /* A part of zero bytes needs no usable bytes. */
    CHECK(arena_allocate(&arena, 0, 1) == testReserved);
    CHECK(testCommitCount == 0);

    /* A block that has no data gives an arena that has no bytes. */
    arena = arena_make_reserved(memory_span_make(NULL, 100), test_commit);
    CHECK(test_arena_is(&arena, NULL, 0, 0));
    CHECK(arena.reserved == 0);
    return TRUE;
}

static bool32 test_reserved_growth(void) {
    static const usize SIZES[] = {KILOBYTES(64), KILOBYTES(128), KILOBYTES(256), KILOBYTES(512)};
    Arena arena = test_reserved_prepare(TEST_RESERVED_SIZE, USIZE_MAX);
    u8* part;

    /* The first part makes one unit usable. */
    part = (u8*)arena_allocate(&arena, 1, 1);
    CHECK((part == testReserved) && (arena.size == ARENA_COMMIT_UNIT));
    CHECK(test_commits_are(SIZES, 1));
    CHECK((part[0] == 0) && (testReserved[1] == TEST_GUARD));

    /* A part in the usable bytes needs no call. */
    CHECK(arena_allocate(&arena, KILOBYTES(64) - 1, 1) == testReserved + 1);
    CHECK(testCommitCount == 1);

    /* The next byte makes two times the usable bytes usable. */
    part = (u8*)arena_allocate(&arena, 1, 1);
    CHECK((part == testReserved + KILOBYTES(64)) && (arena.size == KILOBYTES(128)));
    CHECK(test_commits_are(SIZES, 2));

    /* The part needs 192 KiB, which is less than two times the usable bytes. */
    part = (u8*)arena_allocate(&arena, KILOBYTES(64), 1);
    CHECK((part == testReserved + KILOBYTES(64) + 1) && (arena.size == KILOBYTES(256)));
    CHECK(test_commits_are(SIZES, 3));
    CHECK(test_is_zero(part, KILOBYTES(64)) && (part[KILOBYTES(64)] == TEST_GUARD));

    /* The last part takes all bytes of the block. */
    part = (u8*)arena_allocate(&arena, TEST_RESERVED_SIZE - arena.used, 1);
    CHECK((part != NULL) && (arena.used == TEST_RESERVED_SIZE) && (arena.size == TEST_RESERVED_SIZE));
    CHECK(test_commits_are(SIZES, 4));

    /* A full arena makes no call. */
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&arena, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(testCommitCount == 4);
    return TRUE;
}

static bool32 test_reserved_large_part(void) {
    static const usize SIZES[] = {KILOBYTES(64), KILOBYTES(320)};
    Arena arena = test_reserved_prepare(TEST_RESERVED_SIZE, USIZE_MAX);

    CHECK(arena_allocate(&arena, 10, 1) == testReserved);

    /* The part needs more than two times the usable bytes. The arena rounds the end of the part
     * up to a unit. */
    CHECK(arena_allocate(&arena, KILOBYTES(300), 1) == testReserved + 10);
    CHECK(arena.size == KILOBYTES(320));
    CHECK(test_commits_are(SIZES, 2));
    return TRUE;
}

static bool32 test_reserved_end(void) {
    static const usize SIZES[] = {KILOBYTES(64), KILOBYTES(100)};
    Arena arena = test_reserved_prepare(KILOBYTES(100), USIZE_MAX);

    /* The block is not a multiple of the unit. The arena does not ask for bytes after it. */
    CHECK(arena_allocate(&arena, KILOBYTES(64), 1) == testReserved);
    CHECK(arena_allocate(&arena, 1, 1) == testReserved + KILOBYTES(64));
    CHECK(arena.size == KILOBYTES(100));
    CHECK(test_commits_are(SIZES, 2));
    CHECK(testReserved[KILOBYTES(100)] == TEST_GUARD);

    /* A block that is smaller than one unit. */
    arena = test_reserved_prepare(100, USIZE_MAX);
    CHECK(arena_allocate(&arena, 1, 1) == testReserved);
    CHECK((arena.size == 100) && (testCommitCount == 1) && (testCommitSizes[0] == 100));
    return TRUE;
}

static bool32 test_reserved_refused(void) {
    static const usize SIZES[] = {KILOBYTES(64),  KILOBYTES(128), KILOBYTES(256),
                                  KILOBYTES(192), KILOBYTES(384), KILOBYTES(256)};
    Arena arena = test_reserved_prepare(TEST_RESERVED_SIZE, KILOBYTES(192));
    u8* part;

    CHECK(arena_allocate(&arena, 1, 1) != NULL);
    CHECK(arena_allocate(&arena, KILOBYTES(64), 1) != NULL);

    /* The function refuses two times the usable bytes. The arena then asks for the bytes that
     * the part needs. The call gives the part, thus the error code of the refusal does not stay. */
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&arena, KILOBYTES(64), 1);
    CHECK((part == testReserved + KILOBYTES(64) + 1) && (arena.size == KILOBYTES(192)));
    CHECK(test_commits_are(SIZES, 4));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    /* The function refuses the two sizes. The arena does not change. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate(&arena, KILOBYTES(64), 1) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);
    CHECK(test_arena_is(&arena, testReserved, KILOBYTES(192), KILOBYTES(128) + 1));
    CHECK(arena.reserved == TEST_RESERVED_SIZE);
    CHECK(test_commits_are(SIZES, 6));

    /* The usable bytes still give parts. */
    CHECK(arena_allocate(&arena, KILOBYTES(64) - 1, 1) == testReserved + KILOBYTES(128) + 1);
    CHECK(testCommitCount == 6);

    /* An arena that has no commit function cannot make bytes usable. */
    arena = arena_make_reserved(memory_span_make(testReserved, TEST_RESERVED_SIZE), NULL);
    CHECK(arena_allocate(&arena, 0, 1) == testReserved);
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&arena, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK((arena.used == 0) && (arena.size == 0) && (arena.reserved == TEST_RESERVED_SIZE));
    return TRUE;
}

static bool32 test_reserved_reset(void) {
    Arena arena = test_reserved_prepare(TEST_RESERVED_SIZE, USIZE_MAX);
    u8* first;
    u8* second;
    u8* again;

    /* Two adjacent parts on the two sides of the end of the usable bytes. */
    CHECK(arena_allocate(&arena, KILOBYTES(64) - 3, 1) == testReserved);
    first = (u8*)arena_allocate(&arena, 3, 1);
    second = (u8*)arena_allocate(&arena, 5, 1);
    CHECK((first != NULL) && (second == first + 3));
    CHECK((arena.size == KILOBYTES(128)) && (testCommitCount == 2));
    memory_fill(first, 0x44, 8);

    /* A reset keeps the usable bytes. The part after the reset is zero. */
    arena_reset(&arena, 0);
    again = (u8*)arena_allocate(&arena, KILOBYTES(64) + 5, 1);
    CHECK((again == testReserved) && test_is_zero(again, KILOBYTES(64) + 5));
    CHECK((arena.size == KILOBYTES(128)) && (testCommitCount == 2));
    return TRUE;
}

static TestFunction* const TESTS[] = {
    test_make,
    test_members,
    test_parts,
    test_alignment_from_address,
    test_adjacent,
    test_full,
    test_arguments,
    test_arrays,
    test_uninitialized,
    test_reset,
    test_reserved_make,
    test_reserved_growth,
    test_reserved_large_part,
    test_reserved_end,
    test_reserved_refused,
    test_reserved_reset,
};

i32 main(StringList args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
