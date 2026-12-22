/**
 * @file
 * Tests of the command line functions.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * The last tests are fuzzer tests. They make command lines from a sequence of random numbers
 * that is the same in each run. One test compares each result with the result of a reference
 * function in this file. One test makes a command line from random arguments with the usual
 * quotation rules, and then examines that the functions give the same arguments. One test
 * joins random arguments, and examines that the split gives the same arguments.
 *
 * The tests of a correct result also call the function that has the suffix `_in_arena`.
 */

#include "shmo/command_line.h"

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_BLOCK_SIZE 4096
#define TEST_LINE_UNITS 512
#define TEST_ARGUMENT_COUNT 16
#define TEST_ARGUMENT_UNITS 12
#define TEST_GUARD 0x5A
#define TEST_FUZZ_CASES 40000

/* A destination that starts at an address that a `string` permits. */
typedef union test_block {
    string strings[TEST_BLOCK_SIZE / sizeof(string)];
    u16 units[TEST_BLOCK_SIZE / sizeof(u16)];
    char bytes[TEST_BLOCK_SIZE];
} test_block;

/* One expected argument as bytes in UTF-8. */
typedef struct test_expected {
    char bytes[TEST_LINE_UNITS * 3];
    usize size;
} test_expected;

/* ---------------------------------------------------------------------------------------------
 * Common operations
 * ------------------------------------------------------------------------------------------ */

