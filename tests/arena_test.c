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

static u8 test_bytes[TEST_BLOCK_SIZE + TEST_BLOCK_ALIGNMENT];

/* The block of the reserved arenas. The commit function of the tests does not change the
 * access rights of its pages. Thus each byte of the block is usable. */
#define TEST_RESERVED_SIZE KILOBYTES(512)
static u8 test_reserved[TEST_RESERVED_SIZE];

/* The sizes that the commit function of the tests got, and the number of calls. */
static usize test_commit_sizes[8];
static usize test_commit_count;

/* The commit function of the tests refuses a size that is larger than this value. */
static usize test_commit_limit;

/* The first byte of the test block. Its address is a multiple of `TEST_BLOCK_ALIGNMENT`. */
static u8* test_start(void) {
    return test_bytes + (ALIGN_UP((uptr)test_bytes, TEST_BLOCK_ALIGNMENT) - (uptr)test_bytes);
}

/* Gives an arena for a part of the test block, with each byte of the block set to the guard value. */
static arena test_arena_prepare(usize offset, usize size) {
    memory_fill(test_bytes, TEST_GUARD, sizeof(test_bytes));
    return arena_make(memory_make_span(test_start() + offset, size));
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
static bool32 test_arena_is(const arena* memory, const u8* data, usize size, usize used) {
    return (memory->data == data) && (memory->size == size) && (memory->used == used);
}

/* A commit function that keeps the size of each call. It refuses a size that is larger than the
 * limit or than the block. */
static bool32 test_commit(span block, usize size) {
    if (test_commit_count < ARRAY_COUNT(test_commit_sizes)) {
        test_commit_sizes[test_commit_count] = size;
    }
    test_commit_count += 1;
    if ((block.data != test_reserved) || (size > block.size) || (size > test_commit_limit)) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return FALSE;
    }
    return TRUE;
}

/* Gives a reserved arena for the first bytes of the reserved block, with each byte of the block
 * set to the guard value. */
static arena test_reserved_prepare(usize size, usize limit) {
    memory_fill(test_reserved, TEST_GUARD, sizeof(test_reserved));
    test_commit_count = 0;
    test_commit_limit = limit;
    return arena_make_reserved(memory_make_span(test_reserved, size), test_commit);
}

/* Tells if the calls of the commit function got these sizes. */
static bool32 test_commits_are(const usize* sizes, usize count) {
    if (test_commit_count != count) {
        return FALSE;
    }
    for (usize index = 0; index < count; index += 1) {
        if (test_commit_sizes[index] != sizes[index]) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_make(void) {
    arena memory = test_arena_prepare(0, 100);

    CHECK(test_arena_is(&memory, test_start(), 100, 0));
    CHECK(arena_get_mark(&memory) == 0);

    /* The arena has no reserved block and no commit function. */
    CHECK((memory.reserved == 0) && (memory.commit == NULL));

    /* A block that has no data gives an arena that has no bytes. */
    memory = arena_make(memory_make_span(NULL, 100));
    CHECK(test_arena_is(&memory, NULL, 0, 0));
    CHECK((memory.reserved == 0) && (memory.commit == NULL));
    return TRUE;
}

/* A program can make an arena from its members, and it can make the member `size` smaller. */
static bool32 test_members(void) {
    arena memory;
    u8* part;

    memory_fill(test_bytes, TEST_GUARD, sizeof(test_bytes));
    memory_zero(&memory, sizeof(memory));
    memory.data = test_start();
    memory.size = 16;
    part = (u8*)arena_allocate(&memory, 16, 1);
    CHECK((part == test_start()) && test_is_zero(part, 16) && (test_start()[16] == TEST_GUARD));
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&memory, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));

    memory = test_arena_prepare(0, 64);
    CHECK(arena_allocate(&memory, 8, 1) == test_start());
    memory.size = memory.used + 4;
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&memory, 5, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&memory, test_start(), 12, 8));
    CHECK(arena_allocate(&memory, 4, 1) == test_start() + 8);
    CHECK(test_start()[12] == TEST_GUARD);
    return TRUE;
}

