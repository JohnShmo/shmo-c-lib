/**
 * @file
 * Tests of the string functions.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * Some tests put the input strings and the destination at each possible position in one
 * area of memory. They compare each result with a result that a simple function calculates
 * from a copy of the area. Thus they examine each way in which the blocks can overlap.
 *
 * The tests of the functions that have the suffix `_in_arena` compare each result with the
 * result of the function that has a destination.
 */

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_AREA_SIZE 24
#define TEST_PIECE_COUNT 7

typedef enum test_operation {
    TEST_OPERATION_COPY,
    TEST_OPERATION_UPPER,
    TEST_OPERATION_LOWER,
    TEST_OPERATION_TERMINATED,
    TEST_OPERATION_REPEAT
} test_operation;

typedef struct test_area {
    char bytes[TEST_AREA_SIZE];
    char saved[TEST_AREA_SIZE];
} test_area;

static const string TEST_WORDS[] = {
    STRING_INITIALIZER("alpha"),
    STRING_INITIALIZER(""),
    STRING_INITIALIZER("gamma delta"),
};

/* ---------------------------------------------------------------------------------------------
 * Common operations
 * ------------------------------------------------------------------------------------------ */

/* The sizes of the random texts and patterns of the search test, and the number of its random cases. */
#define TEST_FIND_TEXT_SIZE 96
#define TEST_FIND_PATTERN_SIZE 24
#define TEST_FIND_ROUNDS 40000

static bool32 test_string_is(string text, const char* expected) {
    return (text.data != NULL) && string_match(text, string_from_terminated(expected));
}

static bool32 test_failure_is(string result, error_code code) {
    return (result.data == NULL) && (result.size == 0) && (error_code_get() == code);
}

