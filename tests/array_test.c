/**
 * @file
 * Tests of the sort and of the search in an array.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 */

#include "shmo/array.h"

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "test.h"

#define TEST_COUNT_MAX 600
#define TEST_ITEM_SIZE_MAX 40

/* The facts that the compare functions read and count. */
typedef struct test_sequence {
    /** `TRUE` for the sequence from the largest key to the smallest key. */
    bool32 descending;
    /** The number of comparisons. */
    usize* comparisons;
} test_sequence;

/* An item with an alignment of 8 bytes. The order is the position before the sort. */
typedef struct test_wide_item {
    u64 key;
    u32 order;
    u8 rest[TEST_ITEM_SIZE_MAX - 12];
} test_wide_item;

static u32 test_random_next(u32* state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static i32 test_compare_values(u64 left, u64 right, const void* context) {
    const test_sequence* sequence = (const test_sequence*)context;

    *sequence->comparisons += 1;
    if (left == right) {
        return 0;
    }
    /* The magnitude of the result has no meaning. */
    return ((left < right) != (sequence->descending != 0)) ? -7 : I32_MAX;
}

static i32 test_wide_compare(const void* left, const void* right, const void* context) {
    /* An address that the type does not permit is an error of the sort. */
    ASSERT_ALWAYS((((uptr)left | (uptr)right) % COMPILER_ALIGN_OF(test_wide_item)) == 0);
    return test_compare_values(((const test_wide_item*)left)->key, ((const test_wide_item*)right)->key, context);
}

static i32 test_number_compare(const void* left, const void* right, const void* context) {
    return test_compare_values(*(const u64*)left, *(const u64*)right, context);
}

/* An item of three bytes: the key, and the order in two bytes. */
static i32 test_narrow_compare(const void* left, const void* right, const void* context) {
    return test_compare_values(*(const u8*)left, *(const u8*)right, context);
}

typedef enum test_pattern {
    TEST_PATTERN_RANDOM,
    TEST_PATTERN_FEW_KEYS,
    TEST_PATTERN_EQUAL,
    TEST_PATTERN_ASCENDING,
    TEST_PATTERN_DESCENDING,
    TEST_PATTERN_ONE_WRONG,
    TEST_PATTERN_COUNT
} test_pattern;

static u8 test_make_key(test_pattern pattern, usize index, usize count, u32* state) {
    u32 random = test_random_next(state);

    switch (pattern) {
        case TEST_PATTERN_RANDOM:
            return (u8)random;
        case TEST_PATTERN_FEW_KEYS:
            return (u8)(random % 3u);
        case TEST_PATTERN_ASCENDING:
            return (u8)((index * 200) / count);
        case TEST_PATTERN_DESCENDING:
            return (u8)(200 - ((index * 200) / count));
        case TEST_PATTERN_ONE_WRONG:
            return (index == (count / 2)) ? 0 : (u8)(1 + ((index * 200) / count));
        case TEST_PATTERN_EQUAL:
        case TEST_PATTERN_COUNT:
        default:
            return 9;
    }
}

/* Sorts items of one size with one pattern of keys. Each item must have the bytes of one item before the sort, and
 * items with equal keys must have their sequence. */
static bool32 test_sort_is_correct(usize count, usize used, bool32 wide, test_pattern pattern, bool32 descending,
                                   u32* state) {
    static test_wide_item wide_items[TEST_COUNT_MAX + 1];
    static u8 narrow_items[(TEST_COUNT_MAX + 1) * 3];
    static u8 keys[TEST_COUNT_MAX];
    static bool8 seen[TEST_COUNT_MAX];
    usize size = wide ? sizeof(test_wide_item) : 3;
    usize work = (count / 2) * size;
    usize start = wide ? ALIGN_UP(used, 8) : used;
    usize comparisons = 0;
    test_sequence sequence;
    arena memory;

    sequence.descending = descending;
    sequence.comparisons = &comparisons;
    memory_fill(wide_items, 0xA5, sizeof(wide_items));
    memory_fill(narrow_items, 0xA5, sizeof(narrow_items));
    memory_zero(seen, sizeof(seen));
    for (usize index = 0; index < count; index += 1) {
        keys[index] = test_make_key(pattern, index, count, state);
        wide_items[index].key = ((u64)keys[index] << 40) + 5u;
        wide_items[index].order = (u32)index;
        memory_fill(wide_items[index].rest, (u8)(index * 7), sizeof(wide_items[index].rest));
        narrow_items[(3 * index) + 0] = keys[index];
        narrow_items[(3 * index) + 1] = (u8)(index & 0xFFu);
        narrow_items[(3 * index) + 2] = (u8)(index >> 8);
    }

    /* The arena has exactly the memory for one half of the items. */
    memory = test_arena_make(used, start + work, FALSE);
    error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
    CHECK(array_sort(&memory, wide ? (void*)wide_items : (void*)narrow_items, count, size,
                     wide ? test_wide_compare : test_narrow_compare, &sequence));
    CHECK((error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE) && (memory.used == used));
    CHECK(test_arena_is_guard(&memory, 0, used));
    CHECK(test_arena_is_guard(&memory, start + work, start + work + TEST_ARENA_REST));

    for (usize index = 0; index < count; index += 1) {
        usize order = wide ? wide_items[index].order
                           : (usize)(narrow_items[(3 * index) + 1] + ((u32)narrow_items[(3 * index) + 2] << 8));
        u8 key = wide ? (u8)(wide_items[index].key >> 40) : narrow_items[3 * index];

        CHECK((order < count) && !seen[order] && (key == keys[order]));
        seen[order] = TRUE;
        if (wide) {
            CHECK(wide_items[index].key == (((u64)key << 40) + 5u));
            CHECK((wide_items[index].rest[0] == (u8)(order * 7)) &&
                  (wide_items[index].rest[sizeof(wide_items[index].rest) - 1] == (u8)(order * 7)));
        }
        if (index > 0) {
            usize before = wide ? wide_items[index - 1].order
                                : (usize)(narrow_items[(3 * index) - 2] + ((u32)narrow_items[(3 * index) - 1] << 8));

            CHECK(descending ? (keys[before] >= key) : (keys[before] <= key));
            CHECK((keys[before] != key) || (before < order));
        }
    }
    CHECK((wide_items[count].order == 0xA5A5A5A5u) && (narrow_items[3 * count] == 0xA5));

    /* An array that has the sequence needs one comparison for each item at most. */
    if ((count > 0) && ((pattern == TEST_PATTERN_EQUAL) ||
                        (pattern == (descending ? TEST_PATTERN_DESCENDING : TEST_PATTERN_ASCENDING)))) {
        CHECK(comparisons < count);
    }
    return TRUE;
}

static bool32 test_sort_check(void) {
    u32 state = 0xC0FFEEu;
    usize count = 0;

    while (count <= TEST_COUNT_MAX) {
        for (u32 pattern = 0; pattern < TEST_PATTERN_COUNT; pattern += 1) {
            for (u32 form = 0; form < 4; form += 1) {
                bool32 wide = (form & 1u) != 0;
                usize fit = wide ? MIN(count, (2 * (TEST_ARENA_RESULT_MAX / sizeof(test_wide_item)))) : count;

                CHECK(test_sort_is_correct(fit, (count + form) % 11, wide, (test_pattern)pattern, (form & 2u) != 0,
                                           &state));
            }
        }
        count += (count < 70) ? 1 : 53;
    }
    return TRUE;
}

/* The number of comparisons of a random array is not more than `count` times the logarithm of `count`. */
static bool32 test_sort_cost_check(void) {
    static u64 items[1u << 15];
    static u64 work[1u << 14];
    u32 state = 77;

    for (u32 shift = 8; shift <= 15; shift += 1) {
        arena memory = arena_make(SPAN_FROM_ARRAY(work));
        usize count = (usize)1 << shift;
        usize comparisons = 0;
        test_sequence sequence;

        sequence.descending = FALSE;
        sequence.comparisons = &comparisons;
        for (usize index = 0; index < count; index += 1) {
            items[index] = test_random_next(&state);
        }
        CHECK(array_sort(&memory, items, count, sizeof(items[0]), test_number_compare, &sequence));
        CHECK(comparisons <= (count * shift));
        for (usize index = 1; index < count; index += 1) {
            CHECK(items[index - 1] <= items[index]);
        }
    }
    return TRUE;
}

static bool32 test_sort_fails(arena* memory, u32* items, usize count, usize size, array_compare_function* compare,
                              error_code code) {
    usize used = (memory != NULL) ? memory->used : 0;

    error_code_set(ERROR_CODE_NONE);
    CHECK(!array_sort(memory, items, count, size, compare, NULL));
    CHECK((error_code_get() == code) && ((memory == NULL) || (memory->used == used)));
    return TRUE;
}

static bool32 test_sort_failures_check(void) {
    static u32 block[32];
    u32 items[9] = {9, 8, 7, 6, 5, 4, 3, 2, 1};
    usize comparisons = 0;
    test_sequence sequence;
    arena none = arena_make(memory_make_span(NULL, 0));
    arena memory = arena_make(SPAN_FROM_ARRAY(block));

    sequence.descending = FALSE;
    sequence.comparisons = &comparisons;
    CHECK(test_sort_fails(NULL, items, 9, 4, test_narrow_compare, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_sort_fails(&none, items, 9, 4, test_narrow_compare, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_sort_fails(&memory, items, 9, 4, NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_sort_fails(&memory, items, 9, 0, test_narrow_compare, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_sort_fails(&memory, NULL, 9, 4, test_narrow_compare, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_sort_fails(&memory, items, (USIZE_MAX / 4) + 1, 4, test_narrow_compare, ERROR_CODE_SIZE_OVERFLOW));
    CHECK(test_sort_fails(&memory, block, 4, 4, test_narrow_compare, ERROR_CODE_SPAN_OVERLAP));
    CHECK(test_sort_fails(&memory, block + 31, 1, 4, test_narrow_compare, ERROR_CODE_SPAN_OVERLAP));
    memory.size = 15;
    CHECK(test_sort_fails(&memory, items, 9, 4, test_narrow_compare, ERROR_CODE_ARENA_FULL));
    CHECK((items[0] == 9) && (items[4] == 5) && (items[8] == 1) && (comparisons == 0));

    /* No items and one item are correct, and the array can be in a part of the arena. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(array_sort(&memory, NULL, 0, 4, test_narrow_compare, &sequence));
    CHECK(array_sort(&memory, items, 1, 4, test_narrow_compare, &sequence) && (comparisons == 0));
    memory = arena_make(SPAN_FROM_ARRAY(block));
    CHECK(arena_allocate(&memory, 16, 4) == block);
    block[0] = 0x04040404u;
    block[1] = 0x03030303u;
    block[2] = 0x02020202u;
    block[3] = 0x01010101u;
    CHECK(array_sort(&memory, block, 4, 4, test_narrow_compare, &sequence) && (memory.used == 16));
    CHECK((block[0] == 0x01010101u) && (block[1] == 0x02020202u) && (block[2] == 0x03030303u));
    CHECK((block[3] == 0x04040404u) && (error_code_get() == ERROR_CODE_NONE));
    return TRUE;
}

/* Compares the position with an examination of each item, for each key below, between, and above the items. */
static bool32 test_find_first_check(void) {
    /* A 32-bit compiler can give an object on the stack an address that is not a multiple of 8. */
    static test_wide_item items[40];
    static test_wide_item wanted;
    u32 state = 0xFACEu;
    usize comparisons = 0;
    test_sequence sequence;

    sequence.comparisons = &comparisons;
    for (u32 form = 0; form < 2; form += 1) {
        sequence.descending = form;
        for (usize count = 0; count <= ARRAY_COUNT(items); count += 1) {
            u64 last = 50;

            for (usize index = 0; index < count; index += 1) {
                u64 step = test_random_next(&state) % 3u;

                last += step;
                items[(form != 0) ? (count - 1 - index) : index].key = last;
            }
            for (u64 key = 48; key <= (last + 2); key += 1) {
                usize expected = 0;

                wanted.key = key;
                while ((expected < count) &&
                       ((form != 0) ? (items[expected].key > key) : (items[expected].key < key))) {
                    expected += 1;
                }
                comparisons = 0;
                CHECK(array_find_first(items, count, sizeof(items[0]), &wanted, test_wide_compare, &sequence) ==
                      expected);
                CHECK(comparisons <= 6);
            }
        }
    }
    CHECK(array_find_first(NULL, 0, 4, &state, test_narrow_compare, &sequence) == 0);
    return TRUE;
}

/* An item whose first member is different from its key. */
typedef struct test_member_item {
    u64 other;
    u32 after;
    u32 key;
} test_member_item;

/* One search for a number. The keys of a row are in their sequence. */
typedef struct test_number_row {
    u32 count;
    u32 keys[5];
    u32 key;
    /* The first item that is not smaller than the key, and the first item that is larger. */
    u32 first;
    u32 after;
} test_number_row;

static const test_number_row TEST_NUMBER_ROWS[] = {
    /* No item, and one item. */
    {0, {0}, 0, 0, 0},
    {0, {0}, U32_MAX, 0, 0},
    {1, {7}, 6, 0, 0},
    {1, {7}, 7, 0, 1},
    {1, {7}, 8, 1, 1},
    /* The key before, at, between, and after the items. */
    {4, {10, 20, 30, 40}, 0, 0, 0},
    {4, {10, 20, 30, 40}, 10, 0, 1},
    {4, {10, 20, 30, 40}, 15, 1, 1},
    {4, {10, 20, 30, 40}, 30, 2, 3},
    {4, {10, 20, 30, 40}, 40, 3, 4},
    {4, {10, 20, 30, 40}, 41, 4, 4},
    /* Equal keys: the first one, and the item after the last one. */
    {5, {3, 5, 5, 5, 9}, 5, 1, 4},
    {5, {5, 5, 5, 5, 5}, 5, 0, 5},
    {5, {0, 0, 1, 1, 1}, 0, 0, 2},
    /* The largest numbers. */
    {3, {1, 0x80000000u, U32_MAX}, 0x7FFFFFFFu, 1, 1},
    {3, {1, 0x80000000u, U32_MAX}, U32_MAX - 1u, 2, 2},
    {3, {1, 0x80000000u, U32_MAX}, U32_MAX, 2, 3},
    {4, {1, U32_MAX, U32_MAX, U32_MAX}, U32_MAX, 1, 4},
};

/* Each row in an array of structs, in an array of `u32` values, and in the high bits of an array of `u64` values. */
static bool32 test_find_number_check(void) {
    for (usize index = 0; index < ARRAY_COUNT(TEST_NUMBER_ROWS); index += 1) {
        const test_number_row* row = &TEST_NUMBER_ROWS[index];
        test_member_item items[ARRAY_COUNT(TEST_NUMBER_ROWS[0].keys)];
        u64 wide[ARRAY_COUNT(TEST_NUMBER_ROWS[0].keys)];

        for (u32 item = 0; item < row->count; item += 1) {
            /* The sequence of the other members is the opposite one. */
            items[item].other = 100u - item;
            items[item].after = 100u - item;
            items[item].key = row->keys[item];
            wide[item] = ((u64)row->keys[item] << 32u) | (100u + item);
        }
        CHECK(ARRAY_FIND_FIRST(test_member_item, items, row->count, key, row->key) == row->first);
        CHECK(ARRAY_FIND_AFTER(test_member_item, items, row->count, key, row->key) == row->after);
        CHECK(array_find_first_u32(row->keys, row->count, row->key) == row->first);
        CHECK(array_find_first_u64(wide, row->count, (u64)row->key << 32u) == row->first);
        CHECK(array_find_first_u64(wide, row->count, ((u64)row->key << 32u) | U32_MAX) == row->after);
    }
    CHECK(ARRAY_FIND_FIRST(test_member_item, NULL, 0, key, 1) == 0);
    CHECK(ARRAY_FIND_AFTER(test_member_item, NULL, 0, key, 1) == 0);
    CHECK((array_find_first_u32(NULL, 0, 1) == 0) && (array_find_first_u64(NULL, 0, 1) == 0));
    return TRUE;
}

static test_function* const TESTS[] = {
    test_sort_check, test_sort_cost_check, test_sort_failures_check, test_find_first_check, test_find_number_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