static bool32 test_parts(void) {
    static const usize ALIGNMENTS[] = {1, 2, 4, 8, 16, 32, 1, 64, 2};
    arena memory = test_arena_prepare(0, TEST_BLOCK_SIZE);
    usize end = 0;

    error_code_set(ERROR_CODE_RANGE_INVALID);
    for (usize index = 0; index < ARRAY_COUNT(ALIGNMENTS); index += 1) {
        usize alignment = ALIGNMENTS[index];
        usize size = index + 1;
        u8* part = (u8*)arena_allocate(&memory, size, alignment);
        usize offset = (usize)(part - test_start());

        CHECK(part != NULL);
        CHECK(((uptr)part % alignment) == 0);
        CHECK(offset >= end);
        CHECK((offset - end) < alignment);
        CHECK(memory.used == offset + size);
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
    arena memory = test_arena_prepare(1, 64);
    u8* first = (u8*)arena_allocate(&memory, 1, 1);
    u8* second = (u8*)arena_allocate(&memory, 8, 8);

    CHECK(first == test_start() + 1);
    CHECK(second == test_start() + 8);
    CHECK(memory.used == 15);
    return TRUE;
}

static bool32 test_adjacent(void) {
    arena memory = test_arena_prepare(3, 32);
    u8* first = (u8*)arena_allocate(&memory, 3, 1);
    u8* second = (u8*)arena_allocate(&memory, 5, 1);
    u8* third = (u8*)arena_allocate(&memory, 0, 1);
    u8* fourth = (u8*)arena_allocate(&memory, 2, 1);

    CHECK(second == first + 3);
    CHECK(third == second + 5);
    CHECK(fourth == third);
    CHECK(memory.used == 10);
    return TRUE;
}

static bool32 test_full(void) {
    arena memory = test_arena_prepare(0, 16);
    u8* part;

    part = (u8*)arena_allocate(&memory, 16, 8);
    CHECK(part == test_start());

    /* A part of zero bytes at the end of the block is correct. */
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&memory, 0, 1);
    CHECK(part == test_start() + 16);
    CHECK(error_code_get() == ERROR_CODE_NONE);

    part = (u8*)arena_allocate(&memory, 1, 1);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&memory, test_start(), 16, 16));
    CHECK(test_start()[16] == TEST_GUARD);

    /* The padding alone is too large. */
    memory = test_arena_prepare(0, 10);
    CHECK(arena_allocate(&memory, 9, 1) != NULL);
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&memory, 0, 16);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&memory, test_start(), 10, 9));

    /* The part fits, but not with its padding. */
    memory = test_arena_prepare(0, 16);
    CHECK(arena_allocate(&memory, 1, 1) != NULL);
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&memory, 9, 8);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&memory, test_start(), 16, 1));
    CHECK(arena_allocate(&memory, 8, 8) == test_start() + 8);

    /* The largest size. */
    memory = test_arena_prepare(0, 16);
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&memory, USIZE_MAX, 1);
    CHECK((part == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_arena_is(&memory, test_start(), 16, 0));

    /* An arena that has no bytes. */
    memory = test_arena_prepare(0, 0);
    CHECK(arena_allocate(&memory, 0, 1) == test_start());
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&memory, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    return TRUE;
}

static bool32 test_arguments(void) {
    static const usize ALIGNMENTS[] = {0, 3, 6, 12, 24, USIZE_MAX};
    arena memory = test_arena_prepare(0, 64);
    arena empty = arena_make(memory_make_span(NULL, 0));

    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(NULL, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));

    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&empty, 0, 1) == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));

    for (usize index = 0; index < ARRAY_COUNT(ALIGNMENTS); index += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(arena_allocate(&memory, 1, ALIGNMENTS[index]) == NULL);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        CHECK(test_arena_is(&memory, test_start(), 64, 0));
    }
    return TRUE;
}

