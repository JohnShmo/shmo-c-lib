/**
 * @file
 * Tests of the UTF-8 functions.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * The last tests examine each code point, and random bytes. The random bytes come from a
 * sequence of random numbers that is the same in each run. A reference function in this file
 * decodes them with the table of correct sequences of the Unicode standard.
 */

#include "shmo/utf8.h"

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_GUARD 0x5A
#define TEST_FUZZ_CASES 200000
#define TEST_FUZZ_BYTES 8

/* One row of the table of correct sequences: the range of each byte. */
typedef struct test_row {
    u8 size;
    u8 low[UTF8_CODE_POINT_SIZE_MAX];
    u8 high[UTF8_CODE_POINT_SIZE_MAX];
} test_row;

/* Table 3-7 of the Unicode standard: the correct sequences of UTF-8. */
static const test_row TEST_ROWS[] = {
    {1, {0x00, 0, 0, 0}, {0x7F, 0, 0, 0}},
    {2, {0xC2, 0x80, 0, 0}, {0xDF, 0xBF, 0, 0}},
    {3, {0xE0, 0xA0, 0x80, 0}, {0xE0, 0xBF, 0xBF, 0}},
    {3, {0xE1, 0x80, 0x80, 0}, {0xEC, 0xBF, 0xBF, 0}},
    {3, {0xED, 0x80, 0x80, 0}, {0xED, 0x9F, 0xBF, 0}},
    {3, {0xEE, 0x80, 0x80, 0}, {0xEF, 0xBF, 0xBF, 0}},
    {4, {0xF0, 0x90, 0x80, 0x80}, {0xF0, 0xBF, 0xBF, 0xBF}},
    {4, {0xF1, 0x80, 0x80, 0x80}, {0xF3, 0xBF, 0xBF, 0xBF}},
    {4, {0xF4, 0x80, 0x80, 0x80}, {0xF4, 0x8F, 0xBF, 0xBF}},
};