static u32 test_random_next(u32* state) {
    u32 value = *state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

static usize test_units_from_ascii(u16* units, const char* text) {
    usize size = 0;

    while (text[size] != '\0') {
        units[size] = (u16)(u8)text[size];
        size += 1;
    }
    return size;
}

static bool32 test_block_is_guard(const test_block* block, usize start) {
    for (usize index = start; index < TEST_BLOCK_SIZE; index += 1) {
        if ((u8)block->bytes[index] != TEST_GUARD) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_failure_is(string_list result, error_code code) {
    return (result.data == NULL) && (result.size == 0) && (error_code_get() == code);
}

/*
 * Changes UTF-16 into UTF-8 in a different way from command_line.c. It finds the number of
 * bytes first, and then writes the bytes from the last to the first.
 */
static usize test_write_utf8(char* bytes, const u16* units, usize size) {
    static const u8 MARKS[5] = {0x00, 0x00, 0xC0, 0xE0, 0xF0};
    usize written = 0;
    usize index = 0;

    while (index < size) {
        u32 code_point = units[index];
        bool32 high = (code_point & 0xFC00u) == 0xD800u;
        bool32 low = (code_point & 0xFC00u) == 0xDC00u;
        usize count;

        index += 1;
        if (high && (index < size) && ((units[index] & 0xFC00u) == 0xDC00u)) {
            code_point = 0x10000u + ((code_point & 0x3FFu) * 0x400u) + (units[index] & 0x3FFu);
            index += 1;
        } else if (high || low) {
            code_point = 0xFFFDu;
        }

        count = (code_point < 0x80u) ? 1 : ((code_point < 0x800u) ? 2 : ((code_point < 0x10000u) ? 3 : 4));
        for (usize position = count; position > 1; position -= 1) {
            bytes[written + position - 1] = (char)(u8)(0x80u | (code_point % 64u));
            code_point /= 64u;
        }
        bytes[written] = (char)(u8)(MARKS[count] | code_point);
        written += count;
    }
    return written;
}

/* A command line in UTF-16, and the result of the function that has a destination. */
typedef struct test_units {
    const u16* units;
    usize size;
    string_list expected;
} test_units;

static bool32 test_split_call(arena* memory, const void* input, span* result) {
    const test_units* line = (const test_units*)input;
    string_list list = command_line_split_in_arena(memory, line->units, line->size);
    const char* position = (const char*)(list.data + line->expected.size);

    *result = memory_make_span((void*)list.data, 0);
    if (list.data == NULL) {
        return list.size == 0;
    }
    CHECK(list.size == line->expected.size);
    for (usize index = 0; index < list.size; index += 1) {
        CHECK(list.data[index].data == position);
        CHECK(string_match(list.data[index], line->expected.data[index]));
        position += list.data[index].size;
        CHECK(*position == '\0');
        position += 1;
    }
    result->size = (usize)(position - (const char*)list.data);
    return TRUE;
}

/*
 * Divides a command line and compares the results of the three functions with the expected
 * arguments. The destination has exactly the size that the size function gives. A zero byte
 * follows the bytes of each argument.
 */
static bool32 test_split_check(const u16* units, usize size, const test_expected* expected, usize count) {
    static test_block block;
    test_units line;
    usize total = count * sizeof(string);
    usize offset = count * sizeof(string);
    string_list list;

    for (usize index = 0; index < count; index += 1) {
        total += expected[index].size + 1;
    }
    CHECK(command_line_split_count(units, size) == count);
    CHECK(command_line_split_size(units, size) == total);
    CHECK(total <= TEST_BLOCK_SIZE);

    /* A destination that is too small stays the same. */
    memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);
    list = command_line_split(memory_make_span(block.bytes, total - 1), units, size);
    CHECK(test_failure_is(list, ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_block_is_guard(&block, 0));

    error_code_set(ERROR_CODE_NONE);
    list = command_line_split(memory_make_span(block.bytes, total), units, size);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    CHECK((list.data == block.strings) && (list.size == count));
    CHECK(test_block_is_guard(&block, total));
    for (usize index = 0; index < count; index += 1) {
        CHECK(list.data[index].data == (block.bytes + offset));
        CHECK(list.data[index].size == expected[index].size);
        CHECK(string_match(list.data[index], string_make(expected[index].bytes, expected[index].size)));
        CHECK(list.data[index].data[list.data[index].size] == '\0');
        offset += expected[index].size + 1;
    }
    line.units = units;
    line.size = size;
    line.expected = list;
    return test_arena_check(test_split_call, &line, total, COMPILER_ALIGN_OF(string));
}

/* Examines a command line that has only ASCII characters. The last expected argument is NULL. */
static bool32 test_line_is(const char* line, const char* const* arguments) {
    static u16 units[TEST_LINE_UNITS];
    static test_expected expected[TEST_ARGUMENT_COUNT];
    usize size = test_units_from_ascii(units, line);
    usize count = 0;

    while (arguments[count] != NULL) {
        string text = string_from_terminated(arguments[count]);

        CHECK(count < TEST_ARGUMENT_COUNT);
        memory_copy(expected[count].bytes, arguments[count], text.size + 1);
        expected[count].size = text.size;
        count += 1;
    }
    return test_split_check(units, size, expected, count);
}

/* Examines a command line that has one argument after the name `p`. */
static bool32 test_units_give(const u16* units, usize size, const char* bytes, usize bytes_size) {
    static test_expected expected[2];

    expected[0].bytes[0] = 'p';
    expected[0].size = 1;
    memory_copy(expected[1].bytes, bytes, bytes_size);
    expected[1].size = bytes_size;
    return test_split_check(units, size, expected, 2);
}

#define TEST_LINE(Line, ...)                                        \
    do {                                                            \
        static const char* const ARGUMENTS[] = {__VA_ARGS__, NULL}; \
        CHECK(test_line_is((Line), ARGUMENTS));                     \
    } while (0)

#define TEST_UNITS(Bytes, ...)                                                               \
    do {                                                                                     \
        static const u16 UNITS[] = {'p', ' ', __VA_ARGS__};                                  \
        CHECK(test_units_give(UNITS, ARRAY_COUNT(UNITS), ("" Bytes ""), sizeof(Bytes) - 1)); \
    } while (0)

/* ---------------------------------------------------------------------------------------------
 * Tests that have known results
 * ------------------------------------------------------------------------------------------ */

static bool32 test_program_name_check(void) {
    TEST_LINE("", "");
    TEST_LINE("tool", "tool");
    TEST_LINE("tool a", "tool", "a");
    TEST_LINE("\"C:\\Program Files\\tool.exe\" a", "C:\\Program Files\\tool.exe", "a");
    TEST_LINE("C:\\dir\\\"sub dir\"\\tool.exe a", "C:\\dir\\sub dir\\tool.exe", "a");
    TEST_LINE("\"\" a", "", "a");

    /* A backslash before a quotation mark has no special function in the name. */
    TEST_LINE("\"C:\\dir\\\" a", "C:\\dir\\", "a");
    TEST_LINE("\\\"x y\\\" z", "\\x y\\", "z");

    /* White space at the start gives an empty name. */
    TEST_LINE(" a b", "", "a", "b");
    TEST_LINE("\ta", "", "a");

    /* A quotation mark that has no partner continues to the end. */
    TEST_LINE("\"tool a b", "tool a b");
    return TRUE;
}

static bool32 test_white_space_check(void) {
    TEST_LINE("p a b c", "p", "a", "b", "c");
    TEST_LINE("p   a \t b\t\t", "p", "a", "b");
    TEST_LINE("p ", "p");
    TEST_LINE("p \t ", "p");

    /* Only the space and the tab divide arguments. */
    TEST_LINE("p a\nb\rc\vd\fe", "p", "a\nb\rc\vd\fe");
    return TRUE;
}

static bool32 test_quotation_marks_check(void) {
    TEST_LINE("p \"abc\" d e", "p", "abc", "d", "e");
    TEST_LINE("p \"a b\"", "p", "a b");
    TEST_LINE("p a\"b c\"d e", "p", "ab cd", "e");
    TEST_LINE("p \"a\tb\"", "p", "a\tb");
    TEST_LINE("p \"a b", "p", "a b");
    TEST_LINE("p a\"", "p", "a");

    /* An argument can be empty. */
    TEST_LINE("p \"\"", "p", "");
    TEST_LINE("p \"\" \"\" ", "p", "", "");
    TEST_LINE("p a \"\" b", "p", "a", "", "b");
    TEST_LINE("p a\"\"b", "p", "ab");

    /* Two quotation marks in a quoted part give one quotation mark, and the part continues. */
    TEST_LINE("p a\"b\"\" c d", "p", "ab\" c d");
    TEST_LINE("p \"a\"\"b\"", "p", "a\"b");
    TEST_LINE("p \"a\"\"b c\" d", "p", "a\"b c", "d");
    TEST_LINE("p \"\"\"", "p", "\"");
    TEST_LINE("p \"\"\"\"", "p", "\"");
    TEST_LINE("p \"\"\"\"\"\"", "p", "\"\"");
    TEST_LINE("p \"\"\"a b\"\"\" c", "p", "\"a b\"", "c");
    return TRUE;
}

static bool32 test_backslashes_check(void) {
    /* A backslash that is not before a quotation mark is a usual character. */
    TEST_LINE("p a\\b\\\\c \\\\ \\", "p", "a\\b\\\\c", "\\\\", "\\");
    TEST_LINE("p C:\\dir\\ next", "p", "C:\\dir\\", "next");
    TEST_LINE("p a\\\\b d\"e f\"g h", "p", "a\\\\b", "de fg", "h");

    /* An odd number of backslashes before a quotation mark gives that quotation mark. */
    TEST_LINE("p \\\"", "p", "\"");
    TEST_LINE("p \\\"a\\\"", "p", "\"a\"");
    TEST_LINE("p \"a\\\"b\"", "p", "a\"b");
    TEST_LINE("p a\\\\\\\"b c d", "p", "a\\\"b", "c", "d");
    TEST_LINE("p \"a\\\\\\\" b\"", "p", "a\\\" b");
    TEST_LINE("p \\\\\\\\\\\"", "p", "\\\\\"");

    /* An even number of backslashes before a quotation mark keeps its special function. */
    TEST_LINE("p \\\\\"a b\"", "p", "\\a b");
    TEST_LINE("p a\\\\\\\\\"b c\" d e", "p", "a\\\\b c", "d", "e");
    TEST_LINE("p \"a\\\\\" b", "p", "a\\", "b");
    TEST_LINE("p \"a b\\\\\\\\\"", "p", "a b\\\\");
    return TRUE;
}

static bool32 test_characters_check(void) {
    /* The limits of each size of a character in UTF-8. */
    TEST_UNITS("\x7F", 0x007F);
    TEST_UNITS("\xC2\x80", 0x0080);
    TEST_UNITS("\xC3\xA9", 0x00E9);
    TEST_UNITS("\xDF\xBF", 0x07FF);
    TEST_UNITS("\xE0\xA0\x80", 0x0800);
    TEST_UNITS("\xE4\xB8\xAD\xE6\x96\x87", 0x4E2D, 0x6587);
    TEST_UNITS("\xED\x9F\xBF", 0xD7FF);
    TEST_UNITS("\xEE\x80\x80", 0xE000);
    TEST_UNITS("\xEF\xBF\xBF", 0xFFFF);
    TEST_UNITS("\xF0\x90\x80\x80", 0xD800, 0xDC00);
    TEST_UNITS("\xF0\x9F\x98\x80", 0xD83D, 0xDE00);
    TEST_UNITS("\xF4\x8F\xBF\xBF", 0xDBFF, 0xDFFF);

    /* A surrogate that has no partner gives the replacement character. */
    TEST_UNITS("\xEF\xBF\xBD", 0xD83D);
    TEST_UNITS("\xEF\xBF\xBD", 0xDE00);
    TEST_UNITS(
        "\xEF\xBF\xBD"
        "a",
        0xD83D, 'a');
    TEST_UNITS("\xEF\xBF\xBD\xEF\xBF\xBD", 0xDE00, 0xD83D);
    TEST_UNITS("\xEF\xBF\xBD\xF0\x9F\x98\x80", 0xD83D, 0xD83D, 0xDE00);
    TEST_UNITS("\xEF\xBF\xBD", '"', 0xD83D, '"');

    /* Two surrogates that are adjacent in the argument make one character. */
    TEST_UNITS("\xF0\x9F\x98\x80", 0xD83D, '"', '"', 0xDE00);
    TEST_UNITS("\xF0\x9F\x98\x80", '"', 0xD83D, '"', 0xDE00);
    TEST_UNITS("\xEF\xBF\xBD\\\xEF\xBF\xBD", 0xD83D, '\\', 0xDE00);
    TEST_UNITS("\xEF\xBF\xBD\"\xEF\xBF\xBD", 0xD83D, '\\', '"', 0xDE00);

    /* A character that is not a space or a tab does not divide arguments. */
    TEST_UNITS(
        "a\xE3\x80\x80"
        "b",
        'a', 0x3000, 'b');
    TEST_UNITS(
        "a\xC2\xA0"
        "b",
        'a', 0x00A0, 'b');
    TEST_UNITS("a\0b", 'a', 0, 'b');
    TEST_UNITS("\xC3\xA9 \xE4\xB8\xAD", '"', 0x00E9, ' ', 0x4E2D, '"');
    return TRUE;
}

static bool32 test_program_name_characters_check(void) {
    static const u16 UNITS[] = {'"', 0x00E9, ' ', 0xD83D, 0xDE00, '"', 0xD83D, ' ', 0x4E2D};
    static test_expected expected[2];

    memory_copy(expected[0].bytes, "\xC3\xA9 \xF0\x9F\x98\x80\xEF\xBF\xBD", 10);
    expected[0].size = 10;
    memory_copy(expected[1].bytes, "\xE4\xB8\xAD", 3);
    expected[1].size = 3;
    return test_split_check(UNITS, ARRAY_COUNT(UNITS), expected, 2);
}

static bool32 test_empty_text_check(void) {
    static test_block block;
    string_list list;

    CHECK(command_line_split_count(NULL, 0) == 1);
    CHECK(command_line_split_size(NULL, 0) == (sizeof(string) + 1));
    list = command_line_split(SPAN_FROM_ARRAY(block.bytes), NULL, 0);
    CHECK((list.data == block.strings) && (list.size == 1));
    CHECK((list.data[0].data != NULL) && (list.data[0].size == 0) && (list.data[0].data[0] == 0));
    return TRUE;
}

static bool32 test_failures_check(void) {
    static test_block block;
    static const u16 UNITS[] = {'p', ' ', 'a'};
    usize size = ARRAY_COUNT(UNITS);
    usize total = command_line_split_size(UNITS, size);
    usize large = USIZE_MAX / (sizeof(string) + 2);

    CHECK(total == ((2 * sizeof(string)) + 4));
    memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);

    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_split_count(NULL, 1) == COMMAND_LINE_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_split_size(NULL, 1) == COMMAND_LINE_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(command_line_split(SPAN_FROM_ARRAY(block.bytes), NULL, 1), ERROR_CODE_ARGUMENT_INVALID));

    /* The functions do not read a command line that is too large. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_split_count(UNITS, large) == COMMAND_LINE_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_split_size(UNITS, large) == COMMAND_LINE_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_SIZE_OVERFLOW);
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(command_line_split(SPAN_FROM_ARRAY(block.bytes), UNITS, large), ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(command_line_split(memory_make_span(NULL, total), UNITS, size), ERROR_CODE_ARGUMENT_INVALID));

    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(command_line_split(memory_make_span(block.bytes, total - 1), UNITS, size),
                          ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    CHECK(
        test_failure_is(command_line_split(memory_make_span(block.bytes, 0), UNITS, size), ERROR_CODE_SPAN_TOO_SMALL));

    for (usize offset = 1; offset < COMPILER_ALIGN_OF(string); offset += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_failure_is(command_line_split(memory_make_span(block.bytes + offset, total), UNITS, size),
                              ERROR_CODE_SPAN_MISALIGNED));
    }
    CHECK(test_block_is_guard(&block, 0));

    /* A function that succeeds does not change the error code. */
    error_code_set(ERROR_CODE_RANGE_INVALID);
    CHECK(command_line_split_count(UNITS, size) == 2);
    CHECK(command_line_split_size(UNITS, size) == total);
    CHECK(command_line_split(SPAN_FROM_ARRAY(block.bytes), UNITS, size).size == 2);
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    return TRUE;
}

static bool32 test_overlap_check(void) {
    static test_block block;
    usize size = 3;
    usize total = (2 * sizeof(string)) + 4;
    usize units_in_result = (total + sizeof(u16) - 1) / sizeof(u16);

    /* The command line can be at each position that has bytes in the result. */
    for (usize start = 0; start < units_in_result; start += 1) {
        test_block saved;

        memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);
        block.units[start] = 'p';
        block.units[start + 1] = ' ';
        block.units[start + 2] = 'a';
        saved = block;
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_failure_is(command_line_split(memory_make_span(block.bytes, total), block.units + start, size),
                              ERROR_CODE_SPAN_OVERLAP));
        CHECK(memory_match(block.bytes, saved.bytes, TEST_BLOCK_SIZE));
    }

    /* A command line after the bytes of the result is permitted, also in the same block. */
    block.units[units_in_result] = 'p';
    block.units[units_in_result + 1] = ' ';
    block.units[units_in_result + 2] = 'a';
    CHECK(command_line_split(SPAN_FROM_ARRAY(block.bytes), block.units + units_in_result, size).size == 2);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Fuzzer tests
 * ------------------------------------------------------------------------------------------ */