static bool32 test_arrays(void) {
    arena memory = test_arena_prepare(0, TEST_BLOCK_SIZE);
    u8* first = (u8*)arena_allocate(&memory, 1, 1);
    u64* number = ARENA_ALLOCATE(&memory, u64);
    u32* numbers = ARENA_ALLOCATE_ARRAY(&memory, u32, 5);
    u16* none = ARENA_ALLOCATE_ARRAY(&memory, u16, 0);

    CHECK(first == test_start());
    CHECK(((uptr)number % COMPILER_ALIGN_OF(u64)) == 0);
    CHECK((u8*)numbers == (u8*)number + sizeof(u64));
    CHECK(test_is_zero((const u8*)numbers, 5 * sizeof(u32)));
    CHECK((u8*)none == (u8*)(numbers + 5));

    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_array(&memory, (USIZE_MAX / 4) + 1, 4, 4) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(memory.used == (usize)((u8*)none - test_start()));

    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_array(&memory, USIZE_MAX / 4, 4, 4) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);

    /* A count of zero and an object of zero bytes do not overflow. */
    CHECK(arena_allocate_array(&memory, 0, USIZE_MAX, 1) != NULL);
    CHECK(arena_allocate_array(&memory, USIZE_MAX, 0, 1) != NULL);
    return TRUE;
}

/* The bytes of a part with no initial bytes, when an earlier part had the value 0x5A there. */
#if BUILD_DEBUG
#define TEST_EARLIER_BYTE ARENA_FREE_PATTERN
#else
#define TEST_EARLIER_BYTE 0x5A
#endif

/* The arena does not write a part with no initial bytes. Its failures are those of a usual part. */
static bool32 test_uninitialized(void) {
    arena memory = test_arena_prepare(0, 64);
    usize mark = arena_get_mark(&memory);
    u8* first = (u8*)arena_allocate(&memory, 8, 1);
    u8* again;
    u32* numbers;

    memory_fill(first, 0x5A, 8);
    arena_reset(&memory, mark);
    again = (u8*)arena_allocate_uninitialized(&memory, 8, 1);
    CHECK((again == first) && (again[0] == TEST_EARLIER_BYTE) && (again[7] == TEST_EARLIER_BYTE));
    numbers = ARENA_ALLOCATE_ARRAY_UNINITIALIZED(&memory, u32, 2);
    CHECK((numbers != NULL) && (((uptr)numbers % COMPILER_ALIGN_OF(u32)) == 0));
    CHECK(memory.used == (usize)((u8*)(numbers + 2) - test_start()));

    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_uninitialized(&memory, 64, 1) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);
    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_uninitialized(&memory, 1, 3) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate_array_uninitialized(&memory, (USIZE_MAX / 4) + 1, 4, 4) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(memory.used == (usize)((u8*)(numbers + 2) - test_start()));
    return TRUE;
}

static bool32 test_reset(void) {
    arena memory = test_arena_prepare(0, 64);
    u8* first = (u8*)arena_allocate(&memory, 4, 1);
    usize mark = arena_get_mark(&memory);
    u8* second = (u8*)arena_allocate(&memory, 20, 4);
    u8* again;

    CHECK((first != NULL) && (second != NULL));
    CHECK(mark == 4);
    memory_fill(first, 0x22, 4);
    memory_fill(second, 0x33, 20);

    arena_reset(&memory, mark);
    CHECK(memory.used == 4);

    /* The arena gives the same bytes again, and each byte is zero. */
    again = (u8*)arena_allocate(&memory, 20, 4);
    CHECK(again == second);
    CHECK(test_is_zero(again, 20));
    CHECK(first[3] == 0x22);

    arena_reset(&memory, 0);
    CHECK(arena_get_mark(&memory) == 0);
    CHECK(arena_allocate(&memory, 64, 1) == first);
    return TRUE;
}

/* A debug build writes its pattern into the bytes that go back, and into no other byte. */
static bool32 test_reset_pattern(void) {
    arena memory = test_arena_prepare(0, 64);
    u8* bytes = (u8*)arena_allocate(&memory, 32, 1);

    CHECK(bytes != NULL);
    memory_fill(memory.data, 0x5A, 64);
    arena_reset(&memory, 32);
    CHECK((bytes[0] == 0x5A) && (bytes[31] == 0x5A));
    arena_reset(&memory, 10);
    CHECK((bytes[9] == 0x5A) && (bytes[10] == TEST_EARLIER_BYTE) && (bytes[31] == TEST_EARLIER_BYTE));
    CHECK((bytes[32] == 0x5A) && (bytes[63] == 0x5A));
    return TRUE;
}