static u32 test_random_next(u32* state) {
    u32 value = *state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

/* Decodes one code point and compares the result. */
static bool32 test_decode_is(const char* bytes, usize size, usize position, u32 expected, usize expected_size) {
    u32 code_point = 0x12345678u;

    error_code_set(ERROR_CODE_RANGE_INVALID);
    CHECK(utf8_decode_code_point(string_make(bytes, size), position, &code_point) == expected_size);
    CHECK(code_point == expected);
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    return TRUE;
}

#define TEST_DECODE(Bytes, Expected, ExpectedSize) \
    CHECK(test_decode_is(("" Bytes ""), sizeof(Bytes) - 1, 0, (Expected), (ExpectedSize)))

/* Encodes one code point into a destination of the exact size, and into one byte less. */
static bool32 test_encode_is(u32 code_point, const char* expected, usize expected_size) {
    u8 block[16];
    string result;

    CHECK(utf8_code_point_encode_size(code_point) == expected_size);

    memory_fill(block, TEST_GUARD, sizeof(block));
    error_code_set(ERROR_CODE_NONE);
    result = utf8_code_point_encode(memory_make_span(block, expected_size - 1), code_point);
    CHECK((result.data == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    for (usize index = 0; index < sizeof(block); index += 1) {
        CHECK(block[index] == TEST_GUARD);
    }

    error_code_set(ERROR_CODE_RANGE_INVALID);
    result = utf8_code_point_encode(memory_make_span(block, expected_size), code_point);
    CHECK((result.data == (const char*)block) && (result.size == expected_size));
    CHECK(memory_match(block, expected, expected_size));
    CHECK(block[expected_size] == TEST_GUARD);
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    return TRUE;
}

#define TEST_ENCODE(CodePoint, Bytes) CHECK(test_encode_is((CodePoint), ("" Bytes ""), sizeof(Bytes) - 1))

/* ---------------------------------------------------------------------------------------------
 * Tests that have known results
 * ------------------------------------------------------------------------------------------ */

static bool32 test_decode_limits_check(void) {
    TEST_DECODE("\0", 0x0000u, 1);
    TEST_DECODE("a", 'a', 1);
    TEST_DECODE("\x7F", 0x007Fu, 1);
    TEST_DECODE("\xC2\x80", 0x0080u, 2);
    TEST_DECODE("\xC3\xA9", 0x00E9u, 2);
    TEST_DECODE("\xDF\xBF", 0x07FFu, 2);
    TEST_DECODE("\xE0\xA0\x80", 0x0800u, 3);
    TEST_DECODE("\xE2\x82\xAC", 0x20ACu, 3);
    TEST_DECODE("\xED\x9F\xBF", 0xD7FFu, 3);
    TEST_DECODE("\xEE\x80\x80", 0xE000u, 3);
    TEST_DECODE("\xEF\xBB\xBF", 0xFEFFu, 3);
    TEST_DECODE("\xEF\xBF\xBF", 0xFFFFu, 3);
    TEST_DECODE("\xF0\x90\x80\x80", 0x10000u, 4);
    TEST_DECODE("\xF0\x9F\x98\x80", 0x1F600u, 4);
    TEST_DECODE("\xF4\x8F\xBF\xBF", 0x10FFFFu, 4);

    /* The function decodes one code point only. */
    TEST_DECODE("ab", 'a', 1);
    TEST_DECODE("\xC3\xA9z", 0x00E9u, 2);
    CHECK(test_decode_is("a\xE4\xB8\xAD", 4, 1, 0x4E2Du, 3));
    return TRUE;
}

static bool32 test_decode_incorrect_check(void) {
    /* A continuation byte with no lead byte, and a byte that is never in UTF-8. */
    TEST_DECODE("\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xBF\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xC0\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xC1\xBF", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xF5\x80\x80\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xFE", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xFF", UTF8_CODE_POINT_INVALID, 1);

    /* Overlong forms, surrogates, and values above U+10FFFF stop at their second byte. */
    TEST_DECODE("\xE0\x80\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xE0\x9F\xBF", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xED\xA0\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xED\xBF\xBF", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xF0\x80\x80\x80", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xF0\x8F\xBF\xBF", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xF4\x90\x80\x80", UTF8_CODE_POINT_INVALID, 1);

    /* A sequence that ends early gives the bytes that are correct so far. */
    TEST_DECODE("\xC3", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xE4\xB8", UTF8_CODE_POINT_INVALID, 2);
    TEST_DECODE("\xF0\x9F\x98", UTF8_CODE_POINT_INVALID, 3);
    TEST_DECODE(
        "\xC3"
        "A",
        UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE(
        "\xE4\xB8"
        "A",
        UTF8_CODE_POINT_INVALID, 2);
    TEST_DECODE(
        "\xF0\x9F\x98"
        "A",
        UTF8_CODE_POINT_INVALID, 3);
    TEST_DECODE("\xE4\xC3\xA9", UTF8_CODE_POINT_INVALID, 1);
    TEST_DECODE("\xF0\x9F\xF0\x9F\x98\x80", UTF8_CODE_POINT_INVALID, 2);
    return TRUE;
}

static bool32 test_decode_failures_check(void) {
    u32 code_point = 7;

    error_code_set(ERROR_CODE_NONE);
    CHECK(utf8_decode_code_point(STRING_LITERAL("a"), 0, NULL) == UTF8_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    error_code_set(ERROR_CODE_NONE);
    CHECK(utf8_decode_code_point(string_make(NULL, 1), 0, &code_point) == UTF8_SIZE_INVALID);
    CHECK((error_code_get() == ERROR_CODE_ARGUMENT_INVALID) && (code_point == 7));

    error_code_set(ERROR_CODE_NONE);
    CHECK(utf8_decode_code_point(STRING_LITERAL("ab"), 2, &code_point) == UTF8_SIZE_INVALID);
    CHECK((error_code_get() == ERROR_CODE_RANGE_INVALID) && (code_point == 7));

    error_code_set(ERROR_CODE_NONE);
    CHECK(utf8_decode_code_point(string_make(NULL, 0), 0, &code_point) == UTF8_SIZE_INVALID);
    CHECK((error_code_get() == ERROR_CODE_RANGE_INVALID) && (code_point == 7));
    return TRUE;
}

static bool32 test_encode_check(void) {
    TEST_ENCODE(0x0000u, "\0");
    TEST_ENCODE(0x007Fu, "\x7F");
    TEST_ENCODE(0x0080u, "\xC2\x80");
    TEST_ENCODE(0x07FFu, "\xDF\xBF");
    TEST_ENCODE(0x0800u, "\xE0\xA0\x80");
    TEST_ENCODE(0x20ACu, "\xE2\x82\xAC");
    TEST_ENCODE(0xD7FFu, "\xED\x9F\xBF");
    TEST_ENCODE(0xE000u, "\xEE\x80\x80");
    TEST_ENCODE(0xFFFFu, "\xEF\xBF\xBF");
    TEST_ENCODE(0x10000u, "\xF0\x90\x80\x80");
    TEST_ENCODE(0x1F600u, "\xF0\x9F\x98\x80");
    TEST_ENCODE(0x10FFFFu, "\xF4\x8F\xBF\xBF");
    return TRUE;
}

static bool32 test_encode_failures_check(void) {
    static const u32 INCORRECT[] = {0xD800u, 0xDBFFu, 0xDC00u, 0xDFFFu, 0x110000u, 0xFFFFFFFFu};
    u8 block[8];

    for (usize index = 0; index < ARRAY_COUNT(INCORRECT); index += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(utf8_code_point_encode_size(INCORRECT[index]) == UTF8_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

        memory_fill(block, TEST_GUARD, sizeof(block));
        error_code_set(ERROR_CODE_NONE);
        CHECK(utf8_code_point_encode(SPAN_FROM_ARRAY(block), INCORRECT[index]).data == NULL);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        CHECK(block[0] == TEST_GUARD);
    }

    error_code_set(ERROR_CODE_NONE);
    CHECK(utf8_code_point_encode(memory_make_span(NULL, 4), 'a').data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    error_code_set(ERROR_CODE_NONE);
    CHECK(utf8_code_point_encode(memory_make_span(block, 0), 'a').data == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Tests of all code points and of random bytes
 * ------------------------------------------------------------------------------------------ */

/* Encodes each code point, and decodes the bytes again. */
static bool32 test_all_code_points_check(void) {
    for (u32 code_point = 0; code_point <= UTF8_CODE_POINT_MAX; code_point += 1) {
        u8 block[UTF8_CODE_POINT_SIZE_MAX];
        usize expected = (code_point < 0x80u) ? 1 : ((code_point < 0x800u) ? 2 : ((code_point < 0x10000u) ? 3 : 4));
        string bytes;
        u32 decoded = 0;

        if ((code_point >= 0xD800u) && (code_point <= 0xDFFFu)) {
            continue;
        }
        bytes = utf8_code_point_encode(SPAN_FROM_ARRAY(block), code_point);
        CHECK(bytes.size == expected);
        CHECK(utf8_decode_code_point(bytes, 0, &decoded) == expected);
        CHECK(decoded == code_point);
    }
    return TRUE;
}

/* Decodes with the table of correct sequences. Gives the size, and the code point or
 * UTF8_CODE_POINT_INVALID. */
static usize test_reference_decode(const u8* bytes, usize size, u32* code_point) {
    usize longest = 0;

    for (usize row = 0; row < ARRAY_COUNT(TEST_ROWS); row += 1) {
        usize count = 0;

        while ((count < TEST_ROWS[row].size) && (count < size) && (bytes[count] >= TEST_ROWS[row].low[count]) &&
               (bytes[count] <= TEST_ROWS[row].high[count])) {
            count += 1;
        }
        if (count == TEST_ROWS[row].size) {
            static const u8 MASKS[UTF8_CODE_POINT_SIZE_MAX + 1] = {0, 0x7F, 0x1F, 0x0F, 0x07};
            u32 value = bytes[0] & MASKS[count];

            for (usize index = 1; index < count; index += 1) {
                value = (value * 64u) + (bytes[index] & 0x3Fu);
            }
            *code_point = value;
            return count;
        }
        longest = MAX(longest, count);
    }
    *code_point = UTF8_CODE_POINT_INVALID;
    return MAX(longest, 1);
}

/* Gives a byte from a set that has many lead bytes and continuation bytes. */
static u8 test_random_byte(u32* state) {
    static const u8 LEADS[] = {0xC0, 0xC1, 0xC2, 0xDF, 0xE0, 0xE1, 0xEC, 0xED, 0xEE, 0xEF,
                               0xF0, 0xF1, 0xF3, 0xF4, 0xF5, 0xFF, 0x00, 0x41, 0x7F};
    static const u8 LIMITS[] = {0x80, 0x8F, 0x90, 0x9F, 0xA0, 0xBF};
    u32 value = test_random_next(state) % 100;

    if (value < 35) {
        return LEADS[test_random_next(state) % ARRAY_COUNT(LEADS)];
    }
    if (value < 55) {
        return LIMITS[test_random_next(state) % ARRAY_COUNT(LIMITS)];
    }
    if (value < 85) {
        return (u8)(0x80u + (test_random_next(state) % 0x40u));
    }
    return (u8)test_random_next(state);
}

static bool32 test_fuzz_reference_check(void) {
    u32 state = 0x5EED0F08u;

    for (usize round = 0; round < TEST_FUZZ_CASES; round += 1) {
        u8 bytes[TEST_FUZZ_BYTES];
        usize size = 1 + (test_random_next(&state) % TEST_FUZZ_BYTES);
        usize position = 0;

        for (usize index = 0; index < size; index += 1) {
            bytes[index] = test_random_byte(&state);
        }
        while (position < size) {
            u32 expected = 0;
            u32 decoded = 0;
            usize expected_size = test_reference_decode(bytes + position, size - position, &expected);

            CHECK(utf8_decode_code_point(string_make((const char*)bytes, size), position, &decoded) == expected_size);
            CHECK(decoded == expected);
            position += expected_size;
        }
    }
    return TRUE;
}

/* The steps and the search give the same code points as the reference function, for each random text. */
static bool32 test_steps_check(void) {
    u32 state = 0x0BADF00Du;
    utf8_code_points points = utf8_code_points_start(string_make(NULL, 0));
    u32 code_point = 7;

    CHECK(!utf8_code_points_next(&points, &code_point) && (code_point == 7));
    CHECK(utf8_find_invalid(string_make(NULL, 0)) == UTF8_INDEX_NONE);
    for (usize round = 0; round < TEST_FUZZ_CASES; round += 1) {
        u8 bytes[TEST_FUZZ_BYTES];
        usize size = test_random_next(&state) % (TEST_FUZZ_BYTES + 1);
        usize position = 0;
        usize invalid = UTF8_INDEX_NONE;
        string text = string_make((const char*)bytes, size);

        for (usize index = 0; index < size; index += 1) {
            bytes[index] = test_random_byte(&state);
        }
        error_code_set(ERROR_CODE_NONE);
        points = utf8_code_points_start(text);
        while (position < size) {
            u32 expected = 0;
            usize expected_size = test_reference_decode(bytes + position, size - position, &expected);

            CHECK(points.position == position);
            CHECK(utf8_code_points_next(&points, &code_point) && (code_point == expected));
            if ((expected == UTF8_CODE_POINT_INVALID) && (invalid == UTF8_INDEX_NONE)) {
                invalid = position;
            }
            position += expected_size;
        }
        code_point = 7;
        CHECK(!utf8_code_points_next(&points, &code_point) && !utf8_code_points_next(&points, &code_point));
        CHECK((code_point == 7) && (points.position == size));
        CHECK(utf8_find_invalid(text) == invalid);
        CHECK(error_code_get() == ERROR_CODE_NONE);
    }
    return TRUE;
}

static bool32 test_arena_encode_call(arena* memory, const void* input, span* result) {
    u32 code_point = *(const u32*)input;
    u8 block[UTF8_CODE_POINT_SIZE_MAX];
    string bytes = utf8_code_point_encode_in_arena(memory, code_point);

    *result = memory_make_span((void*)bytes.data, bytes.size);
    return (bytes.data == NULL) || string_match(bytes, utf8_code_point_encode(SPAN_FROM_ARRAY(block), code_point));
}

static bool32 test_arena_encode_check(void) {
    static const u32 CODE_POINTS[] = {0, 'a', 0x7Fu, 0x80u, 0x7FFu, 0x800u, 0xFFFDu, 0x10000u, 0x1F600u, 0x10FFFFu};
    static const u32 INCORRECT[] = {0xD800u, 0xDFFFu, 0x110000u, 0xFFFFFFFFu};
    arena memory = test_arena_make(3, 100, FALSE);

    for (usize index = 0; index < ARRAY_COUNT(CODE_POINTS); index += 1) {
        CHECK(test_arena_check(test_arena_encode_call, &CODE_POINTS[index],
                               utf8_code_point_encode_size(CODE_POINTS[index]), 1));
    }
    memory = test_arena_make(3, 100, FALSE);
    for (usize index = 0; index < ARRAY_COUNT(INCORRECT); index += 1) {
        CHECK(test_arena_failure_is(test_arena_encode_call, &INCORRECT[index], &memory, ERROR_CODE_ARGUMENT_INVALID));
    }
    return TRUE;
}

static test_function* const TESTS[] = {
    test_decode_limits_check,   test_decode_incorrect_check, test_decode_failures_check, test_encode_check,
    test_encode_failures_check, test_all_code_points_check,  test_fuzz_reference_check,  test_steps_check,
    test_arena_encode_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