/* Gives a unit from a set that has many characters with a special function. */
static u16 test_random_unit(u32* state) {
    static const u16 OTHERS[] = {'a',    'b',    'c',    '\n',   0x00E9, 0x4E2D, 0x3000,
                                 0xD800, 0xD83D, 0xDE00, 0xDBFF, 0xDC00, 0xFFFF};
    u32 value = test_random_next(state) % 100;

    if (value < 22) {
        return '"';
    }
    if (value < 44) {
        return '\\';
    }
    if (value < 58) {
        return ' ';
    }
    if (value < 64) {
        return '\t';
    }
    return OTHERS[test_random_next(state) % ARRAY_COUNT(OTHERS)];
}

static bool32 test_unit_is_space(u16 unit) { return (unit == ' ') || (unit == '\t'); }

/*
 * A reference function for the rules. It reads text that has a terminator, one piece at a
 * time, and it writes each argument in UTF-16 with a terminator. The text must not contain
 * a zero unit.
 */
static usize test_reference_split(const u16* text, u16* output) {
    const u16* input = text;
    bool32 quoted = FALSE;
    usize count = 1;

    while ((*input != 0) && (quoted || !test_unit_is_space(*input))) {
        if (*input == '"') {
            quoted = !quoted;
        } else {
            *output++ = *input;
        }
        input += 1;
    }
    *output++ = 0;
    quoted = FALSE;

    for (;;) {
        while (test_unit_is_space(*input)) {
            input += 1;
        }
        if (*input == 0) {
            return count;
        }
        while ((*input != 0) && (quoted || !test_unit_is_space(*input))) {
            if (*input == '\\') {
                usize run = 0;
                usize kept;

                while (input[run] == '\\') {
                    run += 1;
                }
                kept = (input[run] == '"') ? (run / 2) : run;
                for (usize index = 0; index < kept; index += 1) {
                    *output++ = '\\';
                }
                input += run;
                if ((*input == '"') && ((run % 2) == 1)) {
                    *output++ = '"';
                    input += 1;
                }
            } else if (*input == '"') {
                if (quoted && (input[1] == '"')) {
                    *output++ = '"';
                    input += 2;
                } else {
                    quoted = !quoted;
                    input += 1;
                }
            } else {
                *output++ = *input++;
            }
        }
        *output++ = 0;
        count += 1;
    }
}