/* Tells if a part has the values from 1 up. */
static bool32 test_has_sequence(const u8* part, usize size) {
    for (usize index = 0; index < size; index += 1) {
        if (part[index] != (u8)(index + 1u)) {
            return FALSE;
        }
    }
    return TRUE;
}

/* The result of a work moves to the mark: for each mark, each size of the work before it, and each alignment. */
static bool32 test_reset_keep(void) {
    for (usize mark = 0; mark < 9; mark += 1) {
        for (usize work = 0; work < 12; work += 1) {
            for (usize alignment = 1; alignment <= 8; alignment *= 2) {
                arena memory = test_arena_prepare(0, 96);
                u8* before = (u8*)arena_allocate(&memory, mark, 1);
                u8* part;
                u8* kept;

                CHECK(before != NULL);
                memory_fill(before, 0x22, mark);
                CHECK(arena_allocate(&memory, work, 1) != NULL);
                part = (u8*)arena_allocate(&memory, 24, alignment);
                CHECK((part != NULL) && (arena_allocate(&memory, 7, 1) != NULL));
                for (usize index = 0; index < 24; index += 1) {
                    part[index] = (u8)(index + 1u);
                }

                /* The place is the first one after the mark that has the alignment. The next part follows the result.
                 */
                kept = (u8*)arena_reset_keep(&memory, mark, part, 24, alignment);
                CHECK(kept == (test_start() + ALIGN_UP(mark, alignment)));
                CHECK(test_has_sequence(kept, 24));
                CHECK((mark == 0) || (before[mark - 1u] == 0x22));
                CHECK(arena_allocate(&memory, 1, 1) == (kept + 24));
            }
        }
    }
    return TRUE;
}

/* A result with no bytes has a place, and no result gives each part back. */
static bool32 test_reset_keep_nothing(void) {
    arena memory = test_arena_prepare(0, 64);
    u8* first = (u8*)arena_allocate(&memory, 4, 1);
    u8* second = (u8*)arena_allocate(&memory, 20, 4);

    CHECK((first != NULL) && (second != NULL));
    CHECK(arena_reset_keep(&memory, 4, second + 8, 0, 4) == second);
    CHECK(memory.used == 4);
    CHECK(arena_allocate(&memory, 20, 4) == second);
    CHECK(arena_reset_keep(&memory, 2, NULL, 20, 4) == NULL);
    CHECK(memory.used == 2);
    return TRUE;
}

/* The free bytes start after the last part. They include the bytes that are not usable yet. */
static bool32 test_free(void) {
    arena none = arena_make(memory_make_span(NULL, 0));
    arena memory = test_arena_prepare(3, 100);
    u8* data = memory.data;

    CHECK((arena_get_free(NULL).data == NULL) && (arena_get_free(NULL).size == 0));
    CHECK((arena_get_free(&none).data == NULL) && (arena_get_free(&none).size == 0));
    CHECK((arena_get_free(&memory).data == data) && (arena_get_free(&memory).size == 100));
    CHECK(arena_allocate(&memory, 5, 1) != NULL);
    CHECK((arena_get_free(&memory).data == (data + 5)) && (arena_get_free(&memory).size == 95));
    CHECK(memory.used == 5);
    CHECK(arena_allocate(&memory, 95, 1) != NULL);
    CHECK((arena_get_free(&memory).data == (data + 100)) && (arena_get_free(&memory).size == 0));

    test_commit_count = 0;
    test_commit_limit = TEST_RESERVED_SIZE;
    memory = arena_make_reserved(SPAN_FROM_ARRAY(test_reserved), test_commit);
    CHECK((arena_get_free(&memory).data == test_reserved) && (arena_get_free(&memory).size == TEST_RESERVED_SIZE));
    CHECK(test_commit_count == 0);
    CHECK(arena_allocate(&memory, 9, 1) != NULL);
    CHECK(arena_get_free(&memory).size == (TEST_RESERVED_SIZE - 9));
    memory = arena_make_reserved(SPAN_FROM_ARRAY(test_reserved), NULL);
    CHECK(arena_get_free(&memory).size == 0);
    return TRUE;
}