static bool32 test_bytes_match(const char* left, const char* right, usize size) {
    for (usize index = 0; index < size; index += 1) {
        if (left[index] != right[index]) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_ranges_overlap(usize left_start, usize left_size, usize right_start, usize right_size) {
    return (left_size > 0) && (right_size > 0) && (left_start < (right_start + right_size)) &&
           (right_start < (left_start + left_size));
}

static u32 test_random_next(u32* state) {
    u32 value = *state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

/* Fills an area with letters in the two cases and with digits, and keeps a copy. */
static void test_area_prepare(test_area* area, usize seed) {
    for (usize index = 0; index < TEST_AREA_SIZE; index += 1) {
        usize value = (index * 7) + seed;
        char first = ((value % 3) == 0) ? 'A' : (((value % 3) == 1) ? 'a' : '0');
        usize range = ((value % 3) == 2) ? 10 : 26;

        area->bytes[index] = (char)(first + (char)(value % range));
        area->saved[index] = area->bytes[index];
    }
}

/* Fills an area with only two different letters. Thus short patterns occur many times. */
static void test_area_prepare_pairs(test_area* area, u32 seed) {
    for (usize index = 0; index < TEST_AREA_SIZE; index += 1) {
        u32 value = (seed + (u32)index) * 0x9E3779B1u;

        area->bytes[index] = (((value >> 15) & 1) != 0) ? 'a' : 'b';
        area->saved[index] = area->bytes[index];
    }
}

static bool32 test_area_is_unchanged(const test_area* area) {
    return test_bytes_match(area->bytes, area->saved, TEST_AREA_SIZE);
}

/* Tells if no byte changed that is not in the range. */
static bool32 test_area_keeps_outside(const test_area* area, usize start, usize size) {
    for (usize index = 0; index < TEST_AREA_SIZE; index += 1) {
        if (((index < start) || (index >= (start + size))) && (area->bytes[index] != area->saved[index])) {
            return FALSE;
        }
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Strings that use the bytes of their inputs
 * ------------------------------------------------------------------------------------------ */

static bool32 test_make_check(void) {
    static const char TEXT[] = "terminated";
    string literal = STRING_LITERAL("literal");
    string made = string_make(TEXT + 2, 3);
    string terminated = string_from_terminated(TEXT);
    string none = string_from_terminated(NULL);
    string empty = string_from_terminated("");

    CHECK(literal.size == 7);
    CHECK(literal.data[0] == 'l');
    CHECK(literal.data[6] == 'l');
    CHECK(made.data == TEXT + 2);
    CHECK(made.size == 3);
    CHECK(terminated.data == TEXT);
    CHECK(terminated.size == 10);
    CHECK(none.data == NULL);
    CHECK(none.size == 0);
    CHECK(empty.data != NULL);
    CHECK(empty.size == 0);
    CHECK(string_is_empty(none));
    CHECK(string_is_empty(empty));
    CHECK(!string_is_empty(made));
    CHECK(TEST_WORDS[0].size == 5);
    CHECK(TEST_WORDS[1].size == 0);
    CHECK(TEST_WORDS[2].size == 11);
    CHECK(test_string_is(TEST_WORDS[2], "gamma delta"));
    return TRUE;
}

static bool32 test_match_check(void) {
    static const char HIGH[] = {'a', '\x80'};
    string none = string_make(NULL, 0);

    CHECK(string_match(STRING_LITERAL("same"), STRING_LITERAL("same")));
    CHECK(!string_match(STRING_LITERAL("same"), STRING_LITERAL("sane")));
    CHECK(!string_match(STRING_LITERAL("same"), STRING_LITERAL("sam")));
    CHECK(string_match(none, STRING_LITERAL("")));
    CHECK(string_match(none, none));
    CHECK(!string_match(none, STRING_LITERAL("a")));

    CHECK(string_compare(STRING_LITERAL("abc"), STRING_LITERAL("abc")) == 0);
    CHECK(string_compare(STRING_LITERAL("abc"), STRING_LITERAL("abd")) < 0);
    CHECK(string_compare(STRING_LITERAL("abd"), STRING_LITERAL("abc")) > 0);
    CHECK(string_compare(STRING_LITERAL("ab"), STRING_LITERAL("abc")) < 0);
    CHECK(string_compare(STRING_LITERAL("abc"), STRING_LITERAL("ab")) > 0);
    CHECK(string_compare(STRING_LITERAL("b"), STRING_LITERAL("abc")) > 0);
    CHECK(string_compare(none, STRING_LITERAL("a")) < 0);
    CHECK(string_compare(STRING_LITERAL("a"), none) > 0);
    CHECK(string_compare(none, STRING_LITERAL("")) == 0);
    CHECK(string_compare(string_make(HIGH, 2), STRING_LITERAL("az")) > 0);
    return TRUE;
}

static bool32 test_affix_check(void) {
    string text = STRING_LITERAL("module.mq");
    string none = string_make(NULL, 0);

    CHECK(string_starts_with(text, STRING_LITERAL("module")));
    CHECK(string_starts_with(text, text));
    CHECK(string_starts_with(text, none));
    CHECK(!string_starts_with(text, STRING_LITERAL("modulo")));
    CHECK(!string_starts_with(text, STRING_LITERAL("module.mq.")));
    CHECK(string_starts_with(none, none));
    CHECK(!string_starts_with(none, STRING_LITERAL("m")));

    CHECK(string_ends_with(text, STRING_LITERAL(".mq")));
    CHECK(string_ends_with(text, text));
    CHECK(string_ends_with(text, none));
    CHECK(!string_ends_with(text, STRING_LITERAL(".mp")));
    CHECK(!string_ends_with(text, STRING_LITERAL("_module.mq")));
    CHECK(string_ends_with(none, none));
    CHECK(!string_ends_with(none, STRING_LITERAL("q")));
    return TRUE;
}

static bool32 test_find_check(void) {
    string text = STRING_LITERAL("one two one two");
    string none = string_make(NULL, 0);

    CHECK(string_find(text, STRING_LITERAL("one")) == 0);
    CHECK(string_find(text, STRING_LITERAL("two")) == 4);
    CHECK(string_find(text, STRING_LITERAL("o o")) == 6);
    CHECK(string_find(text, STRING_LITERAL("e t")) == 2);
    CHECK(string_find(text, STRING_LITERAL("two ")) == 4);
    CHECK(string_find(text, text) == 0);
    CHECK(string_find(text, STRING_LITERAL("three")) == STRING_INDEX_NONE);
    CHECK(string_find(text, STRING_LITERAL("one two one two ")) == STRING_INDEX_NONE);
    CHECK(string_find(text, none) == 0);
    CHECK(string_find(none, none) == 0);
    CHECK(string_find(none, STRING_LITERAL("o")) == STRING_INDEX_NONE);
    CHECK(string_find(STRING_LITERAL("aab"), STRING_LITERAL("ab")) == 1);

    CHECK(string_find_last(text, STRING_LITERAL("one")) == 8);
    CHECK(string_find_last(text, STRING_LITERAL("two")) == 12);
    CHECK(string_find_last(text, STRING_LITERAL("one two o")) == 0);
    CHECK(string_find_last(text, text) == 0);
    CHECK(string_find_last(text, STRING_LITERAL("three")) == STRING_INDEX_NONE);
    CHECK(string_find_last(text, none) == text.size);
    CHECK(string_find_last(none, none) == 0);
    CHECK(string_find_last(none, STRING_LITERAL("o")) == STRING_INDEX_NONE);
    CHECK(string_find_last(STRING_LITERAL("abb"), STRING_LITERAL("ab")) == 0);
    return TRUE;
}

/* Gives the position of the first or of the last occurrence of a pattern: each position gets a comparison. */
static usize test_find_plain(string text, string pattern, bool32 last) {
    usize found = STRING_INDEX_NONE;

    if (pattern.size > text.size) {
        return STRING_INDEX_NONE;
    }
    for (usize index = 0; index <= (text.size - pattern.size); index += 1) {
        if (test_bytes_match(text.data + index, pattern.data, pattern.size)) {
            found = index;
            if (!last) {
                break;
            }
        }
    }
    return found;
}

/* Makes sure that the two search functions give the positions of the plain search. */
static bool32 test_find_agrees(string text, string pattern) {
    CHECK(string_find(text, pattern) == test_find_plain(text, pattern, FALSE));
    CHECK(string_find_last(text, pattern) == test_find_plain(text, pattern, TRUE));
    return TRUE;
}

/* Writes the bits of a number as the letters `a` and `b`. Gives the text. */
static string test_make_letters(char* bytes, u32 bits, usize size) {
    for (usize index = 0; index < size; index += 1) {
        bytes[index] = (char)('a' + ((bits >> index) & 1u));
    }
    return string_make(bytes, size);
}

/*
 * The search of a pattern of more than a few bytes examines no position two times. These tests compare it with
 * the plain search. They use each pattern and each text of two letters up to a size. Then they use random texts
 * that hold parts of their pattern.
 */
static bool32 test_find_long_check(void) {
    static char text_bytes[TEST_FIND_TEXT_SIZE];
    static char pattern_bytes[TEST_FIND_PATTERN_SIZE];
    u32 state = 0x9E3779B9u;

    for (usize pattern_size = 1; pattern_size <= 7; pattern_size += 1) {
        for (u32 pattern_bits = 0; pattern_bits < (1u << pattern_size); pattern_bits += 1) {
            string pattern = test_make_letters(pattern_bytes, pattern_bits, pattern_size);

            for (usize text_size = 0; text_size <= 10; text_size += 1) {
                for (u32 text_bits = 0; text_bits < (1u << text_size); text_bits += 1) {
                    CHECK(test_find_agrees(test_make_letters(text_bytes, text_bits, text_size), pattern));
                }
            }
        }
    }
    for (usize round = 0; round < TEST_FIND_ROUNDS; round += 1) {
        usize pattern_size = 1 + (test_random_next(&state) % TEST_FIND_PATTERN_SIZE);
        usize period = 1 + (test_random_next(&state) % pattern_size);
        usize letters = 1 + (test_random_next(&state) % 3);
        usize text_size = test_random_next(&state) % (TEST_FIND_TEXT_SIZE + 1);
        usize position = 0;

        /* A pattern with a period, and sometimes one byte that breaks the period. */
        for (usize index = 0; index < pattern_size; index += 1) {
            pattern_bytes[index] =
                (index < period) ? (char)('a' + (test_random_next(&state) % letters)) : pattern_bytes[index - period];
        }
        if ((test_random_next(&state) % 3) == 0) {
            pattern_bytes[test_random_next(&state) % pattern_size] = 'z';
        }
        /* A text of parts of the pattern, with a different byte between some of them. */
        while (position < text_size) {
            usize start = test_random_next(&state) % pattern_size;
            usize size = MIN(1 + (test_random_next(&state) % (pattern_size - start)), text_size - position);

            memory_copy(text_bytes + position, pattern_bytes + start, size);
            position += size;
            if ((position < text_size) && ((test_random_next(&state) % 4) == 0)) {
                text_bytes[position] = (char)('a' + (test_random_next(&state) % 4));
                position += 1;
            }
        }
        CHECK(test_find_agrees(string_make(text_bytes, text_size), string_make(pattern_bytes, pattern_size)));
    }
    return TRUE;
}

static bool32 test_slice_check(void) {
    string text = STRING_LITERAL("0123456789");
    string none = string_make(NULL, 0);
    string part;

    error_code_set(ERROR_CODE_NONE);
    part = string_slice(text, 2, 5);
    CHECK(part.data == text.data + 2);
    CHECK(test_string_is(part, "234"));
    CHECK(string_match(string_slice(text, 0, text.size), text));
    part = string_slice(text, 10, 10);
    CHECK(part.data == text.data + 10);
    CHECK(part.size == 0);
    part = string_slice(text, 4, 4);
    CHECK(part.data == text.data + 4);
    CHECK(part.size == 0);
    part = string_slice(none, 0, 0);
    CHECK(part.data == NULL);
    CHECK(part.size == 0);
    CHECK(error_code_get() == ERROR_CODE_NONE);

    CHECK(test_failure_is(string_slice(text, 5, 4), ERROR_CODE_RANGE_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(string_slice(text, 0, 11), ERROR_CODE_RANGE_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(string_slice(text, 11, 11), ERROR_CODE_RANGE_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(string_slice(none, 0, 1), ERROR_CODE_RANGE_INVALID));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_trim_check(void) {
    string text = STRING_LITERAL(" \t\r\n\v\f text  here \n");
    string blank = STRING_LITERAL(" \t ");
    string none = string_make(NULL, 0);
    string part;

    CHECK(test_string_is(string_trim(text), "text  here"));
    CHECK(test_string_is(string_trim_start(text), "text  here \n"));
    CHECK(test_string_is(string_trim_end(text), " \t\r\n\v\f text  here"));
    CHECK(test_string_is(string_trim(STRING_LITERAL("x")), "x"));
    part = string_trim(blank);
    CHECK(part.size == 0);
    CHECK(part.data == blank.data);
    part = string_trim_start(blank);
    CHECK(part.size == 0);
    CHECK(part.data == blank.data + 3);
    part = string_trim(none);
    CHECK(part.data == NULL);
    CHECK(part.size == 0);
    return TRUE;
}

static bool32 test_cut_check(void) {
    string text = STRING_LITERAL("key = value = more");
    string list = STRING_LITERAL("a,bc,,d,");
    string none = string_make(NULL, 0);
    string before = none;
    string after = none;
    string rest = list;
    usize count = 0;
    usize total = 0;

    CHECK(string_cut(text, STRING_LITERAL(" = "), &before, &after));
    CHECK(test_string_is(before, "key"));
    CHECK(test_string_is(after, "value = more"));
    CHECK(string_cut(text, STRING_LITERAL("more"), &before, &after));
    CHECK(test_string_is(before, "key = value = "));
    CHECK(after.size == 0);
    CHECK(after.data == text.data + text.size);

    CHECK(!string_cut(text, STRING_LITERAL(";"), &before, &after));
    CHECK(string_match(before, text));
    CHECK(after.size == 0);
    CHECK(after.data == text.data + text.size);
    CHECK(!string_cut(text, none, &before, &after));
    CHECK(string_match(before, text));
    CHECK(after.size == 0);
    CHECK(!string_cut(none, STRING_LITERAL(","), &before, &after));
    CHECK(before.data == NULL);
    CHECK(after.data == NULL);

    /* The two results can be the same object as an input of the next call. */
    while (rest.size > 0) {
        string piece = none;

        string_cut(rest, STRING_LITERAL(","), &piece, &rest);
        count += 1;
        total += piece.size;
    }
    CHECK(count == 4);
    CHECK(total == 4);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Strings that the function writes into a destination
 * ------------------------------------------------------------------------------------------ */

static bool32 test_copy_check(void) {
    char block[8];
    span destination = SPAN_FROM_ARRAY(block);
    string text = STRING_LITERAL("copy me");
    string result;

    error_code_set(ERROR_CODE_NONE);
    memory_fill(block, '#', sizeof(block));
    CHECK(string_copy_size(text) == 7);
    result = string_copy(destination, text);
    CHECK(result.data == block);
    CHECK(test_string_is(result, "copy me"));
    CHECK(block[7] == '#');
    result = string_copy(memory_make_span(block, 7), text);
    CHECK(test_string_is(result, "copy me"));
    result = string_copy(destination, string_make(NULL, 0));
    CHECK(result.data == block);
    CHECK(result.size == 0);
    result = string_copy(memory_make_span(block, 0), string_make(NULL, 0));
    CHECK(result.data == block);
    CHECK(result.size == 0);
    CHECK(error_code_get() == ERROR_CODE_NONE);

    memory_fill(block, '#', sizeof(block));
    CHECK(test_failure_is(string_copy(memory_make_span(block, 6), text), ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(block[0] == '#');
    CHECK(test_failure_is(string_copy(memory_make_span(NULL, 0), text), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_copy(memory_make_span(NULL, 0), string_make(NULL, 0)), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_copy(destination, string_make(NULL, 3)), ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_case_check(void) {
    char block[16];
    span destination = SPAN_FROM_ARRAY(block);
    string text = STRING_LITERAL("Mixed_Case-09 @[`{");
    string word = STRING_LITERAL("az AZ");

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_to_upper_size(word) == 5);
    CHECK(string_to_lower_size(word) == 5);
    CHECK(test_string_is(string_to_upper(destination, word), "AZ AZ"));
    CHECK(test_string_is(string_to_lower(destination, word), "az az"));
    CHECK(test_string_is(string_to_upper(destination, string_slice(text, 0, 13)), "MIXED_CASE-09"));
    CHECK(test_string_is(string_to_lower(destination, string_slice(text, 0, 13)), "mixed_case-09"));
    CHECK(test_string_is(string_to_upper(destination, string_slice(text, 13, 18)), " @[`{"));
    CHECK(test_string_is(string_to_lower(destination, string_slice(text, 13, 18)), " @[`{"));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    CHECK(test_failure_is(string_to_upper(destination, text), ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(string_to_lower(memory_make_span(NULL, 16), word), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_to_lower(destination, string_make(NULL, 1)), ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_terminated_check(void) {
    char block[8];
    string text = STRING_LITERAL("path/to");
    char* result;

    error_code_set(ERROR_CODE_NONE);
    memory_fill(block, '#', sizeof(block));
    CHECK(string_to_terminated_size(text) == 8);
    CHECK(string_to_terminated_size(string_make(NULL, 0)) == 1);
    result = string_to_terminated(SPAN_FROM_ARRAY(block), text);
    CHECK(result == block);
    CHECK(block[7] == '\0');
    CHECK(string_match(string_from_terminated(result), text));
    memory_fill(block, '#', sizeof(block));
    result = string_to_terminated(memory_make_span(block, 1), string_make(NULL, 0));
    CHECK(result == block);
    CHECK(block[0] == '\0');
    CHECK(block[1] == '#');
    CHECK(error_code_get() == ERROR_CODE_NONE);

    memory_fill(block, '#', sizeof(block));
    CHECK(string_to_terminated(memory_make_span(block, 7), text) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    CHECK(block[0] == '#');
    CHECK(string_to_terminated(memory_make_span(NULL, 8), text) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    CHECK(string_to_terminated(memory_make_span(block, 0), string_make(NULL, 0)) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_concatenate_check(void) {
    char block[16];
    span destination = SPAN_FROM_ARRAY(block);
    string none = string_make(NULL, 0);
    string result;

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_concatenate_size(STRING_LITERAL("left"), STRING_LITERAL("right")) == 9);
    CHECK(string_concatenate_size(none, none) == 0);
    result = string_concatenate(destination, STRING_LITERAL("left"), STRING_LITERAL("right"));
    CHECK(result.data == block);
    CHECK(test_string_is(result, "leftright"));
    CHECK(test_string_is(string_concatenate(destination, none, STRING_LITERAL("right")), "right"));
    CHECK(test_string_is(string_concatenate(destination, STRING_LITERAL("left"), none), "left"));
    result = string_concatenate(destination, none, none);
    CHECK(result.data == block);
    CHECK(result.size == 0);

    /* The destination contains the first string, and then the second string. */
    result = string_copy(destination, STRING_LITERAL("base"));
    result = string_concatenate(destination, result, STRING_LITERAL(".mq"));
    CHECK(test_string_is(result, "base.mq"));
    result = string_concatenate(destination, STRING_LITERAL("src/"), result);
    CHECK(test_string_is(result, "src/base.mq"));
    result = string_concatenate(destination, result, string_slice(result, 3, 5));
    CHECK(test_string_is(result, "src/base.mq/b"));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    /* Each half of the destination must move to the position of the other half. */
    result = string_copy(destination, STRING_LITERAL("12345678"));
    CHECK(test_failure_is(
        string_concatenate(memory_make_span(block, 8), string_slice(result, 4, 8), string_slice(result, 0, 4)),
        ERROR_CODE_SPAN_OVERLAP));
    CHECK(test_string_is(result, "12345678"));
    CHECK(
        test_failure_is(string_concatenate(memory_make_span(block, 8), STRING_LITERAL("left"), STRING_LITERAL("right")),
                        ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(string_concatenate(memory_make_span(NULL, 0), none, none), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_concatenate(destination, string_make(NULL, 2), none), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_concatenate(destination, none, string_make(NULL, 2)), ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_join_check(void) {
    char block[32];
    string moved[2];
    span destination = SPAN_FROM_ARRAY(block);
    string none = string_make(NULL, 0);
    string result;

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_join_size(TEST_WORDS, 3, STRING_LITERAL(", ")) == 20);
    CHECK(string_join_size(TEST_WORDS, 1, STRING_LITERAL(", ")) == 5);
    CHECK(string_join_size(TEST_WORDS, 0, STRING_LITERAL(", ")) == 0);
    CHECK(string_join_size(NULL, 0, none) == 0);
    result = string_join(destination, TEST_WORDS, 3, STRING_LITERAL(", "));
    CHECK(result.data == block);
    CHECK(test_string_is(result, "alpha, , gamma delta"));
    CHECK(test_string_is(string_join(destination, TEST_WORDS, 3, none), "alphagamma delta"));
    CHECK(test_string_is(string_join(destination, TEST_WORDS, 1, STRING_LITERAL(", ")), "alpha"));
    CHECK(test_string_is(string_join(destination, TEST_WORDS + 1, 2, STRING_LITERAL("-")), "-gamma delta"));
    result = string_join(destination, TEST_WORDS, 0, STRING_LITERAL(", "));
    CHECK(result.data == block);
    CHECK(result.size == 0);
    result = string_join(destination, NULL, 0, none);
    CHECK(result.data == block);
    CHECK(result.size == 0);

    /* The strings are in the destination. The first result is shorter, and the second longer. */
    result = string_copy(destination, STRING_LITERAL("ab--cd"));
    moved[0] = string_slice(result, 0, 2);
    moved[1] = string_slice(result, 4, 6);
    result = string_join(destination, moved, 2, none);
    CHECK(test_string_is(result, "abcd"));
    moved[0] = string_slice(result, 0, 2);
    moved[1] = string_slice(result, 2, 4);
    result = string_join(destination, moved, 2, STRING_LITERAL(" :: "));
    CHECK(test_string_is(result, "ab :: cd"));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    CHECK(test_failure_is(string_join(memory_make_span(block, 19), TEST_WORDS, 3, STRING_LITERAL(", ")),
                          ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(string_join(memory_make_span(NULL, 32), TEST_WORDS, 3, none), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_join(destination, NULL, 2, none), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_join(destination, TEST_WORDS, 3, string_make(NULL, 1)), ERROR_CODE_ARGUMENT_INVALID));
    moved[0] = STRING_LITERAL("valid");
    moved[1] = string_make(NULL, 4);
    CHECK(test_failure_is(string_join(destination, moved, 2, none), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(string_join_size(NULL, 2, none) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    /* The array of the strings is in the destination. */
    moved[0] = STRING_LITERAL("first");
    moved[1] = STRING_LITERAL("second");
    CHECK(
        test_failure_is(string_join(memory_make_span(moved, sizeof(moved)), moved, 2, none), ERROR_CODE_SPAN_OVERLAP));
    CHECK(test_string_is(moved[0], "first"));
    CHECK(test_string_is(moved[1], "second"));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_repeat_check(void) {
    char block[16];
    span destination = SPAN_FROM_ARRAY(block);
    string none = string_make(NULL, 0);
    string result;

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_repeat_size(STRING_LITERAL("abc"), 5) == 15);
    CHECK(string_repeat_size(STRING_LITERAL("abc"), 0) == 0);
    CHECK(string_repeat_size(none, 9) == 0);
    result = string_repeat(destination, STRING_LITERAL("abc"), 5);
    CHECK(result.data == block);
    CHECK(test_string_is(result, "abcabcabcabcabc"));
    CHECK(test_string_is(string_repeat(destination, STRING_LITERAL("abc"), 1), "abc"));
    CHECK(test_string_is(string_repeat(destination, STRING_LITERAL("-"), 16), "----------------"));
    result = string_repeat(destination, STRING_LITERAL("abc"), 0);
    CHECK(result.data == block);
    CHECK(result.size == 0);
    result = string_repeat(destination, none, 1000);
    CHECK(result.data == block);
    CHECK(result.size == 0);
    CHECK(error_code_get() == ERROR_CODE_NONE);

    CHECK(test_failure_is(string_repeat(destination, STRING_LITERAL("abc"), 6), ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(string_repeat(memory_make_span(NULL, 0), none, 0), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_repeat(destination, string_make(NULL, 1), 2), ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_replace_check(void) {
    char block[24];
    span destination = SPAN_FROM_ARRAY(block);
    string text = STRING_LITERAL("a-b--c-");
    string none = string_make(NULL, 0);
    string result;

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_replace_size(text, STRING_LITERAL("-"), STRING_LITERAL("::")) == 11);
    CHECK(string_replace_size(text, STRING_LITERAL("-"), none) == 3);
    CHECK(string_replace_size(text, STRING_LITERAL("--"), STRING_LITERAL("+")) == 6);
    CHECK(string_replace_size(text, STRING_LITERAL("x"), STRING_LITERAL("long text")) == 7);
    CHECK(string_replace_size(none, STRING_LITERAL("x"), STRING_LITERAL("y")) == 0);
    result = string_replace(destination, text, STRING_LITERAL("-"), STRING_LITERAL("::"));
    CHECK(result.data == block);
    CHECK(test_string_is(result, "a::b::::c::"));
    CHECK(test_string_is(string_replace(destination, text, STRING_LITERAL("-"), none), "abc"));
    CHECK(test_string_is(string_replace(destination, text, STRING_LITERAL("--"), STRING_LITERAL("+")), "a-b+c-"));
    CHECK(test_string_is(string_replace(destination, text, STRING_LITERAL("x"), STRING_LITERAL("y")), "a-b--c-"));
    CHECK(test_string_is(string_replace(destination, text, text, STRING_LITERAL("all")), "all"));
    CHECK(test_string_is(
        string_replace(destination, STRING_LITERAL("aaaaa"), STRING_LITERAL("aa"), STRING_LITERAL("b")), "bba"));
    result = string_replace(destination, none, STRING_LITERAL("x"), STRING_LITERAL("y"));
    CHECK(result.data == block);
    CHECK(result.size == 0);
    result = string_replace(destination, STRING_LITERAL("xx"), STRING_LITERAL("x"), none);
    CHECK(result.data == block);
    CHECK(result.size == 0);

    /* The destination contains the string. */
    result = string_copy(destination, STRING_LITERAL("one, two, three"));
    result = string_replace(destination, result, STRING_LITERAL(", "), STRING_LITERAL(" and "));
    CHECK(test_string_is(result, "one and two and three"));
    result = string_replace(destination, result, STRING_LITERAL(" and "), STRING_LITERAL("+"));
    CHECK(test_string_is(result, "one+two+three"));
    result = string_replace(destination, result, STRING_LITERAL("+"), STRING_LITERAL("/"));
    CHECK(test_string_is(result, "one/two/three"));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    /* The pattern or the replacement is in the part of the destination that receives bytes. */
    result = string_copy(destination, STRING_LITERAL("abcabc"));
    CHECK(test_failure_is(
        string_replace(destination, STRING_LITERAL("xbx"), string_slice(result, 1, 2), STRING_LITERAL("y")),
        ERROR_CODE_SPAN_OVERLAP));
    CHECK(test_failure_is(
        string_replace(destination, STRING_LITERAL("xbx"), STRING_LITERAL("b"), string_slice(result, 0, 2)),
        ERROR_CODE_SPAN_OVERLAP));
    CHECK(test_string_is(result, "abcabc"));
    error_code_set(ERROR_CODE_NONE);
    result = string_replace(destination, STRING_LITERAL("xyz"), string_slice(result, 1, 2), string_slice(result, 0, 2));
    CHECK(test_string_is(result, "xyz"));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    /* The string starts before the destination. The function must move the string, and the
     * pattern is after the result but in the bytes that the string then has. */
    result = string_copy(destination, STRING_LITERAL("a-b-c-dx.-"));
    CHECK(test_failure_is(
        string_replace(memory_make_span(block + 2, 10), string_slice(result, 0, 8), string_slice(result, 9, 10), none),
        ERROR_CODE_SPAN_OVERLAP));
    CHECK(test_string_is(result, "a-b-c-dx.-"));
    error_code_set(ERROR_CODE_NONE);
    result = string_replace(memory_make_span(block + 2, 10), string_slice(result, 0, 8), STRING_LITERAL("-"), none);
    CHECK(result.data == block + 2);
    CHECK(test_string_is(result, "abcdx"));
    CHECK(error_code_get() == ERROR_CODE_NONE);

    CHECK(test_failure_is(string_replace(memory_make_span(block, 10), text, STRING_LITERAL("-"), STRING_LITERAL("::")),
                          ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(string_replace(memory_make_span(NULL, 24), text, STRING_LITERAL("-"), none),
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_replace(destination, text, none, STRING_LITERAL("y")), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_replace(destination, text, STRING_LITERAL(""), STRING_LITERAL("y")),
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_replace(destination, string_make(NULL, 1), STRING_LITERAL("-"), none),
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(string_replace(destination, text, STRING_LITERAL("-"), string_make(NULL, 1)),
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(string_replace_size(text, none, none) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* The strings have sizes that no object can have. The functions must fail before they read
 * the bytes. */
static bool32 test_size_overflow_check(void) {
    char block[8];
    string parts[3];
    span destination = SPAN_FROM_ARRAY(block);
    string huge = string_make("huge", USIZE_MAX - 2);
    string half = string_make("half", (USIZE_MAX / 2) + 1);
    string most = string_make("most", USIZE_MAX);
    string none = string_make(NULL, 0);

    parts[0] = half;
    parts[1] = none;
    parts[2] = half;
    memory_fill(block, '#', sizeof(block));

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_concatenate_size(huge, STRING_LITERAL("a")) == USIZE_MAX - 1);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    CHECK(string_concatenate_size(huge, STRING_LITERAL("ab")) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(test_failure_is(string_concatenate(destination, huge, STRING_LITERAL("ab")), ERROR_CODE_SIZE_OVERFLOW));
    CHECK(test_failure_is(string_concatenate(destination, half, half), ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_join_size(parts, 3, none) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(test_failure_is(string_join(destination, parts, 3, none), ERROR_CODE_SIZE_OVERFLOW));
    parts[2] = STRING_LITERAL("a");
    CHECK(test_failure_is(string_join(destination, parts, 3, half), ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_repeat_size(STRING_LITERAL("ab"), (USIZE_MAX / 2) + 1) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_repeat_size(STRING_LITERAL("ab"), USIZE_MAX / 2) == USIZE_MAX - 1);
    CHECK(string_repeat_size(STRING_LITERAL("a"), USIZE_MAX - 1) == USIZE_MAX - 1);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    CHECK(string_repeat_size(STRING_LITERAL("a"), USIZE_MAX) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_repeat_size(STRING_LITERAL("abc"), USIZE_MAX / 3) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(test_failure_is(string_repeat(destination, STRING_LITERAL("ab"), USIZE_MAX), ERROR_CODE_SIZE_OVERFLOW));
    CHECK(test_failure_is(string_repeat(destination, half, 2), ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_replace_size(STRING_LITERAL("aaa"), STRING_LITERAL("a"), half) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    CHECK(test_failure_is(string_replace(destination, STRING_LITERAL("aaa"), STRING_LITERAL("a"), half),
                          ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_to_terminated_size(huge) == USIZE_MAX - 1);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    CHECK(string_to_terminated_size(most) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_to_terminated(destination, most) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);

    for (usize index = 0; index < sizeof(block); index += 1) {
        CHECK(block[index] == '#');
    }
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* A function that succeeds must not change the error code. */
static bool32 test_error_code_check(void) {
    char block[16];
    span destination = SPAN_FROM_ARRAY(block);
    string text = STRING_LITERAL("text");
    string before;
    string after;

    error_code_set(ERROR_CODE_RANGE_INVALID);
    CHECK(string_slice(text, 1, 3).size == 2);
    CHECK(string_find(text, STRING_LITERAL("q")) == STRING_INDEX_NONE);
    CHECK(!string_cut(text, STRING_LITERAL("q"), &before, &after));
    CHECK(string_copy(destination, text).size == 4);
    CHECK(string_to_upper(destination, text).size == 4);
    CHECK(string_to_lower(destination, text).size == 4);
    CHECK(string_to_terminated(destination, text) == block);
    CHECK(string_concatenate(destination, text, text).size == 8);
    CHECK(string_join(destination, TEST_WORDS, 2, text).size == 9);
    CHECK(string_repeat(destination, text, 3).size == 12);
    CHECK(string_replace(destination, text, STRING_LITERAL("t"), STRING_LITERAL("TT")).size == 6);
    CHECK(string_concatenate_size(text, text) == 8);
    CHECK(string_join_size(TEST_WORDS, 2, text) == 9);
    CHECK(string_repeat_size(text, 3) == 12);
    CHECK(string_replace_size(text, STRING_LITERAL("t"), STRING_LITERAL("TT")) == 6);
    CHECK(string_to_terminated_size(text) == 5);
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Overlap of the destination and one input string
 * ------------------------------------------------------------------------------------------ */

static char test_byte_convert(char byte, test_operation operation) {
    if ((operation == TEST_OPERATION_UPPER) && (byte >= 'a') && (byte <= 'z')) {
        return (char)(byte - 32);
    }
    if ((operation == TEST_OPERATION_LOWER) && (byte >= 'A') && (byte <= 'Z')) {
        return (char)(byte + 32);
    }
    return byte;
}

static bool32 test_single_case_check(test_operation operation, usize source, usize size, usize target, usize count) {
    test_area area;
    char expected[TEST_AREA_SIZE];
    usize expected_size = 0;
    usize copies = (operation == TEST_OPERATION_REPEAT) ? count : 1;
    usize needed;
    string text;
    span destination;
    string result = string_make(NULL, 0);

    test_area_prepare(&area, source + size);
    needed = (size * copies) + ((operation == TEST_OPERATION_TERMINATED) ? 1 : 0);
    if ((target + needed) > TEST_AREA_SIZE) {
        return TRUE;
    }
    for (usize copy = 0; copy < copies; copy += 1) {
        for (usize index = 0; index < size; index += 1) {
            expected[expected_size] = test_byte_convert(area.saved[source + index], operation);
            expected_size += 1;
        }
    }
    if (operation == TEST_OPERATION_TERMINATED) {
        expected[expected_size] = '\0';
        expected_size += 1;
    }

    text = string_make(area.bytes + source, size);
    destination = memory_make_span(area.bytes + target, needed);
    switch (operation) {
        case TEST_OPERATION_COPY:
            CHECK(string_copy_size(text) == needed);
            result = string_copy(destination, text);
            break;
        case TEST_OPERATION_UPPER:
            CHECK(string_to_upper_size(text) == needed);
            result = string_to_upper(destination, text);
            break;
        case TEST_OPERATION_LOWER:
            CHECK(string_to_lower_size(text) == needed);
            result = string_to_lower(destination, text);
            break;
        case TEST_OPERATION_TERMINATED:
            CHECK(string_to_terminated_size(text) == needed);
            result = string_make(string_to_terminated(destination, text), needed);
            break;
        case TEST_OPERATION_REPEAT:
            CHECK(string_repeat_size(text, count) == needed);
            result = string_repeat(destination, text, count);
            break;
    }
    CHECK(result.data == area.bytes + target);
    CHECK(result.size == needed);
    CHECK(test_bytes_match(result.data, expected, expected_size));
    CHECK(test_area_keeps_outside(&area, target, needed));
    return TRUE;
}

static bool32 test_single_overlap_check(void) {
    volatile usize limit = TEST_AREA_SIZE;

    error_code_set(ERROR_CODE_NONE);
    for (usize source = 0; source <= limit; source += 1) {
        for (usize size = 0; (size <= 6) && ((source + size) <= limit); size += 1) {
            for (usize target = 0; target <= limit; target += 1) {
                CHECK(test_single_case_check(TEST_OPERATION_COPY, source, size, target, 1));
                CHECK(test_single_case_check(TEST_OPERATION_UPPER, source, size, target, 1));
                CHECK(test_single_case_check(TEST_OPERATION_LOWER, source, size, target, 1));
                CHECK(test_single_case_check(TEST_OPERATION_TERMINATED, source, size, target, 1));
                for (usize count = 0; count <= 4; count += 1) {
                    CHECK(test_single_case_check(TEST_OPERATION_REPEAT, source, size, target, count));
                }
            }
        }
    }
    CHECK(error_code_get() == ERROR_CODE_NONE);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Overlap of the destination and a sequence of input strings
 * ------------------------------------------------------------------------------------------ */

/* Examines one call of string_join. `starts` and `sizes` give the position of each string in
 * the area. The separator is the last entry. `successes` counts the calls that give a result. */
static bool32 test_join_case_check(const usize* starts, const usize* sizes, usize count, usize target,
                                   usize* successes) {
    test_area area;
    string parts[TEST_PIECE_COUNT];
    char expected[TEST_AREA_SIZE];
    usize total = 0;
    usize offset = 0;
    bool32 forward = TRUE;
    bool32 backward = TRUE;
    string separator;
    string result;

    test_area_prepare(&area, target + count);
    for (usize index = 0; index < count; index += 1) {
        parts[index] = string_make(area.bytes + starts[index], sizes[index]);
        total += sizes[index] + ((index > 0) ? sizes[count] : 0);
    }
    separator = string_make(area.bytes + starts[count], sizes[count]);
    if ((target + total) > TEST_AREA_SIZE) {
        return TRUE;
    }

    /* A piece is one string or one separator. The two sequences are in string.c. */
    for (usize piece = 0; piece < ((count * 2) - 1); piece += 1) {
        usize which = ((piece % 2) == 0) ? (piece / 2) : count;
        usize end = offset + sizes[which];

        for (usize index = 0; index < sizes[which]; index += 1) {
            expected[offset + index] = area.saved[starts[which] + index];
        }
        if (test_ranges_overlap(starts[which], sizes[which], target, offset)) {
            forward = FALSE;
        }
        if (test_ranges_overlap(starts[which], sizes[which], target + end, total - end)) {
            backward = FALSE;
        }
        offset = end;
    }

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_join_size(parts, count, separator) == total);
    result = string_join(memory_make_span(area.bytes + target, total), parts, count, separator);
    if (forward || backward) {
        CHECK(result.data == area.bytes + target);
        CHECK(result.size == total);
        CHECK(test_bytes_match(result.data, expected, total));
        CHECK(test_area_keeps_outside(&area, target, total));
        CHECK(error_code_get() == ERROR_CODE_NONE);
        *successes += 1;
    } else {
        CHECK(test_failure_is(result, ERROR_CODE_SPAN_OVERLAP));
        CHECK(test_area_is_unchanged(&area));
    }
    return TRUE;
}

static bool32 test_concatenate_overlap_check(void) {
    volatile usize limit = 12;
    usize starts[3];
    usize sizes[3];
    usize cases = 0;
    usize successes = 0;

    starts[2] = 0;
    sizes[2] = 0;
    for (starts[0] = 0; starts[0] <= limit; starts[0] += 1) {
        for (sizes[0] = 0; sizes[0] <= 4; sizes[0] += 1) {
            for (starts[1] = 0; starts[1] <= limit; starts[1] += 1) {
                for (sizes[1] = 0; sizes[1] <= 4; sizes[1] += 1) {
                    for (usize target = 0; target <= limit; target += 1) {
                        CHECK(test_join_case_check(starts, sizes, 2, target, &successes));
                        cases += 1;
                    }
                }
            }
        }
    }
    CHECK(successes > (cases / 2));
    CHECK(successes < cases);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_join_overlap_check(void) {
    volatile u32 rounds = 60000;
    u32 state = 0x9E3779B9;
    usize starts[TEST_PIECE_COUNT + 1];
    usize sizes[TEST_PIECE_COUNT + 1];
    usize successes = 0;

    for (u32 round = 0; round < rounds; round += 1) {
        usize count = 1 + (test_random_next(&state) % 4);
        usize target = test_random_next(&state) % 14;

        for (usize index = 0; index <= count; index += 1) {
            starts[index] = test_random_next(&state) % 18;
            sizes[index] = test_random_next(&state) % 4;
        }
        CHECK(test_join_case_check(starts, sizes, count, target, &successes));
    }
    CHECK(successes > (rounds / 8));
    CHECK(successes < rounds);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Overlap of the destination and the input string of string_replace
 * ------------------------------------------------------------------------------------------ */

static bool32 test_replace_case_check(usize source, usize size, usize target, usize spare, string pattern,
                                      string replacement, usize* successes) {
    test_area area;
    char expected[TEST_AREA_SIZE * 3];
    usize total = 0;
    usize count = 0;
    usize position = 0;
    usize capacity;
    bool32 possible;
    string text;
    string result;

    test_area_prepare_pairs(&area, (u32)(source + (size * 31)));
    while (position < size) {
        if (((size - position) >= pattern.size) &&
            test_bytes_match(area.saved + source + position, pattern.data, pattern.size)) {
            for (usize index = 0; index < replacement.size; index += 1) {
                expected[total + index] = replacement.data[index];
            }
            total += replacement.size;
            position += pattern.size;
            count += 1;
        } else {
            expected[total] = area.saved[source + position];
            total += 1;
            position += 1;
        }
    }
    capacity = total + spare;
    if ((target + capacity) > TEST_AREA_SIZE) {
        return TRUE;
    }

    /* The conditions for a failure are in the description of string_replace. */
    possible = !((count > 0) && test_ranges_overlap(source, size, target, total) &&
                 (replacement.size <= pattern.size) && (source < target) && (capacity < size));

    text = string_make(area.bytes + source, size);
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_replace_size(text, pattern, replacement) == total);
    result = string_replace(memory_make_span(area.bytes + target, capacity), text, pattern, replacement);
    if (possible) {
        CHECK(result.data == area.bytes + target);
        CHECK(result.size == total);
        CHECK(test_bytes_match(result.data, expected, total));
        CHECK(test_area_keeps_outside(&area, target, capacity));
        CHECK(error_code_get() == ERROR_CODE_NONE);
        *successes += 1;
    } else {
        CHECK(test_failure_is(result, ERROR_CODE_SPAN_OVERLAP));
        CHECK(test_area_is_unchanged(&area));
    }
    return TRUE;
}

static bool32 test_replace_overlap_check(void) {
    static const string PATTERNS[] = {
        STRING_INITIALIZER("a"),
        STRING_INITIALIZER("ab"),
        STRING_INITIALIZER("bb"),
        STRING_INITIALIZER("aba"),
    };
    static const string REPLACEMENTS[] = {
        STRING_INITIALIZER(""),    STRING_INITIALIZER("X"),    STRING_INITIALIZER("ba"),
        STRING_INITIALIZER("XYZ"), STRING_INITIALIZER("abab"),
    };
    volatile usize limit = TEST_AREA_SIZE;
    usize cases = 0;
    usize successes = 0;

    for (usize source = 0; source <= limit; source += 1) {
        for (usize size = 0; (size <= 7) && ((source + size) <= limit); size += 1) {
            for (usize target = 0; target <= limit; target += 1) {
                for (usize spare = 0; spare <= 6; spare += 3) {
                    for (usize pattern = 0; pattern < ARRAY_COUNT(PATTERNS); pattern += 1) {
                        for (usize replacement = 0; replacement < ARRAY_COUNT(REPLACEMENTS); replacement += 1) {
                            CHECK(test_replace_case_check(source, size, target, spare, PATTERNS[pattern],
                                                          REPLACEMENTS[replacement], &successes));
                            cases += 1;
                        }
                    }
                }
            }
        }
    }
    CHECK(successes > (cases / 2));
    CHECK(successes < cases);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Collections
 * ------------------------------------------------------------------------------------------ */

#define TEST_LIST_COUNT 4
#define TEST_LIST_GUARD 0x5A
#define TEST_LIST_AREA_SIZE 64

COLLECTION_TYPEDEF(i32, test_number);

/* A destination that starts at an address that a `string` permits. */
typedef union test_list_block {
    string strings[TEST_LIST_COUNT + 2];
    const char* texts[(TEST_LIST_COUNT + 2) * 2];
    char bytes[(TEST_LIST_COUNT + 2) * sizeof(string)];
} test_list_block;

static bool32 test_list_block_is_guard(const test_list_block* block, usize start) {
    for (usize index = start; index < sizeof(block->bytes); index += 1) {
        if ((u8)block->bytes[index] != TEST_LIST_GUARD) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_list_failure_is(string_list result, error_code code) {
    return (result.data == NULL) && (result.size == 0) && (error_code_get() == code);
}

static bool32 test_collection_check(void) {
    string strings[3] = {STRING_INITIALIZER("a"), STRING_INITIALIZER("b"), STRING_INITIALIZER("c")};
    i32 numbers[4] = {1, 2, 3, 4};
    string_array array = string_array_make(strings, ARRAY_COUNT(strings));
    string_list list = string_list_from_array(array);
    string_list words = string_list_make(TEST_WORDS, ARRAY_COUNT(TEST_WORDS));
    test_number_array number_array = test_number_array_make(numbers, ARRAY_COUNT(numbers));
    test_number_list number_list = test_number_list_from_array(number_array);

    CHECK((array.data == strings) && (array.size == 3));
    CHECK((list.data == strings) && (list.size == 3));
    CHECK((words.data == TEST_WORDS) && (words.size == ARRAY_COUNT(TEST_WORDS)));
    CHECK(test_string_is(words.data[0], "alpha"));

    /* A change through the array shows in the list. */
    array.data[1] = STRING_LITERAL("changed");
    CHECK(test_string_is(list.data[0], "a") && test_string_is(list.data[1], "changed"));

    /* The macro makes the same types and functions for a different item type. */
    number_array.data[2] = 30;
    CHECK((number_list.data == numbers) && (number_list.size == 4));
    CHECK((number_list.data[2] == 30) && (number_list.data[3] == 4));
    CHECK(test_number_list_make(numbers + 1, 2).data[0] == 2);
    return TRUE;
}

static bool32 test_list_from_terminated_check(void) {
    static const char* const TEXTS[TEST_LIST_COUNT] = {"alpha", "", NULL, "gamma delta"};
    test_list_block block;
    usize total = TEST_LIST_COUNT * sizeof(string);
    string_list list;

    memory_fill(block.bytes, TEST_LIST_GUARD, sizeof(block.bytes));
    error_code_set(ERROR_CODE_RANGE_INVALID);
    CHECK(string_list_from_terminated_size(TEXTS, TEST_LIST_COUNT) == total);
    CHECK(string_list_from_terminated_size(NULL, 0) == 0);

    /* The destination has exactly the size that the size function gives. */
    list = string_list_from_terminated(memory_make_span(block.bytes, total), TEXTS, TEST_LIST_COUNT);
    CHECK((list.data == block.strings) && (list.size == TEST_LIST_COUNT));
    CHECK((list.data[0].data == TEXTS[0]) && (list.data[0].size == 5));
    CHECK((list.data[1].data == TEXTS[1]) && (list.data[1].size == 0));
    CHECK((list.data[2].data == NULL) && (list.data[2].size == 0));
    CHECK((list.data[3].data == TEXTS[3]) && test_string_is(list.data[3], "gamma delta"));
    CHECK(test_list_block_is_guard(&block, total));

    /* A list that has no strings has the data of the destination. */
    list = string_list_from_terminated(memory_make_span(block.bytes, 0), NULL, 0);
    CHECK((list.data == block.strings) && (list.size == 0));
    list = string_list_from_terminated(memory_make_span(block.bytes, 0), TEXTS, 0);
    CHECK((list.data == block.strings) && (list.size == 0));

    /* A function that succeeds does not change the error code. */
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_list_failure_check(void) {
    static const char* const TEXTS[2] = {"a", "b"};
    test_list_block block;
    usize total = 2 * sizeof(string);
    usize limit = STRING_SIZE_INVALID / sizeof(string);

    memory_fill(block.bytes, TEST_LIST_GUARD, sizeof(block.bytes));

    error_code_set(ERROR_CODE_NONE);
    CHECK(string_list_from_terminated_size(NULL, 1) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_list_failure_is(string_list_from_terminated(SPAN_FROM_ARRAY(block.bytes), NULL, 1),
                               ERROR_CODE_ARGUMENT_INVALID));

    /* The size function does not read the C strings. */
    CHECK(string_list_from_terminated_size(TEXTS, limit - 1) == ((limit - 1) * sizeof(string)));
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_list_from_terminated_size(TEXTS, limit) == STRING_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_list_failure_is(string_list_from_terminated(SPAN_FROM_ARRAY(block.bytes), TEXTS, USIZE_MAX),
                               ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(test_list_failure_is(string_list_from_terminated(memory_make_span(NULL, total), TEXTS, 2),
                               ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_list_failure_is(string_list_from_terminated(memory_make_span(block.bytes, total - 1), TEXTS, 2),
                               ERROR_CODE_SPAN_TOO_SMALL));
    for (usize offset = 1; offset < COMPILER_ALIGN_OF(string); offset += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_list_failure_is(string_list_from_terminated(memory_make_span(block.bytes + offset, total), TEXTS, 2),
                                   ERROR_CODE_SPAN_MISALIGNED));
    }
    CHECK(test_list_block_is_guard(&block, 0));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_list_overlap_check(void) {
    test_list_block block;
    test_list_block saved;
    const char* outside[2] = {"a", NULL};
    usize total = 2 * sizeof(string);
    usize pointers_in_result = total / sizeof(const char*);
    string_list list;

    /* The array of C strings has bytes where the function writes. */
    for (usize start = 0; start < pointers_in_result; start += 1) {
        memory_fill(block.bytes, TEST_LIST_GUARD, sizeof(block.bytes));
        block.texts[start] = "a";
        block.texts[start + 1] = "b";
        saved = block;
        error_code_set(ERROR_CODE_NONE);
        list = string_list_from_terminated(memory_make_span(block.bytes, total), block.texts + start, 2);
        CHECK(test_list_failure_is(list, ERROR_CODE_SPAN_OVERLAP));
        CHECK(memory_match(block.bytes, saved.bytes, sizeof(block.bytes)));
    }
    block.texts[pointers_in_result] = "a";
    block.texts[pointers_in_result + 1] = "b";
    list = string_list_from_terminated(SPAN_FROM_ARRAY(block.bytes), block.texts + pointers_in_result, 2);
    CHECK((list.size == 2) && test_string_is(list.data[1], "b"));

    /* A C string has bytes where the function writes. The zero byte is a byte of the string. */
    for (usize start = 0; start < (sizeof(block.bytes) - 2); start += 1) {
        usize first = sizeof(string);
        bool32 overlap = ((start + 3) > first) && (start < (first + total));

        memory_fill(block.bytes, TEST_LIST_GUARD, sizeof(block.bytes));
        block.bytes[start] = 'h';
        block.bytes[start + 1] = 'i';
        block.bytes[start + 2] = '\0';
        saved = block;
        outside[1] = block.bytes + start;
        error_code_set(ERROR_CODE_NONE);
        list = string_list_from_terminated(memory_make_span(block.bytes + first, total), outside, 2);
        if (overlap) {
            CHECK(test_list_failure_is(list, ERROR_CODE_SPAN_OVERLAP));
            CHECK(memory_match(block.bytes, saved.bytes, sizeof(block.bytes)));
        } else {
            CHECK((list.data == (block.strings + 1)) && (list.size == 2));
            CHECK((list.data[1].data == (block.bytes + start)) && test_string_is(list.data[1], "hi"));
        }
    }
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_list_random_check(void) {
    char area[TEST_LIST_AREA_SIZE];
    const char* texts[TEST_LIST_COUNT + 2];
    test_list_block block;
    u32 state = 0x51ED270Bu;

    for (usize round = 0; round < 4000; round += 1) {
        usize count = test_random_next(&state) % (ARRAY_COUNT(texts) + 1);
        string_list list;

        /* The area has letters and zero bytes, and its last byte is always zero. */
        for (usize index = 0; index < TEST_LIST_AREA_SIZE; index += 1) {
            u32 value = test_random_next(&state);

            area[index] = ((value % 5) == 0) ? '\0' : (char)('a' + (char)(value % 26));
        }
        area[TEST_LIST_AREA_SIZE - 1] = '\0';
        for (usize index = 0; index < count; index += 1) {
            usize start = test_random_next(&state) % (TEST_LIST_AREA_SIZE + 1);

            texts[index] = (start == TEST_LIST_AREA_SIZE) ? NULL : (area + start);
        }

        list = string_list_from_terminated(SPAN_FROM_ARRAY(block.bytes), texts, count);
        CHECK((list.data == block.strings) && (list.size == count));
        for (usize index = 0; index < count; index += 1) {
            usize size = 0;

            while ((texts[index] != NULL) && (texts[index][size] != '\0')) {
                size += 1;
            }
            CHECK((list.data[index].data == texts[index]) && (list.data[index].size == size));
        }
    }
    return TRUE;
}

/* Writes a number, and compares the text and its size with the expected text. */
static bool32 test_number_is(string actual, usize size, const char* expected) {
    string text = string_from_terminated(expected);

    return (actual.data != NULL) && string_match(actual, text) && (size == text.size);
}

/* Numbers as text: zero, the limits of each type, and the sizes. */
static bool32 test_numbers_check(void) {
    static const u64 UNSIGNED_VALUES[] = {0u, 7u, 10u, 99u, 100u, 4294967295u, 4294967296u, U64_MAX};
    static const char* const UNSIGNED_TEXTS[] = {
        "0", "7", "10", "99", "100", "4294967295", "4294967296", "18446744073709551615",
    };
    static const i64 SIGNED_VALUES[] = {0, -1, 1, -10, I32_MIN, I64_MAX, I64_MIN};
    static const char* const SIGNED_TEXTS[] = {
        "0", "-1", "1", "-10", "-2147483648", "9223372036854775807", "-9223372036854775808",
    };
    char digits[STRING_NUMBER_SIZE_MAX + 4];

    for (usize index = 0; index < ARRAY_COUNT(UNSIGNED_VALUES); index += 1) {
        u64 value = UNSIGNED_VALUES[index];

        CHECK(test_number_is(string_from_u64(SPAN_FROM_ARRAY(digits), value, 10), string_from_u64_size(value, 10),
                             UNSIGNED_TEXTS[index]));
    }
    for (usize index = 0; index < ARRAY_COUNT(SIGNED_VALUES); index += 1) {
        i64 value = SIGNED_VALUES[index];

        CHECK(test_number_is(string_from_i64(SPAN_FROM_ARRAY(digits), value, 10), string_from_i64_size(value, 10),
                             SIGNED_TEXTS[index]));
    }
    CHECK(string_from_u64_size(U64_MAX, 2) == (STRING_NUMBER_SIZE_MAX - 1));
    CHECK(string_from_i64_size(I64_MIN, 2) == STRING_NUMBER_SIZE_MAX);

    /* The result starts at the first byte of the destination, and a destination of the exact size is sufficient. */
    CHECK(string_from_u64(memory_make_span(digits, 3), 123, 10).data == digits);

    /* A destination that is too small stays the same. */
    memory_fill(digits, 'x', sizeof(digits));
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_from_u64(memory_make_span(digits, 2), 123, 10).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    CHECK(string_from_i64(memory_make_span(digits, 2), -12, 10).data == NULL);
    CHECK((digits[0] == 'x') && (digits[1] == 'x'));
    error_code_set(ERROR_CODE_NONE);
    CHECK(string_from_i64(memory_make_span(NULL, 8), 5, 10).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

typedef struct test_number_text {
    const char* text;
    u64 magnitude;
    u32 base;
    bool32 negative;
} test_number_text;

/* Texts in the form that the functions write. A negative number has a magnitude that an i64 can hold. */
static const test_number_text NUMBER_TEXTS[] = {
    {"0", 0, 2, FALSE},
    {"0", 0, 36, FALSE},
    {"1", 1, 2, FALSE},
    {"10", 2, 2, FALSE},
    {"-10", 3, 3, TRUE},
    {"-777", 511, 8, TRUE},
    {"9", 9, 11, FALSE},
    {"a", 10, 11, FALSE},
    {"-ff", 255, 16, TRUE},
    {"deadbeef", 0xDEADBEEFu, 16, FALSE},
    {"zz", 1295, 36, FALSE},
    {"-shmo", 1329216, 36, TRUE},
    {"ffffffffffffffff", U64_MAX, 16, FALSE},
    {"1777777777777777777777", U64_MAX, 8, FALSE},
    {"3w5e11264sgsf", U64_MAX, 36, FALSE},
    {"-8000000000000000", (u64)1 << 63, 16, TRUE},
    {"7fffffffffffffff", I64_MAX, 16, FALSE},
    {"-1y2p0ij32e8e8", (u64)1 << 63, 36, TRUE},
    {"1111111111111111111111111111111111111111111111111111111111111111", U64_MAX, 2, FALSE},
    {"-1000000000000000000000000000000000000000000000000000000000000000", (u64)1 << 63, 2, TRUE},
};

static i64 test_number_negate(u64 magnitude) { return (magnitude == 0) ? 0 : (-(i64)(magnitude - 1u) - 1); }

/* The texts of the table in both directions. A reader accepts the uppercase letters also. */
static bool32 test_number_bases_check(void) {
    char digits[STRING_NUMBER_SIZE_MAX];
    char upper[STRING_NUMBER_SIZE_MAX];

    for (usize index = 0; index < ARRAY_COUNT(NUMBER_TEXTS); index += 1) {
        const test_number_text* number = &NUMBER_TEXTS[index];
        string text = string_from_terminated(number->text);
        string uppercase = string_to_upper(SPAN_FROM_ARRAY(upper), text);
        i64 negative = test_number_negate(number->magnitude);
        u64 unsigned_value = 77;
        i64 signed_value = 77;

        if (number->negative) {
            CHECK(test_number_is(string_from_i64(SPAN_FROM_ARRAY(digits), negative, number->base),
                                 string_from_i64_size(negative, number->base), number->text));
            CHECK(string_to_i64(text, number->base, &signed_value) && (signed_value == negative));
            CHECK(string_to_i64(uppercase, number->base, &signed_value) && (signed_value == negative));
            error_code_set(ERROR_CODE_NONE);
            CHECK(!string_to_u64(text, number->base, &unsigned_value) && (unsigned_value == 77));
            CHECK(error_code_get() == ERROR_CODE_NUMBER_INVALID);
            continue;
        }
        CHECK(test_number_is(string_from_u64(SPAN_FROM_ARRAY(digits), number->magnitude, number->base),
                             string_from_u64_size(number->magnitude, number->base), number->text));
        CHECK(string_to_u64(text, number->base, &unsigned_value) && (unsigned_value == number->magnitude));
        CHECK(string_to_u64(uppercase, number->base, &unsigned_value) && (unsigned_value == number->magnitude));
        error_code_set(ERROR_CODE_NONE);
        if (number->magnitude > (u64)I64_MAX) {
            CHECK(!string_to_i64(text, number->base, &signed_value) && (signed_value == 77));
            CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
        } else {
            CHECK(string_to_i64(text, number->base, &signed_value) && (signed_value == (i64)number->magnitude));
            CHECK(error_code_get() == ERROR_CODE_NONE);
        }
    }
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* Adds one to the digits of a text. The text gets one more digit when each digit is the last digit of the base. */
static usize test_digits_increment(char* digits, usize size, u32 base) {
    static const char DIGITS[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    usize index = size;

    while (index > 0) {
        index -= 1;
        if (digits[index] != DIGITS[base - 1u]) {
            digits[index] = (digits[index] == '9') ? 'a' : (char)(digits[index] + 1);
            return size;
        }
        digits[index] = '0';
    }
    memory_move(digits + 1, digits, size);
    digits[0] = '1';
    return size + 1;
}

/* For each base: the largest value of each type is correct, and the next number is too large for the type. */
static bool32 test_number_limits_check(void) {
    char digits[STRING_NUMBER_SIZE_MAX + 2];

    for (u32 base = STRING_BASE_MIN; base <= STRING_BASE_MAX; base += 1) {
        span digits_span = memory_make_span(digits + 1, STRING_NUMBER_SIZE_MAX);
        u64 unsigned_value = 5;
        i64 signed_value = 5;
        usize size;

        digits[0] = '-';
        size = string_from_u64(digits_span, U64_MAX, base).size;
        CHECK(string_to_u64(string_make(digits + 1, size), base, &unsigned_value) && (unsigned_value == U64_MAX));
        size = test_digits_increment(digits + 1, size, base);
        error_code_set(ERROR_CODE_NONE);
        CHECK(!string_to_u64(string_make(digits + 1, size), base, &unsigned_value) && (unsigned_value == U64_MAX));
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
        error_code_set(ERROR_CODE_NONE);
        CHECK(!string_to_i64(string_make(digits, size + 1), base, &signed_value) && (signed_value == 5));
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);

        /* I64_MAX, then its next number: only the negative text is correct. Then neither is correct. */
        size = string_from_i64(digits_span, I64_MAX, base).size;
        CHECK(string_to_i64(string_make(digits + 1, size), base, &signed_value) && (signed_value == I64_MAX));
        CHECK(string_to_i64(string_make(digits, size + 1), base, &signed_value) && (signed_value == -I64_MAX));
        size = test_digits_increment(digits + 1, size, base);
        error_code_set(ERROR_CODE_NONE);
        CHECK(!string_to_i64(string_make(digits + 1, size), base, &signed_value) && (signed_value == -I64_MAX));
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
        CHECK(string_to_i64(string_make(digits, size + 1), base, &signed_value) && (signed_value == I64_MIN));
        size = test_digits_increment(digits + 1, size, base);
        error_code_set(ERROR_CODE_NONE);
        CHECK(!string_to_i64(string_make(digits, size + 1), base, &signed_value) && (signed_value == I64_MIN));
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }

    /* The numbers from zero in each base follow each other, and each text gives its number again. */
    for (u32 base = STRING_BASE_MIN; base <= STRING_BASE_MAX; base += 1) {
        char written[STRING_NUMBER_SIZE_MAX];
        usize size = 1;

        digits[0] = '0';
        for (u64 value = 0; value < 5000; value += 1) {
            string text = string_from_u64(SPAN_FROM_ARRAY(written), value, base);
            u64 read = U64_MAX;

            CHECK(string_match(text, string_make(digits, size)) && (string_from_u64_size(value, base) == size));
            CHECK(string_to_u64(text, base, &read) && (read == value));
            size = test_digits_increment(digits, size, base);
        }
    }
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

typedef struct test_number_defect {
    const char* text;
    u32 base;
    error_code signed_code;
    error_code unsigned_code;
} test_number_defect;

/* Texts that are not numbers, and bases that are not correct. */
static bool32 test_number_failures_check(void) {
    static const test_number_defect DEFECTS[] = {
        {"", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"-", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"--4", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"+4", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {" 4", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"4 ", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"4_0", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"4-", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"4.0", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"0x1f", 16, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"2", 2, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"18", 8, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"1a", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"G", 16, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"z", 35, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"@", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"[", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"`", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"{", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"/", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {":", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"\xC3\xA9", 36, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"99999999999999999999999x", 10, ERROR_CODE_NUMBER_INVALID, ERROR_CODE_NUMBER_INVALID},
        {"99999999999999999999999", 10, ERROR_CODE_NUMBER_OUT_OF_RANGE, ERROR_CODE_NUMBER_OUT_OF_RANGE},
        {"-99999999999999999999999", 10, ERROR_CODE_NUMBER_OUT_OF_RANGE, ERROR_CODE_NUMBER_INVALID},
        {"4", 0, ERROR_CODE_ARGUMENT_INVALID, ERROR_CODE_ARGUMENT_INVALID},
        {"0", 1, ERROR_CODE_ARGUMENT_INVALID, ERROR_CODE_ARGUMENT_INVALID},
        {"4", 37, ERROR_CODE_ARGUMENT_INVALID, ERROR_CODE_ARGUMENT_INVALID},
    };
    static const u32 BASES[] = {0, 1, 37, U32_MAX};
    arena memory;
    char digits[STRING_NUMBER_SIZE_MAX];
    u64 unsigned_value = 6;
    i64 signed_value = 6;

    for (usize index = 0; index < ARRAY_COUNT(DEFECTS); index += 1) {
        const test_number_defect* defect = &DEFECTS[index];
        string text = string_from_terminated(defect->text);

        error_code_set(ERROR_CODE_NONE);
        CHECK(!string_to_u64(text, defect->base, &unsigned_value) && (unsigned_value == 6));
        CHECK(error_code_get() == defect->unsigned_code);
        error_code_set(ERROR_CODE_NONE);
        CHECK(!string_to_i64(text, defect->base, &signed_value) && (signed_value == 6));
        CHECK(error_code_get() == defect->signed_code);
    }
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_u64(STRING_LITERAL("4"), 10, NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_i64(STRING_LITERAL("4"), 10, NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_u64(string_make(NULL, 2), 10, &unsigned_value) &&
          (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_i64(string_make(NULL, 2), 10, &signed_value) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));

    /* Leading zeros and a negative zero are correct, and a success does not change the error code. */
    error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
    CHECK(string_to_u64(STRING_LITERAL("0000000000000000000000000042"), 10, &unsigned_value) && (unsigned_value == 42));
    CHECK(string_to_i64(STRING_LITERAL("-0"), 10, &signed_value) && (signed_value == 0));
    CHECK(string_to_i64(STRING_LITERAL("-007"), 8, &signed_value) && (signed_value == -7));
    CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);

    memory_fill(digits, 'x', sizeof(digits));
    for (usize index = 0; index < ARRAY_COUNT(BASES); index += 1) {
        memory = test_arena_make(0, 100, FALSE);
        error_code_set(ERROR_CODE_NONE);
        CHECK(string_from_u64_size(12, BASES[index]) == STRING_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        error_code_set(ERROR_CODE_NONE);
        CHECK(string_from_i64_size(-12, BASES[index]) == STRING_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_failure_is(string_from_u64(SPAN_FROM_ARRAY(digits), 12, BASES[index]), ERROR_CODE_ARGUMENT_INVALID));
        error_code_set(ERROR_CODE_NONE);
        CHECK(
            test_failure_is(string_from_i64(SPAN_FROM_ARRAY(digits), -12, BASES[index]), ERROR_CODE_ARGUMENT_INVALID));
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_failure_is(string_from_u64_in_arena(&memory, 12, BASES[index]), ERROR_CODE_ARGUMENT_INVALID));
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_failure_is(string_from_i64_in_arena(&memory, -12, BASES[index]), ERROR_CODE_ARGUMENT_INVALID));
        CHECK(memory.used == 0);
    }
    for (usize index = 0; index < sizeof(digits); index += 1) {
        CHECK(digits[index] == 'x');
    }
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

typedef struct test_float_number {
    const char* text;
    /** The bits of the `f64` and of the `f32` for the text. */
    u64 wide_bits;
    u32 narrow_bits;
    /** The shortest texts of the two values. */
    const char* wide_text;
    const char* narrow_text;
} test_float_number;

static const test_float_number FLOAT_NUMBERS[] = {
    {"0.1", 0x3FB999999999999Au, 0x3DCCCCCDu, "0.1", "0.1"},
    {"-2.5e-8", 0xBE5AD7F29ABCAF48u, 0xB2D6BF95u, "-2.5e-8", "-2.5e-8"},
    {"16777217", 0x4170000010000000u, 0x4B800000u, "16777217.0", "16777216.0"},
    {"0x1.8p1", 0x4008000000000000u, 0x40400000u, "3.0", "3.0"},
    {"0.3333333333333333", 0x3FD5555555555555u, 0x3EAAAAABu, "0.3333333333333333", "0.33333334"},
    {"1e-46", 0x366244CE242C5561u, 0x00000000u, "1e-46", "0.0"},
    {"-0", 0x8000000000000000u, 0x80000000u, "-0.0", "-0.0"},
    {"-inf", 0xFFF0000000000000u, 0xFF800000u, "-inf", "-inf"},
};

typedef struct test_float_call {
    f64 wide;
    f32 narrow;
    bool32 is_wide;
    const char* text;
} test_float_call;

static bool32 test_arena_float_call(arena* memory, const void* input, span* result) {
    const test_float_call* call = (const test_float_call*)input;
    string text =
        call->is_wide ? string_from_f64_in_arena(memory, call->wide) : string_from_f32_in_arena(memory, call->narrow);

    *result = memory_make_span((void*)text.data, text.size);
    return (text.data == NULL) || test_string_is(text, call->text);
}

/* The values of the two types in both directions. The bits show the exact value, also for a negative zero. */
static bool32 test_floats_check(void) {
    char digits[STRING_FLOAT_SIZE_MAX];
    f64 wide = 0.75;
    f32 narrow = 0.75f;

    for (usize index = 0; index < ARRAY_COUNT(FLOAT_NUMBERS); index += 1) {
        const test_float_number* number = &FLOAT_NUMBERS[index];
        string text = string_from_terminated(number->text);
        test_float_call call;
        u64 wide_bits;
        u32 narrow_bits;

        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK(string_to_f64(text, &call.wide) && string_to_f32(text, &call.narrow));
        CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);
        memory_copy(&wide_bits, &call.wide, sizeof(wide_bits));
        memory_copy(&narrow_bits, &call.narrow, sizeof(narrow_bits));
        CHECK((wide_bits == number->wide_bits) && (narrow_bits == number->narrow_bits));

        CHECK(test_number_is(string_from_f64(SPAN_FROM_ARRAY(digits), call.wide), string_from_f64_size(call.wide),
                             number->wide_text));
        CHECK(test_number_is(string_from_f32(SPAN_FROM_ARRAY(digits), call.narrow), string_from_f32_size(call.narrow),
                             number->narrow_text));
        call.is_wide = TRUE;
        call.text = number->wide_text;
        CHECK(test_arena_check(test_arena_float_call, &call, string_from_f64_size(call.wide), 1));
        call.is_wide = FALSE;
        call.text = number->narrow_text;
        CHECK(test_arena_check(test_arena_float_call, &call, string_from_f32_size(call.narrow), 1));
    }

    /* The largest f32 is not the largest f64. A failure does not change the result. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f32(STRING_LITERAL("-1e39"), &narrow) && (error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE));
    CHECK(string_to_f64(STRING_LITERAL("-1e39"), &wide) && (wide < -9e38));
    wide = 0.75;
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f64(STRING_LITERAL("1e309"), &wide) && (error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f64(STRING_LITERAL("1.5 "), &wide) && (error_code_get() == ERROR_CODE_NUMBER_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f32(STRING_LITERAL(""), &narrow) && (error_code_get() == ERROR_CODE_NUMBER_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f32(string_make(NULL, 1), &narrow) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    CHECK((wide > 0.7) && (wide < 0.8) && (narrow > 0.7f) && (narrow < 0.8f));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f64(STRING_LITERAL("1.5"), NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_to_f32(STRING_LITERAL("1.5"), NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(string_from_f64(memory_make_span(digits, 2), 0.1), ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(string_from_f32(memory_make_span(NULL, 9), 0.1f), ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Steps through a text
 * ------------------------------------------------------------------------------------------ */

/* The largest size of a text whose parts and lines the tests examine for each text of a few letters. */
#define TEST_STEP_TEXT_SIZE 7

/* Makes the text with a number: each digit of the number in the base of the letters is one letter. */
static string test_step_text(char* bytes, usize size, u32 number, const char* letters, u32 letter_count) {
    for (usize index = 0; index < size; index += 1) {
        bytes[index] = letters[number % letter_count];
        number /= letter_count;
    }
    return string_make(bytes, size);
}

/* Compares the parts of a text with an examination of each position. */
static bool32 test_parts_are_correct(string text, string separator) {
    string_parts parts = string_parts_start(text, separator);
    string part = STRING_INITIALIZER("before");
    usize start = 0;
    usize position = 0;

    while ((separator.size > 0) && ((position + separator.size) <= text.size)) {
        if (!memory_match(text.data + position, separator.data, separator.size)) {
            position += 1;
            continue;
        }
        CHECK(string_parts_next(&parts, &part));
        CHECK((part.data == (text.data + start)) && (part.size == (position - start)));
        position += separator.size;
        start = position;
    }
    CHECK(string_parts_next(&parts, &part));
    CHECK((part.data == (text.data + start)) && (part.size == (text.size - start)));
    part = STRING_LITERAL("after");
    CHECK(!string_parts_next(&parts, &part) && test_string_is(part, "after"));
    CHECK(!string_parts_next(&parts, &part) && test_string_is(part, "after"));
    return TRUE;
}

static bool32 test_parts_check(void) {
    static const string SEPARATORS[] = {
        STRING_INITIALIZER(","),  STRING_INITIALIZER(",,"), STRING_INITIALIZER("a,"),
        STRING_INITIALIZER(",a"), STRING_INITIALIZER(""),   STRING_INITIALIZER("a,a"),
    };
    char bytes[TEST_STEP_TEXT_SIZE + 3];
    string part = STRING_INITIALIZER("before");
    string_parts parts = string_parts_start(string_make(NULL, 0), STRING_LITERAL(","));

    for (usize size = 0; size <= ARRAY_COUNT(bytes); size += 1) {
        for (u32 number = 0; number < (1u << size); number += 1) {
            string text = test_step_text(bytes, size, number, "a,", 2);

            for (usize index = 0; index < ARRAY_COUNT(SEPARATORS); index += 1) {
                CHECK(test_parts_are_correct(text, SEPARATORS[index]));
            }
        }
    }
    CHECK(string_parts_next(&parts, &part) && (part.size == 0));
    CHECK(!string_parts_next(&parts, &part));
    return TRUE;
}

static bool32 test_lines_check(void) {
    char bytes[TEST_STEP_TEXT_SIZE];
    string line = STRING_INITIALIZER("before");
    string_lines lines = string_lines_start(string_make(NULL, 0));
    u32 count = 1;

    CHECK(!string_lines_next(&lines, &line) && test_string_is(line, "before"));
    for (usize size = 0; size <= TEST_STEP_TEXT_SIZE; size += 1) {
        for (u32 number = 0; number < count; number += 1) {
            string text = test_step_text(bytes, size, number, "a\r\n", 3);
            usize start = 0;

            lines = string_lines_start(text);
            for (usize position = 0; position < size; position += 1) {
                usize end = position;

                if (bytes[position] != '\n') {
                    continue;
                }
                if ((end > start) && (bytes[end - 1] == '\r')) {
                    end -= 1;
                }
                CHECK(string_lines_next(&lines, &line));
                CHECK((line.data == (bytes + start)) && (line.size == (end - start)));
                start = position + 1;
            }
            if (start < size) {
                CHECK(string_lines_next(&lines, &line));
                CHECK((line.data == (bytes + start)) && (line.size == (size - start)));
            }
            line = STRING_LITERAL("after");
            CHECK(!string_lines_next(&lines, &line) && !string_lines_next(&lines, &line));
            CHECK(test_string_is(line, "after"));
        }
        count *= 3;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Results in an arena
 * ------------------------------------------------------------------------------------------ */

typedef enum test_arena_operation {
    TEST_ARENA_COPY,
    TEST_ARENA_UPPER,
    TEST_ARENA_LOWER,
    TEST_ARENA_TERMINATED,
    TEST_ARENA_CONCATENATE,
    TEST_ARENA_JOIN,
    TEST_ARENA_REPEAT,
    TEST_ARENA_REPLACE,
    TEST_ARENA_OPERATION_COUNT
} test_arena_operation;

/* The arguments of one call. Each operation uses the texts from the first, and `count`. */
typedef struct test_arena_input {
    test_arena_operation operation;
    string texts[3];
    usize count;
} test_arena_input;

/* The number of texts that each operation uses. `join` uses two parts and a separator. */
static const usize TEST_ARENA_TEXTS[TEST_ARENA_OPERATION_COUNT] = {1, 1, 1, 1, 2, 3, 1, 3};

static const string TEST_ARENA_WORDS[] = {
    STRING_INITIALIZER(""),   STRING_INITIALIZER("a"),       STRING_INITIALIZER("aa"),
    STRING_INITIALIZER("aB"), STRING_INITIALIZER("xaAaaZz"), STRING_INITIALIZER("\xC3\xA9z\0b"),
};

static usize test_arena_size(const test_arena_input* input) {
    const string* texts = input->texts;

    switch (input->operation) {
        case TEST_ARENA_COPY:
            return string_copy_size(texts[0]);
        case TEST_ARENA_UPPER:
            return string_to_upper_size(texts[0]);
        case TEST_ARENA_LOWER:
            return string_to_lower_size(texts[0]);
        case TEST_ARENA_TERMINATED:
            return string_to_terminated_size(texts[0]);
        case TEST_ARENA_CONCATENATE:
            return string_concatenate_size(texts[0], texts[1]);
        case TEST_ARENA_JOIN:
            return string_join_size(texts, 2, texts[2]);
        case TEST_ARENA_REPEAT:
            return string_repeat_size(texts[0], input->count);
        default:
            return string_replace_size(texts[0], texts[1], texts[2]);
    }
}

/* Calls the function that has a destination. A C string gives its bytes with the terminator. */
static string test_arena_expect(span destination, const test_arena_input* input) {
    const string* texts = input->texts;

    switch (input->operation) {
        case TEST_ARENA_COPY:
            return string_copy(destination, texts[0]);
        case TEST_ARENA_UPPER:
            return string_to_upper(destination, texts[0]);
        case TEST_ARENA_LOWER:
            return string_to_lower(destination, texts[0]);
        case TEST_ARENA_TERMINATED:
            return string_make(string_to_terminated(destination, texts[0]), texts[0].size + 1);
        case TEST_ARENA_CONCATENATE:
            return string_concatenate(destination, texts[0], texts[1]);
        case TEST_ARENA_JOIN:
            return string_join(destination, texts, 2, texts[2]);
        case TEST_ARENA_REPEAT:
            return string_repeat(destination, texts[0], input->count);
        default:
            return string_replace(destination, texts[0], texts[1], texts[2]);
    }
}

static string test_arena_call(arena* memory, const test_arena_input* input) {
    const string* texts = input->texts;
    const char* terminated;

    switch (input->operation) {
        case TEST_ARENA_COPY:
            return string_copy_in_arena(memory, texts[0]);
        case TEST_ARENA_UPPER:
            return string_to_upper_in_arena(memory, texts[0]);
        case TEST_ARENA_LOWER:
            return string_to_lower_in_arena(memory, texts[0]);
        case TEST_ARENA_TERMINATED:
            terminated = string_to_terminated_in_arena(memory, texts[0]);
            return string_make(terminated, (terminated != NULL) ? (texts[0].size + 1) : 0);
        case TEST_ARENA_CONCATENATE:
            return string_concatenate_in_arena(memory, texts[0], texts[1]);
        case TEST_ARENA_JOIN:
            return string_join_in_arena(memory, texts, 2, texts[2]);
        case TEST_ARENA_REPEAT:
            return string_repeat_in_arena(memory, texts[0], input->count);
        default:
            return string_replace_in_arena(memory, texts[0], texts[1], texts[2]);
    }
}

/* Compares the results of the two functions. */
static bool32 test_arena_string(arena* memory, const void* input, span* result) {
    static char expected[TEST_ARENA_RESULT_MAX];
    string text = test_arena_call(memory, (const test_arena_input*)input);

    *result = memory_make_span((void*)text.data, text.size);
    if (text.data == NULL) {
        return text.size == 0;
    }
    return string_match(text, test_arena_expect(SPAN_FROM_ARRAY(expected), (const test_arena_input*)input));
}

/* Each operation with each combination of texts, and with a text that is larger than the usual parts. */
static bool32 test_arena_results_check(void) {
    static char large[4000];
    usize count = ARRAY_COUNT(TEST_ARENA_WORDS);
    test_arena_input input;

    for (usize index = 0; index < sizeof(large); index += 1) {
        large[index] = ((index % 5) == 0) ? 'a' : (char)('B' + (index % 7));
    }
    for (usize operation = 0; operation < TEST_ARENA_OPERATION_COUNT; operation += 1) {
        usize texts = TEST_ARENA_TEXTS[operation];
        usize total = (texts == 1) ? count : ((texts == 2) ? (count * count) : (count * count * count));

        input.operation = (test_arena_operation)operation;
        input.count = 3;
        for (usize index = 0; index < total; index += 1) {
            input.texts[0] = TEST_ARENA_WORDS[index % count];
            input.texts[1] = TEST_ARENA_WORDS[(index / count) % count];
            input.texts[2] = TEST_ARENA_WORDS[(index / count / count) % count];
            if ((operation == TEST_ARENA_REPLACE) && (input.texts[1].size == 0)) {
                continue;
            }
            CHECK(test_arena_check(test_arena_string, &input, test_arena_size(&input), 1));
        }
        input.texts[0] = string_make(large, sizeof(large));
        input.texts[1] = STRING_LITERAL("a");
        input.texts[2] = STRING_LITERAL("--");
        CHECK(test_arena_check(test_arena_string, &input, test_arena_size(&input), 1));
    }

    input.operation = TEST_ARENA_REPEAT;
    input.texts[0] = STRING_LITERAL("aB");
    input.count = 0;
    CHECK(test_arena_check(test_arena_string, &input, 0, 1));

    /* A result can be an input of the next call. */
    {
        arena memory = test_arena_make(5, 200, TRUE);
        string parts[3];

        parts[0] = string_copy_in_arena(&memory, STRING_LITERAL("one"));
        parts[1] = string_to_upper_in_arena(&memory, parts[0]);
        parts[2] = string_join_in_arena(&memory, parts, 2, parts[0]);
        CHECK(test_string_is(parts[2], "oneoneONE"));
        CHECK(test_string_is(string_join_in_arena(&memory, parts, 3, STRING_LITERAL(" ")), "one ONE oneoneONE"));
        CHECK(test_string_is(string_replace_in_arena(&memory, parts[2], parts[0], parts[1]), "ONEONEONE"));
    }
    {
        arena memory = test_arena_make(0, 8, FALSE);

        CHECK(test_string_is(string_join_in_arena(&memory, NULL, 0, STRING_LITERAL("x")), ""));
    }
    return TRUE;
}

/* An incorrect argument has its own code, also with an arena that has no free byte. No failure takes a byte. */
static bool32 test_arena_failures_check(void) {
    static const usize SIZES[] = {0, 100};
    test_arena_input input;

    for (usize index = 0; index < ARRAY_COUNT(SIZES); index += 1) {
        for (usize operation = 0; operation < TEST_ARENA_OPERATION_COUNT; operation += 1) {
            input.operation = (test_arena_operation)operation;
            input.count = 2;
            for (usize text = 0; text < TEST_ARENA_TEXTS[operation]; text += 1) {
                arena memory = test_arena_make(3, 3 + SIZES[index], FALSE);

                input.texts[0] = STRING_LITERAL("abc");
                input.texts[1] = STRING_LITERAL("b");
                input.texts[2] = STRING_LITERAL("cd");
                input.texts[text] = string_make(NULL, 1);
                CHECK(test_arena_failure_is(test_arena_string, &input, &memory, ERROR_CODE_ARGUMENT_INVALID));
            }
        }
        {
            arena memory = test_arena_make(3, 3 + SIZES[index], FALSE);

            input.operation = TEST_ARENA_REPLACE;
            input.texts[0] = STRING_LITERAL("abc");
            input.texts[1] = STRING_LITERAL("");
            input.texts[2] = STRING_LITERAL("x");
            CHECK(test_arena_failure_is(test_arena_string, &input, &memory, ERROR_CODE_ARGUMENT_INVALID));
            input.operation = TEST_ARENA_REPEAT;
            input.count = USIZE_MAX / 2;
            CHECK(test_arena_failure_is(test_arena_string, &input, &memory, ERROR_CODE_SIZE_OVERFLOW));
            CHECK(test_failure_is(string_join_in_arena(&memory, NULL, 1, STRING_LITERAL("")),
                                  ERROR_CODE_ARGUMENT_INVALID));
        }
    }
    return TRUE;
}

/* Puts each text of each operation at each position near an arena. A text must not have a byte in the free bytes. */
static bool32 test_arena_overlap_check(void) {
    static char block[48];
    const usize ARENA_START = 8;
    const usize FREE_START = 12;
    const usize ARENA_END = 40;

    for (usize operation = 0; operation < TEST_ARENA_OPERATION_COUNT; operation += 1) {
        for (usize text = 0; text < TEST_ARENA_TEXTS[operation]; text += 1) {
            for (usize size = 0; size <= 2; size += 1) {
                for (usize position = 0; (position + size) <= sizeof(block); position += 1) {
                    arena memory = arena_make(memory_make_span(block + ARENA_START, ARENA_END - ARENA_START));
                    bool32 overlaps = test_ranges_overlap(position, size, FREE_START, ARENA_END - FREE_START);
                    test_arena_input input;

                    if ((operation == TEST_ARENA_REPLACE) && (text == 1) && (size == 0)) {
                        continue;
                    }
                    memory_fill(block, 'q', sizeof(block));
                    memory.used = FREE_START - ARENA_START;
                    input.operation = (test_arena_operation)operation;
                    input.count = 2;
                    input.texts[0] = STRING_LITERAL("aqqb");
                    input.texts[1] = STRING_LITERAL("q");
                    input.texts[2] = STRING_LITERAL("cd");
                    input.texts[text] = string_make(block + position, size);
                    if (overlaps) {
                        CHECK(test_arena_failure_is(test_arena_string, &input, &memory, ERROR_CODE_SPAN_OVERLAP));
                        for (usize index = 0; index < sizeof(block); index += 1) {
                            CHECK(block[index] == 'q');
                        }
                    } else {
                        span result;

                        CHECK(test_arena_string(&memory, &input, &result));
                        CHECK(result.data == (block + FREE_START));
                    }
                }
            }
        }
    }

    /* The array of the parts must not be in the free bytes also. */
    {
        string parts[4];
        arena memory = arena_make(memory_make_span(parts + 1, 2 * sizeof(string)));

        for (usize index = 0; index < ARRAY_COUNT(parts); index += 1) {
            parts[index] = STRING_LITERAL("ab");
        }
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_failure_is(string_join_in_arena(&memory, parts, 2, STRING_LITERAL("")), ERROR_CODE_SPAN_OVERLAP));
        CHECK(
            test_failure_is(string_join_in_arena(&memory, parts + 2, 2, STRING_LITERAL("")), ERROR_CODE_SPAN_OVERLAP));
        CHECK(memory.used == 0);
        CHECK(test_string_is(string_join_in_arena(&memory, parts, 1, STRING_LITERAL("")), "ab"));
        CHECK(test_string_is(string_join_in_arena(&memory, parts + 3, 1, STRING_LITERAL("")), "ab"));
    }
    return TRUE;
}

typedef struct test_arena_number {
    bool32 is_signed;
    u32 base;
    u64 bits;
} test_arena_number;

static bool32 test_arena_number_call(arena* memory, const void* input, span* result) {
    const test_arena_number* number = (const test_arena_number*)input;
    char digits[STRING_NUMBER_SIZE_MAX];
    string text = number->is_signed ? string_from_i64_in_arena(memory, -(i64)(~number->bits) - 1, number->base)
                                    : string_from_u64_in_arena(memory, number->bits, number->base);

    *result = memory_make_span((void*)text.data, text.size);
    return (text.data == NULL) ||
           string_match(text, number->is_signed
                                  ? string_from_i64(SPAN_FROM_ARRAY(digits), -(i64)(~number->bits) - 1, number->base)
                                  : string_from_u64(SPAN_FROM_ARRAY(digits), number->bits, number->base));
}

static bool32 test_arena_numbers_check(void) {
    static const u64 VALUES[] = {0, 7, 10, 4000000000u, (u64)1 << 63, ~(u64)0, ~(u64)0 - 99};
    static const u32 BASES[] = {16, 10, 2, 36, 7};

    for (usize index = 0; index < ARRAY_COUNT(VALUES); index += 1) {
        test_arena_number number;

        number.bits = VALUES[index];
        number.base = BASES[index % ARRAY_COUNT(BASES)];
        number.is_signed = FALSE;
        CHECK(test_arena_check(test_arena_number_call, &number, string_from_u64_size(number.bits, number.base), 1));
        /* The smallest and the largest signed numbers have the same bits as these unsigned numbers. */
        if ((number.bits >> 63) != 0) {
            number.is_signed = TRUE;
            CHECK(test_arena_check(test_arena_number_call, &number,
                                   string_from_i64_size(-(i64)(~number.bits) - 1, number.base), 1));
        }
    }
    return TRUE;
}

typedef struct test_arena_texts {
    const char* const* texts;
    usize count;
} test_arena_texts;

static bool32 test_arena_list_call(arena* memory, const void* input, span* result) {
    const test_arena_texts* list = (const test_arena_texts*)input;
    string_list strings = string_list_from_terminated_in_arena(memory, list->texts, list->count);

    *result = memory_make_span((void*)strings.data, strings.size * sizeof(string));
    if (strings.data == NULL) {
        return strings.size == 0;
    }
    CHECK(strings.size == list->count);
    for (usize index = 0; index < list->count; index += 1) {
        string expected =
            (list->texts[index] != NULL) ? string_from_terminated(list->texts[index]) : string_make("", 0);

        CHECK(string_match(strings.data[index], expected));
        CHECK((list->texts[index] == NULL) || (strings.data[index].data == list->texts[index]));
    }
    return TRUE;
}

static bool32 test_arena_list_check(void) {
    static const char* const TEXTS[] = {"first", "", NULL, "\xC3\xA9"};
    static union {
        const char* pointers[16];
        char bytes[16 * sizeof(char*)];
    } block;
    const char* near[1];
    test_arena_texts input;
    arena memory;
    span result;

    input.texts = TEXTS;
    for (usize count = 0; count <= ARRAY_COUNT(TEXTS); count += 1) {
        input.count = count;
        CHECK(test_arena_check(test_arena_list_call, &input, count * sizeof(string), COMPILER_ALIGN_OF(string)));
    }
    input.texts = NULL;
    input.count = 0;
    CHECK(test_arena_check(test_arena_list_call, &input, 0, COMPILER_ALIGN_OF(string)));

    memory = test_arena_make(0, 64, FALSE);
    input.count = 1;
    CHECK(test_arena_failure_is(test_arena_list_call, &input, &memory, ERROR_CODE_ARGUMENT_INVALID));

    /* A C string must not have a byte in the free bytes of the arena, also not after the bytes of the list. The array
     * of the pointers has the same rule. */
    near[0] = block.bytes + sizeof(block.bytes) - 5;
    input.texts = near;
    memory = arena_make(SPAN_FROM_ARRAY(block.bytes));
    memory_copy(block.bytes + sizeof(block.bytes) - 5, "text", 5);
    CHECK(test_arena_failure_is(test_arena_list_call, &input, &memory, ERROR_CODE_SPAN_OVERLAP));
    memory = arena_make(memory_make_span(block.bytes, sizeof(block.bytes) - 4));
    CHECK(test_arena_failure_is(test_arena_list_call, &input, &memory, ERROR_CODE_SPAN_OVERLAP));
    memory = arena_make(memory_make_span(block.bytes, sizeof(block.bytes) - 5));
    CHECK(test_arena_list_call(&memory, &input, &result) && (result.data == block.bytes));
    block.pointers[ARRAY_COUNT(block.pointers) - 1] = "outside";
    input.texts = block.pointers + ARRAY_COUNT(block.pointers) - 1;
    memory = arena_make(SPAN_FROM_ARRAY(block.bytes));
    CHECK(test_arena_failure_is(test_arena_list_call, &input, &memory, ERROR_CODE_SPAN_OVERLAP));
    memory = arena_make(memory_make_span(block.bytes, sizeof(block.bytes) - sizeof(block.pointers[0])));
    CHECK(test_arena_list_call(&memory, &input, &result) && (result.data == block.bytes));
    return TRUE;
}

static test_function* const TESTS[] = {
    test_make_check,
    test_match_check,
    test_affix_check,
    test_find_check,
    test_find_long_check,
    test_slice_check,
    test_trim_check,
    test_cut_check,
    test_copy_check,
    test_case_check,
    test_terminated_check,
    test_concatenate_check,
    test_join_check,
    test_repeat_check,
    test_replace_check,
    test_size_overflow_check,
    test_error_code_check,
    test_single_overlap_check,
    test_concatenate_overlap_check,
    test_join_overlap_check,
    test_replace_overlap_check,
    test_collection_check,
    test_list_from_terminated_check,
    test_list_failure_check,
    test_list_overlap_check,
    test_numbers_check,
    test_number_bases_check,
    test_number_limits_check,
    test_number_failures_check,
    test_floats_check,
    test_parts_check,
    test_lines_check,
    test_list_random_check,
    test_arena_results_check,
    test_arena_failures_check,
    test_arena_overlap_check,
    test_arena_numbers_check,
    test_arena_list_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