static bool32 test_fuzz_reference_check(void) {
    static u16 units[TEST_LINE_UNITS];
    static u16 reference[TEST_LINE_UNITS * 2];
    static test_expected expected[TEST_ARGUMENT_COUNT];
    u32 state = 0x2F6E2B1Du;

    for (usize round = 0; round < TEST_FUZZ_CASES; round += 1) {
        usize size = test_random_next(&state) % 28;
        const u16* argument = reference;
        usize count;

        for (usize index = 0; index < size; index += 1) {
            units[index] = test_random_unit(&state);
        }
        units[size] = 0;
        count = test_reference_split(units, reference);
        CHECK(count <= TEST_ARGUMENT_COUNT);

        for (usize index = 0; index < count; index += 1) {
            usize length = 0;

            while (argument[length] != 0) {
                length += 1;
            }
            expected[index].size = test_write_utf8(expected[index].bytes, argument, length);
            argument += length + 1;
        }
        CHECK(test_split_check(units, size, expected, count));
    }
    return TRUE;
}

/* Gives a unit for an argument. The result can be the first unit of a pair. */
static u16 test_random_argument_unit(u32* state) {
    static const u16 OTHERS[] = {'a', 'z', '0', '-', '/', '=', ':', '.', '\n', 0x00E9, 0x4E2D, 0x3000, 0xFFFD, 0xD83D};
    u32 value = test_random_next(state) % 100;

    if (value < 18) {
        return '"';
    }
    if (value < 40) {
        return '\\';
    }
    if (value < 52) {
        return ' ';
    }
    if (value < 56) {
        return '\t';
    }
    return OTHERS[test_random_next(state) % ARRAY_COUNT(OTHERS)];
}