static bool32 test_reserved_make(void) {
    arena memory = test_reserved_prepare(KILOBYTES(100), USIZE_MAX);

    CHECK(test_arena_is(&memory, test_reserved, 0, 0));
    CHECK((memory.reserved == KILOBYTES(100)) && (memory.commit == test_commit));

    /* A part of zero bytes needs no usable bytes. */
    CHECK(arena_allocate(&memory, 0, 1) == test_reserved);
    CHECK(test_commit_count == 0);

    /* A block that has no data gives an arena that has no bytes. */
    memory = arena_make_reserved(memory_make_span(NULL, 100), test_commit);
    CHECK(test_arena_is(&memory, NULL, 0, 0));
    CHECK(memory.reserved == 0);
    return TRUE;
}

static bool32 test_reserved_growth(void) {
    static const usize SIZES[] = {KILOBYTES(64), KILOBYTES(128), KILOBYTES(256), KILOBYTES(512)};
    arena memory = test_reserved_prepare(TEST_RESERVED_SIZE, USIZE_MAX);
    u8* part;

    /* The first part makes one unit usable. */
    part = (u8*)arena_allocate(&memory, 1, 1);
    CHECK((part == test_reserved) && (memory.size == ARENA_COMMIT_UNIT));
    CHECK(test_commits_are(SIZES, 1));
    CHECK((part[0] == 0) && (test_reserved[1] == TEST_GUARD));

    /* A part in the usable bytes needs no call. */
    CHECK(arena_allocate(&memory, KILOBYTES(64) - 1, 1) == test_reserved + 1);
    CHECK(test_commit_count == 1);

    /* The next byte makes two times the usable bytes usable. */
    part = (u8*)arena_allocate(&memory, 1, 1);
    CHECK((part == test_reserved + KILOBYTES(64)) && (memory.size == KILOBYTES(128)));
    CHECK(test_commits_are(SIZES, 2));

    /* The part needs 192 KiB, which is less than two times the usable bytes. */
    part = (u8*)arena_allocate(&memory, KILOBYTES(64), 1);
    CHECK((part == test_reserved + KILOBYTES(64) + 1) && (memory.size == KILOBYTES(256)));
    CHECK(test_commits_are(SIZES, 3));
    CHECK(test_is_zero(part, KILOBYTES(64)) && (part[KILOBYTES(64)] == TEST_GUARD));

    /* The last part takes all bytes of the block. */
    part = (u8*)arena_allocate(&memory, TEST_RESERVED_SIZE - memory.used, 1);
    CHECK((part != NULL) && (memory.used == TEST_RESERVED_SIZE) && (memory.size == TEST_RESERVED_SIZE));
    CHECK(test_commits_are(SIZES, 4));

    /* A full arena makes no call. */
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&memory, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK(test_commit_count == 4);
    return TRUE;
}

static bool32 test_reserved_large_part(void) {
    static const usize SIZES[] = {KILOBYTES(64), KILOBYTES(320)};
    arena memory = test_reserved_prepare(TEST_RESERVED_SIZE, USIZE_MAX);

    CHECK(arena_allocate(&memory, 10, 1) == test_reserved);

    /* The part needs more than two times the usable bytes. The arena rounds the end of the part
     * up to a unit. */
    CHECK(arena_allocate(&memory, KILOBYTES(300), 1) == test_reserved + 10);
    CHECK(memory.size == KILOBYTES(320));
    CHECK(test_commits_are(SIZES, 2));
    return TRUE;
}