static usize test_units_repeat(u16* line, usize position, u16 unit, usize count) {
    for (usize index = 0; index < count; index += 1) {
        line[position + index] = unit;
    }
    return position + count;
}

/*
 * Adds one argument to a command line with the quotation rules that programs usually use to
 * start a process on Windows. Gives the position after the argument.
 */
static usize test_argument_quote(u16* line, usize position, const u16* units, usize size, bool32 always) {
    bool32 quote = always || (size == 0);

    for (usize index = 0; index < size; index += 1) {
        if (test_unit_is_space(units[index]) || (units[index] == '"')) {
            quote = TRUE;
        }
    }
    if (!quote) {
        for (usize index = 0; index < size; index += 1) {
            line[position++] = units[index];
        }
        return position;
    }

    line[position++] = '"';
    for (usize index = 0; index <= size; index += 1) {
        usize backslashes = 0;

        while ((index < size) && (units[index] == '\\')) {
            index += 1;
            backslashes += 1;
        }
        if (index == size) {
            position = test_units_repeat(line, position, '\\', backslashes * 2);
        } else if (units[index] == '"') {
            position = test_units_repeat(line, position, '\\', (backslashes * 2) + 1);
            line[position++] = '"';
        } else {
            position = test_units_repeat(line, position, '\\', backslashes);
            line[position++] = units[index];
        }
    }
    line[position++] = '"';
    return position;
}