static bool32 test_reserved_end(void) {
    static const usize SIZES[] = {KILOBYTES(64), KILOBYTES(100)};
    arena memory = test_reserved_prepare(KILOBYTES(100), USIZE_MAX);

    /* The block is not a multiple of the unit. The arena does not ask for bytes after it. */
    CHECK(arena_allocate(&memory, KILOBYTES(64), 1) == test_reserved);
    CHECK(arena_allocate(&memory, 1, 1) == test_reserved + KILOBYTES(64));
    CHECK(memory.size == KILOBYTES(100));
    CHECK(test_commits_are(SIZES, 2));
    CHECK(test_reserved[KILOBYTES(100)] == TEST_GUARD);

    /* A block that is smaller than one unit. */
    memory = test_reserved_prepare(100, USIZE_MAX);
    CHECK(arena_allocate(&memory, 1, 1) == test_reserved);
    CHECK((memory.size == 100) && (test_commit_count == 1) && (test_commit_sizes[0] == 100));
    return TRUE;
}

static bool32 test_reserved_refused(void) {
    static const usize SIZES[] = {KILOBYTES(64),  KILOBYTES(128), KILOBYTES(256),
                                  KILOBYTES(192), KILOBYTES(384), KILOBYTES(256)};
    arena memory = test_reserved_prepare(TEST_RESERVED_SIZE, KILOBYTES(192));
    u8* part;

    CHECK(arena_allocate(&memory, 1, 1) != NULL);
    CHECK(arena_allocate(&memory, KILOBYTES(64), 1) != NULL);

    /* The function refuses two times the usable bytes. The arena then asks for the bytes that
     * the part needs. The call gives the part, thus the error code of the refusal does not stay. */
    error_code_set(ERROR_CODE_NONE);
    part = (u8*)arena_allocate(&memory, KILOBYTES(64), 1);
    CHECK((part == test_reserved + KILOBYTES(64) + 1) && (memory.size == KILOBYTES(192)));
    CHECK(test_commits_are(SIZES, 4));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    /* The function refuses the two sizes. The arena does not change. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(arena_allocate(&memory, KILOBYTES(64), 1) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);
    CHECK(test_arena_is(&memory, test_reserved, KILOBYTES(192), KILOBYTES(128) + 1));
    CHECK(memory.reserved == TEST_RESERVED_SIZE);
    CHECK(test_commits_are(SIZES, 6));

    /* The usable bytes still give parts. */
    CHECK(arena_allocate(&memory, KILOBYTES(64) - 1, 1) == test_reserved + KILOBYTES(128) + 1);
    CHECK(test_commit_count == 6);

    /* An arena that has no commit function cannot make bytes usable. */
    memory = arena_make_reserved(memory_make_span(test_reserved, TEST_RESERVED_SIZE), NULL);
    CHECK(arena_allocate(&memory, 0, 1) == test_reserved);
    error_code_set(ERROR_CODE_NONE);
    CHECK((arena_allocate(&memory, 1, 1) == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    CHECK((memory.used == 0) && (memory.size == 0) && (memory.reserved == TEST_RESERVED_SIZE));
    return TRUE;
}

static bool32 test_reserved_reset(void) {
    arena memory = test_reserved_prepare(TEST_RESERVED_SIZE, USIZE_MAX);
    u8* first;
    u8* second;
    u8* again;

    /* Two adjacent parts on the two sides of the end of the usable bytes. */
    CHECK(arena_allocate(&memory, KILOBYTES(64) - 3, 1) == test_reserved);
    first = (u8*)arena_allocate(&memory, 3, 1);
    second = (u8*)arena_allocate(&memory, 5, 1);
    CHECK((first != NULL) && (second == first + 3));
    CHECK((memory.size == KILOBYTES(128)) && (test_commit_count == 2));
    memory_fill(first, 0x44, 8);

    /* A reset keeps the usable bytes. The part after the reset is zero. */
    arena_reset(&memory, 0);
    again = (u8*)arena_allocate(&memory, KILOBYTES(64) + 5, 1);
    CHECK((again == test_reserved) && test_is_zero(again, KILOBYTES(64) + 5));
    CHECK((memory.size == KILOBYTES(128)) && (test_commit_count == 2));
    return TRUE;
}

static test_function* const TESTS[] = {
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
    test_reset_pattern,
    test_reset_keep,
    test_reset_keep_nothing,
    test_free,
    test_reserved_make,
    test_reserved_growth,
    test_reserved_large_part,
    test_reserved_end,
    test_reserved_refused,
    test_reserved_reset,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