static bool32 test_fuzz_round_trip_check(void) {
    static const u16 NAME_UNITS[] = {'t', 'o', 'l', '.', ':', '\\', ' ', 0x00E9, 0x4E2D};
    static u16 line[TEST_LINE_UNITS];
    static test_expected expected[TEST_ARGUMENT_COUNT];
    u32 state = 0x7A3C91E5u;

    for (usize round = 0; round < TEST_FUZZ_CASES; round += 1) {
        u16 units[TEST_ARGUMENT_UNITS + 1];
        usize count = 1 + (test_random_next(&state) % 7);
        usize name_size = test_random_next(&state) % 9;
        bool32 name_quoted = (name_size == 0) || ((test_random_next(&state) % 3) == 0);
        usize position = 0;

        /* The name has no quotation mark. It needs quotation marks if it has a space. */
        for (usize index = 0; index < name_size; index += 1) {
            units[index] = NAME_UNITS[test_random_next(&state) % ARRAY_COUNT(NAME_UNITS)];
            name_quoted = name_quoted || (units[index] == ' ');
        }
        if (name_quoted) {
            line[position++] = '"';
        }
        for (usize index = 0; index < name_size; index += 1) {
            line[position++] = units[index];
        }
        if (name_quoted) {
            line[position++] = '"';
        }
        expected[0].size = test_write_utf8(expected[0].bytes, units, name_size);

        for (usize argument = 1; argument < count; argument += 1) {
            usize size = test_random_next(&state) % (TEST_ARGUMENT_UNITS / 2);
            usize length = 0;

            for (usize index = 0; index < size; index += 1) {
                u16 unit = test_random_argument_unit(&state);

                units[length++] = unit;
                if (unit == 0xD83D) {
                    units[length++] = (u16)(0xDC00u + (test_random_next(&state) % 0x400u));
                }
            }
            expected[argument].size = test_write_utf8(expected[argument].bytes, units, length);

            position = test_units_repeat(line, position, ' ', 1 + (test_random_next(&state) % 2));
            if ((test_random_next(&state) % 5) == 0) {
                line[position++] = '\t';
            }
            position = test_argument_quote(line, position, units, length, (test_random_next(&state) % 4) == 0);
        }
        position = test_units_repeat(line, position, ' ', test_random_next(&state) % 3);
        CHECK(position <= TEST_LINE_UNITS);
        CHECK(test_split_check(line, position, expected, count));
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Tests of the join
 * ------------------------------------------------------------------------------------------ */

/* The name and the arguments of a join, and the units that it must give, without the terminator. */
typedef struct test_join {
    string name;
    string_list arguments;
    const u16* units;
    usize count;
} test_join;

static bool32 test_join_call(arena* memory, const void* input, span* result) {
    const test_join* join = (const test_join*)input;
    const u16* line = command_line_join_in_arena(memory, join->name, join->arguments);

    *result = memory_make_span((void*)line, (join->count + 1) * sizeof(u16));
    return (line == NULL) || (memory_match(line, join->units, join->count * sizeof(u16)) && (line[join->count] == 0));
}

/* Joins a name and arguments, and compares the result with a command line of units. The
 * destination has exactly the size that the size function gives. */
static bool32 test_join_gives(string name, string_list arguments, const u16* units, usize count) {
    static test_block block;
    usize size = (count + 1) * sizeof(u16);
    const u16* line;
    test_join join;

    CHECK(command_line_join_size(name, arguments) == size);
    memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);
    line = command_line_join(memory_make_span(block.bytes, size - 1), name, arguments);
    CHECK((line == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_block_is_guard(&block, 0));

    error_code_set(ERROR_CODE_NONE);
    line = command_line_join(memory_make_span(block.bytes, size), name, arguments);
    CHECK((line == block.units) && (error_code_get() == ERROR_CODE_NONE));
    CHECK(memory_match(line, units, count * sizeof(u16)));
    CHECK(line[count] == 0);
    CHECK(test_block_is_guard(&block, size));
    join.name = name;
    join.arguments = arguments;
    join.units = units;
    join.count = count;
    return test_arena_check(test_join_call, &join, size, COMPILER_ALIGN_OF(u16));
}

/* Joins ASCII arguments, and compares the result with an ASCII command line. The first
 * argument is the name. The last argument is NULL. */
static bool32 test_join_is(const char* const* texts, const char* line) {
    static string arguments[TEST_ARGUMENT_COUNT];
    static u16 units[TEST_LINE_UNITS];
    usize count = 0;

    while (texts[count + 1] != NULL) {
        arguments[count] = string_from_terminated(texts[count + 1]);
        count += 1;
    }
    return test_join_gives(string_from_terminated(texts[0]), string_list_make(arguments, count), units,
                           test_units_from_ascii(units, line));
}

#define TEST_JOIN(Line, ...)                                    \
    do {                                                        \
        static const char* const TEXTS[] = {__VA_ARGS__, NULL}; \
        CHECK(test_join_is(TEXTS, (Line)));                     \
    } while (0)

static bool32 test_join_check(void) {
    static const u16 ACCENT_UNITS[] = {0x00E9, ' ', 0x00E9, ' ', 0xD83D, 0xDE00};
    string accents[2];

    accents[0] = STRING_LITERAL("\xC3\xA9");
    accents[1] = STRING_LITERAL("\xF0\x9F\x98\x80");

    TEST_JOIN("tool", "tool");
    TEST_JOIN("tool abc d", "tool", "abc", "d");
    TEST_JOIN("\"\" a", "", "a");
    TEST_JOIN("\"my tool\" a", "my tool", "a");
    TEST_JOIN("C:\\tools\\cc.exe -c", "C:\\tools\\cc.exe", "-c");
    TEST_JOIN("\"C:\\my tools\\\" x", "C:\\my tools\\", "x");
    TEST_JOIN("tool \"a b\" \"\" c", "tool", "a b", "", "c");
    TEST_JOIN("tool \"a\\\"b\"", "tool", "a\"b");
    TEST_JOIN("tool a\\\\b a\\", "tool", "a\\\\b", "a\\");
    TEST_JOIN("tool \"a\\ b\\\\\"", "tool", "a\\ b\\");
    TEST_JOIN("tool \"a\\\\\\\"b c\"", "tool", "a\\\"b c");
    TEST_JOIN("tool \"\\\"\"", "tool", "\"");
    TEST_JOIN("tool \"a\tb\"", "tool", "a\tb");
    CHECK(test_join_gives(accents[0], string_list_make(accents, ARRAY_COUNT(accents)), ACCENT_UNITS,
                          ARRAY_COUNT(ACCENT_UNITS)));
    return TRUE;
}

static bool32 test_join_failure_is(string name, string_list arguments, error_code code) {
    static test_block block;
    const u16* line;

    memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_join_size(name, arguments) == COMMAND_LINE_SIZE_INVALID);
    CHECK(error_code_get() == code);
    error_code_set(ERROR_CODE_NONE);
    line = command_line_join(SPAN_FROM_ARRAY(block.bytes), name, arguments);
    CHECK((line == NULL) && (error_code_get() == code));
    CHECK(test_block_is_guard(&block, 0));

    /* The code does not come from the arena, which has no free byte. */
    {
        arena memory = arena_make(memory_make_span(block.bytes, 0));

        error_code_set(ERROR_CODE_NONE);
        CHECK(command_line_join_in_arena(&memory, name, arguments) == NULL);
        CHECK(error_code_get() == code);
    }
    return TRUE;
}

static bool32 test_join_failures_check(void) {
    static const string INCORRECT[] = {
        {"a\0b", 3},
        {"\xC0\x80", 2},
        {"\xED\xA0\x80", 3},
        {"\xF4\x90\x80\x80", 4},
        {"\xE2\x82", 2},
        {"\x80", 1},
        {"\xF8\x88\x80\x80\x80", 5},
        {"\xE0\x9F\xBF", 3},
        {"\xF0\x8F\xBF\xBF", 4},
    };
    static test_block block;
    static string inside[1];
    static string huge[1];
    string name = STRING_LITERAL("tool");
    string_list none = string_list_make(NULL, 0);
    usize size = command_line_join_size(name, none);

    CHECK(size == (5 * sizeof(u16)));
    CHECK(test_join_failure_is(STRING_LITERAL("a\"b"), none, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_join_failure_is(string_make(NULL, 1), none, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_join_failure_is(name, string_list_make(NULL, 1), ERROR_CODE_ARGUMENT_INVALID));
    for (usize index = 0; index < ARRAY_COUNT(INCORRECT); index += 1) {
        CHECK(test_join_failure_is(name, string_list_make(&INCORRECT[index], 1), ERROR_CODE_ARGUMENT_INVALID));
        CHECK(test_join_failure_is(INCORRECT[index], none, ERROR_CODE_ARGUMENT_INVALID));
    }
    /* The function examines the sizes before it reads a byte. */
    huge[0] = string_make(block.bytes, USIZE_MAX / 2);
    CHECK(test_join_failure_is(huge[0], none, ERROR_CODE_SIZE_OVERFLOW));
    CHECK(test_join_failure_is(name, string_list_make(huge, 1), ERROR_CODE_SIZE_OVERFLOW));
    /* Two units for each byte of this size are more units than the limit. */
    huge[0] = string_make(block.bytes, (USIZE_MAX / 8) + 1);
    CHECK(test_join_failure_is(huge[0], none, ERROR_CODE_SIZE_OVERFLOW));
    CHECK(test_join_failure_is(name, string_list_make(huge, 1), ERROR_CODE_SIZE_OVERFLOW));

    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_join(memory_make_span(NULL, size), name, none) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_join(memory_make_span(block.bytes + 1, size), name, none) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_MISALIGNED);

    /* An argument in the destination. */
    memory_copy(block.bytes, "abc", 3);
    inside[0] = string_make(block.bytes, 3);
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_join(SPAN_FROM_ARRAY(block.bytes), name, string_list_make(inside, 1)) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_OVERLAP);
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_join(SPAN_FROM_ARRAY(block.bytes), inside[0], none) == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_OVERLAP);

    /* A function that succeeds does not change the error code. */
    error_code_set(ERROR_CODE_RANGE_INVALID);
    CHECK(command_line_join(SPAN_FROM_ARRAY(block.bytes), name, none) == block.units);
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    return TRUE;
}

/* Gives one random character of an argument in UTF-8, and gives its number of bytes. */
static usize test_random_argument_bytes(u32* state, char* bytes) {
    static const char* const OTHERS[] = {"a",
                                         "z",
                                         "0",
                                         "-",
                                         "/",
                                         "=",
                                         ":",
                                         ".",
                                         "\n",
                                         "\xC3\xA9",
                                         "\xE4\xB8\xAD",
                                         "\xE3\x80\x80",
                                         "\xEF\xBF\xBD",
                                         "\xF0\x9F\x98\x80"};
    u32 value = test_random_next(state) % 100;
    const char* text;
    usize size = 0;

    if (value < 18) {
        text = "\"";
    } else if (value < 40) {
        text = "\\";
    } else if (value < 52) {
        text = " ";
    } else if (value < 56) {
        text = "\t";
    } else {
        text = OTHERS[test_random_next(state) % ARRAY_COUNT(OTHERS)];
    }
    while (text[size] != '\0') {
        bytes[size] = text[size];
        size += 1;
    }
    return size;
}

/* Joins random arguments, and examines that the split gives the same arguments. */
static bool32 test_fuzz_join_check(void) {
    static const char* const NAME_PARTS[] = {"t", "o", ".", ":", "\\", " ", "\xC3\xA9", "\xE4\xB8\xAD"};
    static test_expected expected[TEST_ARGUMENT_COUNT];
    static string arguments[TEST_ARGUMENT_COUNT];
    static test_block block;
    u32 state = 0x2F6B1D93u;

    for (usize round = 0; round < TEST_FUZZ_CASES; round += 1) {
        usize count = 1 + (test_random_next(&state) % 7);
        usize name_size = test_random_next(&state) % 9;
        const u16* line;
        usize units = 0;

        expected[0].size = 0;
        for (usize index = 0; index < name_size; index += 1) {
            const char* part = NAME_PARTS[test_random_next(&state) % ARRAY_COUNT(NAME_PARTS)];

            for (usize byte = 0; part[byte] != '\0'; byte += 1) {
                expected[0].bytes[expected[0].size++] = part[byte];
            }
        }
        for (usize argument = 1; argument < count; argument += 1) {
            usize size = test_random_next(&state) % (TEST_ARGUMENT_UNITS / 2);

            expected[argument].size = 0;
            for (usize index = 0; index < size; index += 1) {
                expected[argument].size +=
                    test_random_argument_bytes(&state, expected[argument].bytes + expected[argument].size);
            }
            arguments[argument - 1] = string_make(expected[argument].bytes, expected[argument].size);
        }

        line = command_line_join(SPAN_FROM_ARRAY(block.bytes), string_make(expected[0].bytes, expected[0].size),
                                 string_list_make(arguments, count - 1));
        CHECK(line != NULL);
        while (line[units] != 0) {
            units += 1;
        }
        CHECK(test_split_check(line, units, expected, count));
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Results in an arena
 * ------------------------------------------------------------------------------------------ */

/* An incorrect argument and a text in the free bytes of the arena have their own codes. */
static bool32 test_arena_failures_check(void) {
    static test_block block;
    static const u16 UNITS[] = {'p', ' ', 'a'};
    const usize FREE_START = 64;
    const usize FREE_END = 256;
    string_list none = string_list_make(NULL, 0);
    arena memory = arena_make(memory_make_span(block.bytes, FREE_END));

    memory.used = FREE_START;
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(command_line_split_in_arena(&memory, NULL, 1), ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_failure_is(command_line_split_in_arena(&memory, UNITS, USIZE_MAX / (sizeof(string) + 2)),
                          ERROR_CODE_SIZE_OVERFLOW));
    CHECK(command_line_split_in_arena(&memory, NULL, 0).size == 1);

    /* Each position of a command line of three units near the free bytes. */
    for (usize start = 0; start < ((FREE_END / sizeof(u16)) + 8); start += 1) {
        usize first = start * sizeof(u16);
        bool32 overlaps = ((first + sizeof(UNITS)) > FREE_START) && (first < FREE_END);
        string_list list;

        memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);
        memory_copy(block.units + start, UNITS, sizeof(UNITS));
        memory.used = FREE_START;
        error_code_set(ERROR_CODE_NONE);
        list = command_line_split_in_arena(&memory, block.units + start, ARRAY_COUNT(UNITS));
        if (overlaps) {
            CHECK(test_failure_is(list, ERROR_CODE_SPAN_OVERLAP) && (memory.used == FREE_START));
        } else {
            CHECK((list.size == 2) && string_match(list.data[1], STRING_LITERAL("a")));
        }
        CHECK(memory_match(block.units + start, UNITS, sizeof(UNITS)));
    }

    /* Each position of a name, and of an argument. */
    for (usize start = 0; start < (FREE_END + 16); start += 1) {
        bool32 overlaps = ((start + 3) > FREE_START) && (start < FREE_END);

        for (usize part = 0; part < 2; part += 1) {
            string texts[2] = {{"x", 1}, {"y", 1}};
            const u16* line;

            memory_fill(block.bytes, TEST_GUARD, TEST_BLOCK_SIZE);
            memory_copy(block.bytes + start, "abc", 3);
            texts[part] = string_make(block.bytes + start, 3);
            memory.used = FREE_START;
            error_code_set(ERROR_CODE_NONE);
            line = command_line_join_in_arena(&memory, texts[0], string_list_make(texts + 1, 1));
            if (overlaps) {
                CHECK((line == NULL) && (error_code_get() == ERROR_CODE_SPAN_OVERLAP) && (memory.used == FREE_START));
            } else {
                CHECK((line != NULL) && (line[(part == 0) ? 0 : 2] == 'a'));
            }
            CHECK(memory_match(block.bytes + start, "abc", 3));
        }
    }

    /* The list of the arguments is in the free bytes. */
    memory.used = FREE_START;
    block.strings[FREE_START / sizeof(string)] = STRING_LITERAL("abc");
    error_code_set(ERROR_CODE_NONE);
    CHECK(command_line_join_in_arena(&memory, STRING_LITERAL("x"),
                                     string_list_make(block.strings + (FREE_START / sizeof(string)), 1)) == NULL);
    CHECK((error_code_get() == ERROR_CODE_SPAN_OVERLAP) && (memory.used == FREE_START));
    CHECK(command_line_join_in_arena(&memory, STRING_LITERAL("x"), none) != NULL);
    return TRUE;
}

static test_function* const TESTS[] = {
    test_program_name_check,   test_white_space_check,     test_quotation_marks_check,
    test_backslashes_check,    test_characters_check,      test_program_name_characters_check,
    test_empty_text_check,     test_failures_check,        test_overlap_check,
    test_fuzz_reference_check, test_fuzz_round_trip_check, test_join_check,
    test_join_failures_check,  test_fuzz_join_check,       test_arena_failures_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
