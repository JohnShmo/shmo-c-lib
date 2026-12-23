/**
 * @file
 * Tests of the JSON functions.
 *
 * This file defines the function `main` of the test program. The exit status is zero if all
 * tests pass. If a test fails, the exit status is the position of that test in `TESTS`. The first
 * test has the position 1. The file test.h contains the parts that do this.
 *
 * The last tests are fuzzer tests. They use a sequence of random numbers that is the same in each
 * run. One test makes texts from random parts, and compares the result of each parse with the
 * result of a reference function in this file. One test writes random values with the writer,
 * parses the text, and compares the values.
 *
 * The tests of a correct parse also call the function that has the suffix `_in_arena`.
 */

#include "shmo/json.h"

#include "arena_check.h"
#include "shmo/arena.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_VALUES_MAX 512
#define TEST_ARENA_SIZE 65536
#define TEST_TEXT_SIZE 1024
#define TEST_GUARD 0x5A
#define TEST_FUZZ_CASES 40000
#define TEST_FUZZ_PARTS 14
#define TEST_TREE_DEPTH 4
#define TEST_TREE_ITEMS 3
#define TEST_STRING_CHARACTERS 6
/* The number of digits of the longest number text: the magnitude of the smallest exponent of eight digits. */
#define TEST_LONG_DIGITS 10000000

/* A destination that starts at an address that a `json_value` permits. */
typedef union test_block {
    json_value values[TEST_VALUES_MAX];
    u8 bytes[TEST_VALUES_MAX * sizeof(json_value)];
} test_block;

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

static u64 test_random_u64(u32* state) {
    u64 high = test_random_next(state);

    return (high << 32) | test_random_next(state);
}

/* Parses the text of a document in an arena, and compares the two documents. */
static bool32 test_parse_call(arena* memory, const void* input, span* result) {
    const json_document* expected = (const json_document*)input;
    json_document document = json_parse_in_arena(memory, expected->text);

    CHECK((document.text.data == expected->text.data) && (document.text.size == expected->text.size));
    *result = memory_make_span((void*)document.values.data, document.values.size * sizeof(json_value));
    if (document.values.data == NULL) {
        return document.values.size == 0;
    }
    CHECK((document.defect == expected->defect) && (document.defect_position == expected->defect_position));
    CHECK(document.values.size == expected->values.size);
    for (usize index = 0; index < document.values.size; index += 1) {
        const json_value* actual = document.values.data + index;
        const json_value* value = expected->values.data + index;

        CHECK((actual->kind == value->kind) && (actual->start == value->start) && (actual->size == value->size));
        CHECK((actual->next == value->next) && (actual->count == value->count));
    }
    return TRUE;
}

/* Parses a text into a block. The function examines that the size function and the parse in an arena agree. */
static json_document test_parse(test_block* block, string text) {
    usize size = json_parse_size(text);
    json_document document = json_parse(SPAN_FROM_ARRAY(block->bytes), text);

    if ((document.values.data != NULL) &&
        ((size != (document.values.size * sizeof(json_value))) ||
         ((text.size <= TEST_ARENA_SIZE) &&
          !test_arena_check(test_parse_call, &document, size, COMPILER_ALIGN_OF(json_value))))) {
        document.values = json_value_list_make(NULL, 0);
    }
    return document;
}

/* Examines the parse of a text that has a defect in an arena of each size to `limit` bytes. The arena keeps its free
 * bytes. A list that did not get its memory is not a failure, because such a text has no values. */
static bool32 test_arena_defect_is(string text, json_defect defect, usize position, usize limit) {
    for (usize size = 0; size <= limit; size += 1) {
        arena memory = test_arena_make(4, 4 + size, (size % 2) != 0);
        json_document document;

        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        document = json_parse_in_arena(&memory, text);
        CHECK((document.values.data != NULL) && (document.values.size == 0));
        CHECK((document.defect == defect) && (document.defect_position == position));
        CHECK((memory.used == 4) && (error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE));
        CHECK(test_arena_is_guard(&memory, 4 + size, 4 + size + TEST_ARENA_REST));
    }
    return TRUE;
}

/* Makes sure that a text has a defect at a position, and that the parse does not set the error code. */
static bool32 test_defect_is(string text, json_defect defect, usize position) {
    static test_block block;
    json_document document;

    error_code_set(ERROR_CODE_NONE);
    CHECK(json_parse_size(text) == 0);
    document = json_parse(memory_make_span(block.bytes, 0), text);
    CHECK(document.values.data == (const json_value*)block.bytes);
    CHECK(document.values.size == 0);
    CHECK(document.defect == defect);
    CHECK(document.defect_position == position);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    return test_arena_defect_is(text, defect, position, 3 * sizeof(json_value));
}

static bool32 test_guard_kept(const u8* bytes, usize size) {
    for (usize index = 0; index < size; index += 1) {
        CHECK(bytes[index] == TEST_GUARD);
    }
    return TRUE;
}

/* Makes sure that a parse failed with a code, and that it did not write to the block. */
static bool32 test_parse_failure_is(json_document document, error_code code, const test_block* block) {
    CHECK(document.values.data == NULL);
    CHECK(error_code_get() == code);
    return test_guard_kept(block->bytes, sizeof(block->bytes));
}

static bool32 test_text_is(json_document document, u32 value, string expected) {
    string text = json_get_text(document, value);

    CHECK(text.data != NULL);
    return string_match(text, expected);
}

/* A string value and its characters. */
typedef struct test_decoded {
    json_document document;
    u32 value;
    string expected;
} test_decoded;

static bool32 test_decode_call(arena* memory, const void* input, span* result) {
    const test_decoded* decoded = (const test_decoded*)input;
    string text = json_string_decode_in_arena(memory, decoded->document, decoded->value);

    *result = memory_make_span((void*)text.data, text.size);
    return (text.data == NULL) ? (text.size == 0) : string_match(text, decoded->expected);
}

static bool32 test_decoded_is(json_document document, u32 value, string expected) {
    char bytes[TEST_TEXT_SIZE];
    usize size = json_string_decode_size(document, value);
    string text;
    test_decoded decoded;

    CHECK(size == expected.size);
    text = json_string_decode(memory_make_span(bytes, size), document, value);
    CHECK(text.data == bytes);
    CHECK(json_string_match(document, value, expected));
    CHECK(string_match(text, expected));
    decoded.document = document;
    decoded.value = value;
    decoded.expected = expected;
    return test_arena_check(test_decode_call, &decoded, size, 1);
}

/* ---------------------------------------------------------------------------------------------
 * Parse and access
 * ------------------------------------------------------------------------------------------ */

static bool32 test_values_check(void) {
    static test_block block;
    static const json_kind KINDS[] = {
        JSON_KIND_OBJECT, JSON_KIND_STRING, JSON_KIND_ARRAY,  JSON_KIND_NUMBER, JSON_KIND_TRUE,
        JSON_KIND_NULL,   JSON_KIND_STRING, JSON_KIND_STRING, JSON_KIND_OBJECT, JSON_KIND_STRING,
        JSON_KIND_NUMBER, JSON_KIND_STRING, JSON_KIND_FALSE,
    };
    static const u32 NEXTS[] = {
        JSON_VALUE_NONE, 2, 7, 4, 5, 6, JSON_VALUE_NONE, 8, 11, 10, JSON_VALUE_NONE, 12, JSON_VALUE_NONE,
    };
    static const u32 COUNTS[] = {3, 0, 4, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0};
    const string TEXTS[] = {
        STRING_LITERAL("{\"a\": [1, true, null, \"x\"], \"b\": {\"c\": -2.5e3}, \"d\": false}"),
        STRING_LITERAL("\"a\""),
        STRING_LITERAL("[1, true, null, \"x\"]"),
        STRING_LITERAL("1"),
        STRING_LITERAL("true"),
        STRING_LITERAL("null"),
        STRING_LITERAL("\"x\""),
        STRING_LITERAL("\"b\""),
        STRING_LITERAL("{\"c\": -2.5e3}"),
        STRING_LITERAL("\"c\""),
        STRING_LITERAL("-2.5e3"),
        STRING_LITERAL("\"d\""),
        STRING_LITERAL("false"),
    };
    string text = STRING_LITERAL(" \t\r\n{\"a\": [1, true, null, \"x\"], \"b\": {\"c\": -2.5e3}, \"d\": false}\n ");
    json_document document = test_parse(&block, text);

    CHECK(document.values.data != NULL);
    CHECK(document.defect == JSON_DEFECT_NONE);
    CHECK(document.values.size == ARRAY_COUNT(KINDS));
    CHECK(string_match(document.text, text));
    for (u32 index = 0; index < ARRAY_COUNT(KINDS); index += 1) {
        const json_value* value = &document.values.data[index];
        CHECK(value->kind == (u8)KINDS[index]);
        CHECK(json_get_kind(document, index) == KINDS[index]);
        CHECK(value->next == NEXTS[index]);
        CHECK(test_text_is(document, index, TEXTS[index]));
        CHECK(value->count == COUNTS[index]);
    }
    CHECK(document.values.data[0].start == 4);

    /* Each value of a scalar kind is a complete text. */
    document = test_parse(&block, STRING_LITERAL("  -0.5E+2 "));
    CHECK((document.values.size == 1) && (json_get_kind(document, 0) == JSON_KIND_NUMBER));
    CHECK(test_text_is(document, 0, STRING_LITERAL("-0.5E+2")));
    document = test_parse(&block, STRING_LITERAL("[[], {}, [[]]]"));
    CHECK(document.values.size == 5);
    CHECK((document.values.data[0].count == 3) && (document.values.data[1].count == 0));
    CHECK((document.values.data[1].next == 2) && (document.values.data[2].next == 3));
    CHECK((document.values.data[3].count == 1) && (document.values.data[4].next == JSON_VALUE_NONE));
    CHECK(test_text_is(document, 3, STRING_LITERAL("[[]]")));
    return TRUE;
}

static bool32 test_access_check(void) {
    static test_block block;
    json_document document =
        test_parse(&block, STRING_LITERAL("{\"name\": 1, \"n\\u0061me\": 2, \"list\": [true, false], \"a\\nb\": {}}"));
    u32 list;

    CHECK(document.values.data != NULL);
    CHECK(json_get_kind(document, JSON_VALUE_NONE) == JSON_KIND_NONE);
    CHECK(json_child_first(document, JSON_VALUE_NONE) == JSON_VALUE_NONE);
    CHECK(json_child_next(document, JSON_VALUE_NONE) == JSON_VALUE_NONE);
    CHECK(json_find_member(document, JSON_VALUE_NONE, STRING_LITERAL("name")) == JSON_VALUE_NONE);

    /* Two members have the name "name" after the escape sequences. The first gives the value. */
    CHECK(json_find_member(document, 0, STRING_LITERAL("name")) == 2);
    CHECK(test_text_is(document, json_find_member(document, 0, STRING_LITERAL("name")), STRING_LITERAL("1")));
    CHECK(json_find_member(document, 0, STRING_LITERAL("nam")) == JSON_VALUE_NONE);
    CHECK(json_find_member(document, 0, STRING_LITERAL("names")) == JSON_VALUE_NONE);
    CHECK(json_find_member(document, 0, STRING_LITERAL("a\nb")) == 10);
    CHECK(json_find_member(document, 0, STRING_LITERAL("")) == JSON_VALUE_NONE);

    list = json_find_member(document, 0, STRING_LITERAL("list"));
    CHECK(json_get_kind(document, list) == JSON_KIND_ARRAY);
    CHECK(json_find_member(document, list, STRING_LITERAL("list")) == JSON_VALUE_NONE);
    CHECK(json_get_kind(document, json_child_first(document, list)) == JSON_KIND_TRUE);
    CHECK(json_get_kind(document, json_child_next(document, json_child_first(document, list))) == JSON_KIND_FALSE);
    CHECK(json_child_next(document, json_child_next(document, json_child_first(document, list))) == JSON_VALUE_NONE);
    CHECK(json_child_first(document, json_child_first(document, list)) == JSON_VALUE_NONE);
    CHECK(json_child_first(document, 10) == JSON_VALUE_NONE);

    error_code_set(ERROR_CODE_NONE);
    CHECK(json_get_text(document, JSON_VALUE_NONE).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    CHECK(!json_string_match(document, JSON_VALUE_NONE, STRING_LITERAL("")));
    CHECK(!json_string_match(document, 2, STRING_LITERAL("1")));
    return TRUE;
}

static bool32 test_strings_check(void) {
    static test_block block;
    static const char ESCAPED[] =
        "[\"a\\\"b\\\\c\\/d\\b\\f\\n\\r\\t\\u0041\\u00e9\\u4E2D\\ud83d\\ude00\", \"\", "
        "\"\\ud800\", \"\\udc00x\", \"\\ud800\\u0041\", \"\\ud800\\ud800\\udc00\", "
        "\"a\\u0000b\", \"\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80\", \"\\ud83d\"]";
    json_document document = test_parse(&block, string_make(ESCAPED, sizeof(ESCAPED) - 1));
    u32 item;

    CHECK(document.values.data != NULL);
    item = json_child_first(document, 0);
    CHECK(test_decoded_is(document, item, STRING_LITERAL("a\"b\\c/d\b\f\n\r\tA\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80")));
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item, STRING_LITERAL("")));

    /* A surrogate that has no partner gives U+FFFD. */
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item, STRING_LITERAL("\xef\xbf\xbd")));
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item,
                          STRING_LITERAL("\xef\xbf\xbd"
                                         "x")));
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item,
                          STRING_LITERAL("\xef\xbf\xbd"
                                         "A")));
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item, STRING_LITERAL("\xef\xbf\xbd\xf0\x90\x80\x80")));

    /* An escaped zero is one zero byte. */
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item, string_make("a\0b", 3)));
    CHECK(!json_string_match(document, item, STRING_LITERAL("a")));
    CHECK(!json_string_match(document, item, STRING_LITERAL("a b")));

    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item, STRING_LITERAL("\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80")));
    item = json_child_next(document, item);
    CHECK(test_decoded_is(document, item, STRING_LITERAL("\xef\xbf\xbd")));
    CHECK(json_child_next(document, item) == JSON_VALUE_NONE);
    return TRUE;
}

static bool32 test_string_failures_check(void) {
    static test_block block;
    static char text[] = "[\"abcdef\", 1]";
    json_document document = test_parse(&block, string_make(text, sizeof(text) - 1));
    char bytes[16];

    CHECK(document.values.data != NULL);
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_string_decode_size(document, 2) == JSON_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_string_decode_size(document, JSON_VALUE_NONE) == JSON_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    memory_fill(bytes, TEST_GUARD, sizeof(bytes));
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_string_decode(SPAN_FROM_ARRAY(bytes), document, 2).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_string_decode(memory_make_span(NULL, 16), document, 1).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_string_decode(memory_make_span(bytes, 5), document, 1).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    CHECK(test_guard_kept((const u8*)bytes, sizeof(bytes)));

    /* The characters of the value are in the text. A destination there overlaps them. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_string_decode(memory_make_span(text + 2, 6), document, 1).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_OVERLAP);
    CHECK(json_string_decode(memory_make_span(bytes, 6), document, 1).size == 6);
    return TRUE;
}

/* Makes sure that a number text gives an `i64` and a `u64`, or the failure for each. */
static bool32 test_number_is(const char* text, bool32 signed_passes, i64 signed_value, bool32 unsigned_passes,
                             u64 unsigned_value) {
    static test_block block;
    json_document document = test_parse(&block, string_from_terminated(text));
    i64 signed_result = 77;
    u64 unsigned_result = 77;

    CHECK((document.values.data != NULL) && (document.values.size == 1));
    error_code_set(ERROR_CODE_NONE);
    if (signed_passes) {
        CHECK(json_number_to_i64(document, 0, &signed_result));
        CHECK(signed_result == signed_value);
    } else {
        CHECK(!json_number_to_i64(document, 0, &signed_result));
        CHECK(signed_result == 77);
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    error_code_set(ERROR_CODE_NONE);
    if (unsigned_passes) {
        CHECK(json_number_to_u64(document, 0, &unsigned_result));
        CHECK(unsigned_result == unsigned_value);
    } else {
        CHECK(!json_number_to_u64(document, 0, &unsigned_result));
        CHECK(unsigned_result == 77);
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    return TRUE;
}

static bool32 test_numbers_check(void) {
    static test_block block;
    json_document document;
    i64 signed_result = 0;
    u64 unsigned_result = 0;

    CHECK(test_number_is("0", TRUE, 0, TRUE, 0));
    CHECK(test_number_is("-0", TRUE, 0, TRUE, 0));
    CHECK(test_number_is("123", TRUE, 123, TRUE, 123));
    CHECK(test_number_is("-123", TRUE, -123, FALSE, 0));
    CHECK(test_number_is("9223372036854775807", TRUE, I64_MAX, TRUE, (u64)I64_MAX));
    CHECK(test_number_is("9223372036854775808", FALSE, 0, TRUE, (u64)I64_MAX + 1u));
    CHECK(test_number_is("-9223372036854775808", TRUE, I64_MIN, FALSE, 0));
    CHECK(test_number_is("-9223372036854775809", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("18446744073709551615", FALSE, 0, TRUE, U64_MAX));
    CHECK(test_number_is("18446744073709551616", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("99999999999999999999", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("1844674407370955161.5e1", FALSE, 0, TRUE, 18446744073709551615u));

    /* The value decides, not the form: a fraction or an exponent can give an integer. */
    CHECK(test_number_is("1e2", TRUE, 100, TRUE, 100));
    CHECK(test_number_is("1.5e1", TRUE, 15, TRUE, 15));
    CHECK(test_number_is("100e-2", TRUE, 1, TRUE, 1));
    CHECK(test_number_is("2.000", TRUE, 2, TRUE, 2));
    CHECK(test_number_is("0.000e999999999999", TRUE, 0, TRUE, 0));
    CHECK(test_number_is("-0.0", TRUE, 0, TRUE, 0));
    CHECK(test_number_is("1e19", FALSE, 0, TRUE, 10000000000000000000u));
    CHECK(test_number_is("1e20", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("1E+999999999999", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("1.5", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("1e-1", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("10e-999999999999", FALSE, 0, FALSE, 0));
    CHECK(test_number_is("0.1e1", TRUE, 1, TRUE, 1));

    /* A value that is not a number, and a result pointer that is NULL. */
    document = test_parse(&block, STRING_LITERAL("[\"1\", 1]"));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_i64(document, 1, &signed_result));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_u64(document, JSON_VALUE_NONE, &unsigned_result));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_i64(document, 2, NULL));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_u64(document, 2, NULL));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    return TRUE;
}

typedef struct test_fraction {
    const char* text;
    u64 bits;
    /** The text that the writer makes. */
    const char* written;
} test_fraction;

static const test_fraction FRACTIONS[] = {
    {"0", 0x0000000000000000u, "0.0"},
    {"-0", 0x8000000000000000u, "-0.0"},
    {"0.1", 0x3FB999999999999Au, "0.1"},
    {"-1.5E+3", 0xC097700000000000u, "-1500.0"},
    {"2.50e-8", 0x3E5AD7F29ABCAF48u, "2.5e-8"},
    {"9007199254740993", 0x4340000000000000u, "9007199254740992.0"},
    {"1e30", 0x46293E5939A08CEAu, "1e30"},
    {"1e-999999999999", 0x0000000000000000u, "0.0"},
    {"1.7976931348623157e308", 0x7FEFFFFFFFFFFFFFu, "1.7976931348623157e308"},
};

/* Numbers with a fraction in both directions, as an item of an array and as a member of an object. */
static bool32 test_fractions_check(void) {
    static const char* const WORDS[] = {"inf", "-inf", "nan"};
    static test_block block;
    u8 bytes[256];
    f64 value = 0.75;
    json_document document;

    for (usize index = 0; index < ARRAY_COUNT(FRACTIONS); index += 1) {
        const test_fraction* fraction = &FRACTIONS[index];
        string text = string_from_terminated(fraction->text);
        arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
        json_writer writer;
        string written;
        string expected;
        u64 bits;

        document = test_parse(&block, text);
        CHECK(document.values.size == 1);
        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK(json_number_to_f64(document, 0, &value) && (error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE));
        memory_copy(&bits, &value, sizeof(bits));
        CHECK(bits == fraction->bits);

        writer = json_writer_start(&memory);
        json_write_object_start(&writer);
        json_write_name(&writer, STRING_LITERAL("a"));
        json_write_f64(&writer, value);
        json_write_name(&writer, STRING_LITERAL("b"));
        json_write_array_start(&writer);
        json_write_f64(&writer, value);
        json_write_f64(&writer, value);
        json_write_array_end(&writer);
        json_write_object_end(&writer);
        written = json_writer_end(&writer);
        CHECK(written.data != NULL);
        text = string_from_terminated(fraction->written);
        {
            string parts[7];

            parts[0] = STRING_LITERAL("{\"a\":");
            parts[1] = text;
            parts[2] = STRING_LITERAL(",\"b\":[");
            parts[3] = text;
            parts[4] = STRING_LITERAL(",");
            parts[5] = text;
            parts[6] = STRING_LITERAL("]}");
            expected = string_join_in_arena(&memory, parts, ARRAY_COUNT(parts), string_make(NULL, 0));
        }
        CHECK(string_match(written, expected));

        /* The parse of the written text gives the value again. */
        document = test_parse(&block, written);
        CHECK(document.values.data != NULL);
        value = 0.75;
        CHECK(json_number_to_f64(document, json_find_member(document, 0, STRING_LITERAL("a")), &value));
        memory_copy(&bits, &value, sizeof(bits));
        CHECK(bits == fraction->bits);
    }

    /* A number that is too large, a value that is not a number, and a result pointer that is NULL. */
    value = 0.75;
    document = test_parse(&block, STRING_LITERAL("[-1e309, \"1.5\", 1.5]"));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_f64(document, 1, &value) && (error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_f64(document, 2, &value) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_f64(document, 0, &value) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_f64(document, JSON_VALUE_NONE, &value) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!json_number_to_f64(document, 3, NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    CHECK((value > 0.7) && (value < 0.8));

    /* JSON has no text for an infinity and a NaN. A position that permits no value is a failure also. */
    for (usize index = 0; index <= ARRAY_COUNT(WORDS); index += 1) {
        arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
        json_writer writer = json_writer_start(&memory);
        bool32 word = index < ARRAY_COUNT(WORDS);

        value = 1.5;
        CHECK(!word || string_to_f64(string_from_terminated(WORDS[index]), &value));
        error_code_set(ERROR_CODE_NONE);
        if (word) {
            json_write_array_start(&writer);
        } else {
            json_write_object_start(&writer);
        }
        json_write_f64(&writer, value);
        CHECK(error_code_get() == (word ? ERROR_CODE_NUMBER_OUT_OF_RANGE : ERROR_CODE_ARGUMENT_INVALID));
        json_write_f64(&writer, 1.5);
        error_code_set(ERROR_CODE_NONE);
        CHECK((json_writer_end(&writer).data == NULL) && (memory.used == 0));
        CHECK(error_code_get() == (word ? ERROR_CODE_NUMBER_OUT_OF_RANGE : ERROR_CODE_ARGUMENT_INVALID));
    }
    return TRUE;
}

/* Writes a number text: `head`, then the digit 0 `zeros` times, then `tail`. Gives the text. */
static string test_make_long_number(char* bytes, const char* head, usize zeros, const char* tail) {
    string first = string_from_terminated(head);
    string last = string_from_terminated(tail);

    memory_copy(bytes, first.data, first.size);
    memory_fill(bytes + first.size, '0', zeros);
    memory_copy(bytes + first.size + zeros, last.data, last.size);
    return string_make(bytes, first.size + zeros + last.size);
}

/* Makes sure that a number text gives the value 1 as an `i64` and as a `u64`, or the failure for each. */
static bool32 test_long_number_is(string text, bool32 passes) {
    static test_block block;
    json_document document = test_parse(&block, text);
    i64 signed_result = 77;
    u64 unsigned_result = 77;

    CHECK((document.values.data != NULL) && (document.values.size == 1));
    error_code_set(ERROR_CODE_NONE);
    if (passes) {
        CHECK(json_number_to_i64(document, 0, &signed_result) && (signed_result == 1));
        CHECK(json_number_to_u64(document, 0, &unsigned_result) && (unsigned_result == 1));
        CHECK(error_code_get() == ERROR_CODE_NONE);
    } else {
        CHECK(!json_number_to_i64(document, 0, &signed_result) && (signed_result == 77));
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
        error_code_set(ERROR_CODE_NONE);
        CHECK(!json_number_to_u64(document, 0, &unsigned_result) && (unsigned_result == 77));
        CHECK(error_code_get() == ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    return TRUE;
}

/* An exponent of eight digits decides the value of a number text that has that many digits. */
static bool32 test_long_numbers_check(void) {
    static char bytes[TEST_LONG_DIGITS + 32];

    CHECK(test_long_number_is(test_make_long_number(bytes, "1", TEST_LONG_DIGITS, "e-10000000"), TRUE));
    CHECK(test_long_number_is(test_make_long_number(bytes, "0.", TEST_LONG_DIGITS - 1, "1e10000000"), TRUE));
    CHECK(test_long_number_is(test_make_long_number(bytes, "1", TEST_LONG_DIGITS / 10, "e-10000000"), FALSE));
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Defects and failures
 * ------------------------------------------------------------------------------------------ */

static bool32 test_defects_check(void) {
    static char deep[(JSON_NESTING_MAX + 1) * 2];

    CHECK(test_defect_is(STRING_LITERAL(""), JSON_DEFECT_END_UNEXPECTED, 0));
    CHECK(test_defect_is(STRING_LITERAL(" \n"), JSON_DEFECT_END_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("{"), JSON_DEFECT_END_UNEXPECTED, 1));
    CHECK(test_defect_is(STRING_LITERAL("[1,"), JSON_DEFECT_END_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("{\"a\""), JSON_DEFECT_END_UNEXPECTED, 4));
    CHECK(test_defect_is(STRING_LITERAL("[1,]"), JSON_DEFECT_CHARACTER_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("[1 2]"), JSON_DEFECT_CHARACTER_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("[1}"), JSON_DEFECT_CHARACTER_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("{\"a\" 1}"), JSON_DEFECT_CHARACTER_UNEXPECTED, 5));
    CHECK(test_defect_is(STRING_LITERAL("{\"a\":}"), JSON_DEFECT_CHARACTER_UNEXPECTED, 5));
    CHECK(test_defect_is(STRING_LITERAL("{\"a\":1,}"), JSON_DEFECT_CHARACTER_UNEXPECTED, 7));
    CHECK(test_defect_is(STRING_LITERAL("{1:2}"), JSON_DEFECT_CHARACTER_UNEXPECTED, 1));
    CHECK(test_defect_is(STRING_LITERAL("{\"a\":1]"), JSON_DEFECT_CHARACTER_UNEXPECTED, 6));
    CHECK(test_defect_is(STRING_LITERAL("1 2"), JSON_DEFECT_CHARACTER_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("{} x"), JSON_DEFECT_CHARACTER_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("+1"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));
    CHECK(test_defect_is(STRING_LITERAL("'a'"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));
    CHECK(test_defect_is(STRING_LITERAL("\xef\xbb\xbf{}"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));
    CHECK(test_defect_is(string_make("[1]\0", 4), JSON_DEFECT_CHARACTER_UNEXPECTED, 3));
    CHECK(test_defect_is(string_make("[\0]", 3), JSON_DEFECT_CHARACTER_UNEXPECTED, 1));
    CHECK(test_defect_is(string_make("[1\0", 3), JSON_DEFECT_CHARACTER_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("// x\n1"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));
    CHECK(test_defect_is(STRING_LITERAL("tru"), JSON_DEFECT_END_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("trux"), JSON_DEFECT_CHARACTER_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("truex"), JSON_DEFECT_CHARACTER_UNEXPECTED, 4));
    CHECK(test_defect_is(STRING_LITERAL("nul"), JSON_DEFECT_END_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("False"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));

    CHECK(test_defect_is(STRING_LITERAL("01"), JSON_DEFECT_NUMBER_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("-01"), JSON_DEFECT_NUMBER_INVALID, 2));
    CHECK(test_defect_is(STRING_LITERAL("-"), JSON_DEFECT_END_UNEXPECTED, 1));
    CHECK(test_defect_is(STRING_LITERAL("-a"), JSON_DEFECT_NUMBER_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("1."), JSON_DEFECT_END_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("1.e1"), JSON_DEFECT_NUMBER_INVALID, 2));
    CHECK(test_defect_is(STRING_LITERAL(".5"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));
    CHECK(test_defect_is(STRING_LITERAL("1e"), JSON_DEFECT_END_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("1e+"), JSON_DEFECT_END_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("1e+x"), JSON_DEFECT_NUMBER_INVALID, 3));
    CHECK(test_defect_is(STRING_LITERAL("1x"), JSON_DEFECT_CHARACTER_UNEXPECTED, 1));

    CHECK(test_defect_is(STRING_LITERAL("\"a"), JSON_DEFECT_END_UNEXPECTED, 2));
    CHECK(test_defect_is(STRING_LITERAL("\"a\\"), JSON_DEFECT_END_UNEXPECTED, 3));
    CHECK(test_defect_is(STRING_LITERAL("\"\\x\""), JSON_DEFECT_ESCAPE_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"ab\\U0041\""), JSON_DEFECT_ESCAPE_INVALID, 3));
    CHECK(test_defect_is(STRING_LITERAL("\"\\u12g4\""), JSON_DEFECT_ESCAPE_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\\u12"), JSON_DEFECT_END_UNEXPECTED, 5));
    CHECK(test_defect_is(STRING_LITERAL("\"a\x01\""), JSON_DEFECT_CONTROL_CHARACTER, 2));
    CHECK(test_defect_is(STRING_LITERAL("\"a\tb\""), JSON_DEFECT_CONTROL_CHARACTER, 2));
    CHECK(test_defect_is(STRING_LITERAL("\"a\nb\""), JSON_DEFECT_CONTROL_CHARACTER, 2));
    CHECK(test_defect_is(string_make("\"\0\"", 3), JSON_DEFECT_CONTROL_CHARACTER, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xff\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"a\x80\""), JSON_DEFECT_UTF8_INVALID, 2));
    CHECK(test_defect_is(STRING_LITERAL("\"\xc0\xaf\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xe0\x9f\xbf\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xed\xa0\x80\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xf0\x8f\xbf\xbf\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xf4\x90\x80\x80\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xf5\x80\x80\x80\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xe4\xb8\""), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\"\xe4\xb8"), JSON_DEFECT_UTF8_INVALID, 1));
    CHECK(test_defect_is(STRING_LITERAL("\xc3\xa9"), JSON_DEFECT_CHARACTER_UNEXPECTED, 0));

    /* The deepest correct nesting, and one level more. */
    memory_fill(deep, '[', JSON_NESTING_MAX);
    memory_fill(deep + JSON_NESTING_MAX, ']', JSON_NESTING_MAX);
    CHECK(json_parse_size(string_make(deep, JSON_NESTING_MAX * 2)) == (JSON_NESTING_MAX * sizeof(json_value)));
    memory_fill(deep, '[', JSON_NESTING_MAX + 1);
    memory_fill(deep + JSON_NESTING_MAX + 1, ']', JSON_NESTING_MAX + 1);
    CHECK(test_defect_is(string_make(deep, sizeof(deep)), JSON_DEFECT_NESTING_TOO_DEEP, JSON_NESTING_MAX));
    deep[JSON_NESTING_MAX] = '{';
    CHECK(test_defect_is(string_make(deep, sizeof(deep)), JSON_DEFECT_NESTING_TOO_DEEP, JSON_NESTING_MAX));
    return TRUE;
}

static bool32 test_failures_check(void) {
    static test_block block;
    string text = STRING_LITERAL("[1, 2]");
    usize total = json_parse_size(text);

    CHECK(total == (3 * sizeof(json_value)));
    memory_fill(block.bytes, TEST_GUARD, sizeof(block.bytes));

    error_code_set(ERROR_CODE_NONE);
    CHECK(json_parse_size(string_make(NULL, 1)) == JSON_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_parse_failure_is(json_parse(SPAN_FROM_ARRAY(block.bytes), string_make(NULL, 1)),
                                ERROR_CODE_ARGUMENT_INVALID, &block));

    /* An empty text with no data has a defect, and it is not a failure. */
    CHECK(test_defect_is(string_make(NULL, 0), JSON_DEFECT_END_UNEXPECTED, 0));

#if PLATFORM_POINTER_BITS > 32
    /* The functions do not read a text that is too large. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_parse_size(string_make(text.data, (usize)JSON_TEXT_SIZE_MAX + 1u)) == JSON_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_INPUT_TOO_LARGE);
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_parse_failure_is(
        json_parse(SPAN_FROM_ARRAY(block.bytes), string_make(text.data, (usize)JSON_TEXT_SIZE_MAX + 1u)),
        ERROR_CODE_INPUT_TOO_LARGE, &block));
#endif

    error_code_set(ERROR_CODE_NONE);
    CHECK(test_parse_failure_is(json_parse(memory_make_span(NULL, total), text), ERROR_CODE_ARGUMENT_INVALID, &block));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_parse_failure_is(json_parse(memory_make_span(block.bytes, total - 1), text), ERROR_CODE_SPAN_TOO_SMALL,
                                &block));
    error_code_set(ERROR_CODE_NONE);
    CHECK(test_parse_failure_is(json_parse(memory_make_span(block.bytes, 0), text), ERROR_CODE_SPAN_TOO_SMALL, &block));
    for (usize offset = 1; offset < COMPILER_ALIGN_OF(json_value); offset += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(test_parse_failure_is(json_parse(memory_make_span(block.bytes + offset, total), text),
                                    ERROR_CODE_SPAN_MISALIGNED, &block));
    }
    return TRUE;
}

static bool32 test_overlap_check(void) {
    static test_block block;
    usize total;
    string text;
    json_document document;

    /* The text is at the start of the block. */
    memory_copy(block.bytes, "[1, 2]", 6);
    text = string_make((const char*)block.bytes, 6);
    total = json_parse_size(text);
    error_code_set(ERROR_CODE_NONE);
    document = json_parse(memory_make_span(block.bytes, total), text);
    CHECK((document.values.data == NULL) && (error_code_get() == ERROR_CODE_SPAN_OVERLAP));
    CHECK(memory_match(block.bytes, "[1, 2]", 6));

    /* A destination directly after the text does not overlap it. */
    document = json_parse(memory_make_span(block.values + 1, total), text);
    CHECK((document.values.data != NULL) && (document.values.size == 3));
    CHECK(memory_match(block.bytes, "[1, 2]", 6));
    return TRUE;
}

static bool32 test_arena_failures_check(void) {
    static u8 block[256];
    static const char TEXT[] = "[\"a\\n\", 1]";
    const usize FREE_START = 32;
    const usize FREE_END = 192;
    json_document document;
    test_decoded decoded;
    arena memory = arena_make(memory_make_span(block, FREE_END));

    memory.used = FREE_START;
    document.text = string_make(NULL, 1);
    CHECK(test_arena_failure_is(test_parse_call, &document, &memory, ERROR_CODE_ARGUMENT_INVALID));
#if PLATFORM_POINTER_BITS > 32
    document.text = string_make(TEXT, (usize)JSON_TEXT_SIZE_MAX + 1u);
    CHECK(test_arena_failure_is(test_parse_call, &document, &memory, ERROR_CODE_INPUT_TOO_LARGE));
#endif

    /* Each position of the text near the free bytes. The characters of the string value are the three bytes after the
     * first two. The decode does not read the other bytes of the text, thus only these three must not be free. */
    for (usize start = 0; start < (sizeof(block) - sizeof(TEXT)); start += 1) {
        usize size = sizeof(TEXT) - 1;
        arena other = test_arena_make(0, 256, FALSE);
        bool32 string_overlaps = ((start + 5) > FREE_START) && ((start + 2) < FREE_END);
        string text;

        memory_fill(block, TEST_GUARD, sizeof(block));
        memory_copy(block + start, TEXT, size);
        document.text = string_make((const char*)block + start, size);
        memory.used = FREE_START;
        if (((start + size) > FREE_START) && (start < FREE_END)) {
            CHECK(test_arena_failure_is(test_parse_call, &document, &memory, ERROR_CODE_SPAN_OVERLAP));
        } else {
            CHECK(json_parse_in_arena(&memory, document.text).values.size == 3);
            memory.used = FREE_START;
        }
        CHECK(memory_match(block + start, TEXT, size));
        decoded.document = json_parse_in_arena(&other, document.text);
        CHECK(decoded.document.values.size == 3);
        decoded.value = 1;
        decoded.expected = STRING_LITERAL("a\n");
        if (string_overlaps) {
            CHECK(test_arena_failure_is(test_decode_call, &decoded, &memory, ERROR_CODE_SPAN_OVERLAP));
        } else {
            text = json_string_decode_in_arena(&memory, decoded.document, 1);
            CHECK(string_match(text, decoded.expected) && (memory.used == (FREE_START + 2)));
        }
        CHECK(memory_match(block + start + 2, TEXT + 2, 3));

        /* A value that is not a string, and an index with no value. */
        memory.used = FREE_START;
        decoded.value = 2;
        CHECK(test_arena_failure_is(test_decode_call, &decoded, &memory, ERROR_CODE_ARGUMENT_INVALID));
        decoded.value = JSON_VALUE_NONE;
        CHECK(test_arena_failure_is(test_decode_call, &decoded, &memory, ERROR_CODE_ARGUMENT_INVALID));
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * The writer
 * ------------------------------------------------------------------------------------------ */

static bool32 test_writer_check(void) {
    static u8 storage[TEST_ARENA_SIZE];
    static test_block block;
    arena memory = arena_make(SPAN_FROM_ARRAY(storage));
    json_writer writer = json_writer_start(&memory);
    string expected = STRING_LITERAL(
        "{\"a\":[1,-2,true,false,null,\"s\",-9223372036854775808,18446744073709551615],"
        "\"b\":{},\"c\":[],\"\\\"q\\\"\":\"a\\u0001\\n\\t\\\\\\\"/\\u001f\\b\\f\\r\x7f\","
        "\"utf\":\"\xc3\xa9\xef\xbf\xbd"
        "b\xef\xbf\xbd\xef\xbf\xbd\","
        "\"raw\": {\"r\": [1]} ,\"empty\":\"\"}");
    string text;
    json_document document;

    CHECK(arena_get_mark(&memory) == 0);
    json_write_object_start(&writer);
    json_write_name(&writer, STRING_LITERAL("a"));
    json_write_array_start(&writer);
    json_write_i64(&writer, 1);
    json_write_i64(&writer, -2);
    json_write_bool(&writer, TRUE);
    json_write_bool(&writer, FALSE);
    json_write_null(&writer);
    json_write_string(&writer, STRING_LITERAL("s"));
    json_write_i64(&writer, I64_MIN);
    json_write_u64(&writer, U64_MAX);
    json_write_array_end(&writer);
    json_write_name(&writer, STRING_LITERAL("b"));
    json_write_object_start(&writer);
    json_write_object_end(&writer);
    json_write_name(&writer, STRING_LITERAL("c"));
    json_write_array_start(&writer);
    json_write_array_end(&writer);
    json_write_name(&writer, STRING_LITERAL("\"q\""));
    json_write_string(&writer, STRING_LITERAL("a\x01\n\t\\\"/\x1f\b\f\r\x7f"));
    json_write_name(&writer, STRING_LITERAL("utf"));
    json_write_string(&writer, STRING_LITERAL("\xc3\xa9\xff"
                                              "b\xe4\xb8"));
    json_write_name(&writer, STRING_LITERAL("raw"));
    json_write_raw(&writer, STRING_LITERAL(" {\"r\": [1]} "));
    json_write_name(&writer, STRING_LITERAL("empty"));
    json_write_string(&writer, string_make(NULL, 0));
    json_write_object_end(&writer);
    text = json_writer_end(&writer);

    CHECK(text.data == (const char*)storage);
    CHECK(string_match(text, expected));
    CHECK(arena_get_mark(&memory) == text.size);
    document = test_parse(&block, text);
    CHECK((document.values.data != NULL) && (document.defect == JSON_DEFECT_NONE));

    /* A root value of each kind. */
    arena_reset(&memory, 0);
    writer = json_writer_start(&memory);
    json_write_string(&writer, STRING_LITERAL("x"));
    CHECK(string_match(json_writer_end(&writer), STRING_LITERAL("\"x\"")));
    writer = json_writer_start(&memory);
    json_write_u64(&writer, 0);
    CHECK(string_match(json_writer_end(&writer), STRING_LITERAL("0")));
    writer = json_writer_start(&memory);
    json_write_raw(&writer, STRING_LITERAL("null"));
    CHECK(string_match(json_writer_end(&writer), STRING_LITERAL("null")));
    return TRUE;
}

/* Makes sure that a writer failed with a code, and that the arena has its first mark. */
static bool32 test_writer_failure_is(json_writer* writer, const arena* memory, usize mark, error_code code) {
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_writer_end(writer).data == NULL);
    CHECK(error_code_get() == code);
    CHECK(writer->failure == code);
    return arena_get_mark(memory) == mark;
}

static bool32 test_writer_failures_check(void) {
    static u8 block[TEST_ARENA_SIZE];
    arena memory = arena_make(SPAN_FROM_ARRAY(block));
    json_writer writer;
    usize mark;
    usize size;

    error_code_set(ERROR_CODE_NONE);
    writer = json_writer_start(NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    json_write_null(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, 0, ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_writer_end(NULL).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    /* The writer starts at the mark of the arena, and a failure gives back only its own bytes. */
    CHECK(arena_allocate(&memory, 3, 1) != NULL);
    mark = arena_get_mark(&memory);

    writer = json_writer_start(&memory);
    error_code_set(ERROR_CODE_NONE);
    CHECK(json_writer_end(&writer).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    /* A value in an object needs a name. */
    writer = json_writer_start(&memory);
    json_write_object_start(&writer);
    json_write_i64(&writer, 1);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* A name needs an object, and one name waits for one value. */
    writer = json_writer_start(&memory);
    json_write_name(&writer, STRING_LITERAL("a"));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_array_start(&writer);
    json_write_name(&writer, STRING_LITERAL("a"));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_object_start(&writer);
    json_write_name(&writer, STRING_LITERAL("a"));
    json_write_name(&writer, STRING_LITERAL("b"));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_object_start(&writer);
    json_write_name(&writer, STRING_LITERAL("a"));
    json_write_object_end(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_object_start(&writer);
    json_write_name(&writer, string_make(NULL, 1));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* One root value, and each array or object ends with its own call. */
    writer = json_writer_start(&memory);
    json_write_null(&writer);
    json_write_null(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_array_start(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_array_start(&writer);
    json_write_object_end(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_object_start(&writer);
    json_write_array_end(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_array_end(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_string(&writer, string_make(NULL, 1));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* A raw value must be one correct value. */
    writer = json_writer_start(&memory);
    json_write_raw(&writer, STRING_LITERAL("[1,]"));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_raw(&writer, STRING_LITERAL("1 2"));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    json_write_raw(&writer, string_make(NULL, 1));
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* The deepest nesting, and one level more. */
    writer = json_writer_start(&memory);
    for (usize level = 0; level < JSON_NESTING_MAX; level += 1) {
        json_write_array_start(&writer);
    }
    CHECK(writer.failure == ERROR_CODE_NONE);
    json_write_object_start(&writer);
    CHECK(writer.failure == ERROR_CODE_ARGUMENT_INVALID);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* The levels of a raw value count from the level of the writer. */
    writer = json_writer_start(&memory);
    for (usize level = 0; level < (JSON_NESTING_MAX - 1); level += 1) {
        json_write_array_start(&writer);
    }
    json_write_raw(&writer, STRING_LITERAL("[1]"));
    json_write_raw(&writer, STRING_LITERAL(" {\"a\": 2} "));
    CHECK(writer.failure == ERROR_CODE_NONE);
    json_write_raw(&writer, STRING_LITERAL("[[]]"));
    CHECK(writer.failure == ERROR_CODE_ARGUMENT_INVALID);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));
    writer = json_writer_start(&memory);
    for (usize level = 0; level < JSON_NESTING_MAX; level += 1) {
        json_write_array_start(&writer);
    }
    json_write_raw(&writer, STRING_LITERAL("3"));
    CHECK(writer.failure == ERROR_CODE_NONE);
    json_write_raw(&writer, STRING_LITERAL("{}"));
    CHECK(writer.failure == ERROR_CODE_ARGUMENT_INVALID);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* A different part of the arena between two writes. */
    writer = json_writer_start(&memory);
    json_write_array_start(&writer);
    CHECK(arena_allocate(&memory, 1, 1) != NULL);
    json_write_null(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* The writer ignores each write after the failure. */
    writer = json_writer_start(&memory);
    json_write_name(&writer, STRING_LITERAL("a"));
    json_write_array_start(&writer);
    json_write_null(&writer);
    json_write_array_end(&writer);
    CHECK(test_writer_failure_is(&writer, &memory, mark, ERROR_CODE_ARGUMENT_INVALID));

    /* An arena that is one byte too small. */
    memory = arena_make(SPAN_FROM_ARRAY(block));
    writer = json_writer_start(&memory);
    json_write_array_start(&writer);
    json_write_string(&writer, STRING_LITERAL("a\n\x01"));
    json_write_i64(&writer, -5);
    json_write_array_end(&writer);
    size = json_writer_end(&writer).size;
    CHECK(size == 16);
    for (usize limit = 0; limit <= size; limit += 1) {
        string text;

        memory = arena_make(memory_make_span(block, limit));
        writer = json_writer_start(&memory);
        json_write_array_start(&writer);
        json_write_string(&writer, STRING_LITERAL("a\n\x01"));
        json_write_i64(&writer, -5);
        json_write_array_end(&writer);
        if (limit < size) {
            CHECK(test_writer_failure_is(&writer, &memory, 0, ERROR_CODE_ARENA_FULL));
        } else {
            text = json_writer_end(&writer);
            CHECK(string_match(text, STRING_LITERAL("[\"a\\n\\u0001\",-5]")));
        }
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Fuzzer tests
 * ------------------------------------------------------------------------------------------ */

/* The reference parse: a recursive examination with the rules of the documentation. */
typedef struct test_reference_parser {
    const u8* bytes;
    usize size;
    usize position;
    usize count;
    json_defect defect;
    usize defect_position;
} test_reference_parser;

static bool32 test_reference_fail(test_reference_parser* reference, json_defect defect, usize position) {
    reference->defect = defect;
    reference->defect_position = position;
    return FALSE;
}

static void test_reference_space_skip(test_reference_parser* reference) {
    while (reference->position < reference->size) {
        u8 byte = reference->bytes[reference->position];

        if ((byte != ' ') && (byte != '\t') && (byte != '\n') && (byte != '\r')) {
            return;
        }
        reference->position += 1;
    }
}

/* Gives TRUE if a byte is at the position. Records `END_UNEXPECTED` if not. */
static bool32 test_reference_more(test_reference_parser* reference) {
    if (reference->position == reference->size) {
        return test_reference_fail(reference, JSON_DEFECT_END_UNEXPECTED, reference->size);
    }
    return TRUE;
}

static bool32 test_reference_character(test_reference_parser* reference) {
    usize at = reference->position;
    u8 first = reference->bytes[at];
    static const u32 MINIMUM[] = {0, 0, 0x80u, 0x800u, 0x10000u};
    usize size;
    u32 code_point;

    if (first >= 0xF8u) {
        return test_reference_fail(reference, JSON_DEFECT_UTF8_INVALID, at);
    }
    size = (first >= 0xF0u) ? 4 : ((first >= 0xE0u) ? 3 : ((first >= 0xC0u) ? 2 : 0));
    if ((size == 0) || ((at + size) > reference->size)) {
        return test_reference_fail(reference, JSON_DEFECT_UTF8_INVALID, at);
    }
    code_point = first & (0x7Fu >> size);
    for (usize index = 1; index < size; index += 1) {
        u8 next = reference->bytes[at + index];

        if ((next & 0xC0u) != 0x80u) {
            return test_reference_fail(reference, JSON_DEFECT_UTF8_INVALID, at);
        }
        code_point = (code_point << 6) | (next & 0x3Fu);
    }
    if ((code_point < MINIMUM[size]) || ((code_point >= 0xD800u) && (code_point <= 0xDFFFu)) ||
        (code_point > 0x10FFFFu)) {
        return test_reference_fail(reference, JSON_DEFECT_UTF8_INVALID, at);
    }
    reference->position += size;
    return TRUE;
}

static bool32 test_reference_is_hex(u8 byte) {
    return ((byte >= '0') && (byte <= '9')) || ((byte >= 'a') && (byte <= 'f')) || ((byte >= 'A') && (byte <= 'F'));
}

static bool32 test_reference_string(test_reference_parser* reference) {
    static const char SIMPLE[] = "\"\\/bfnrt";

    reference->position += 1;
    for (;;) {
        usize at = reference->position;
        u8 byte;

        if (!test_reference_more(reference)) {
            return FALSE;
        }
        byte = reference->bytes[at];
        if (byte == '"') {
            reference->position += 1;
            return TRUE;
        }
        if (byte == '\\') {
            u8 kind;
            bool32 known = FALSE;

            if ((at + 1) == reference->size) {
                return test_reference_fail(reference, JSON_DEFECT_END_UNEXPECTED, reference->size);
            }
            kind = reference->bytes[at + 1];
            for (usize index = 0; index < (sizeof(SIMPLE) - 1); index += 1) {
                known = known || (kind == (u8)SIMPLE[index]);
            }
            if (known) {
                reference->position += 2;
            } else if (kind == 'u') {
                for (usize digit = 2; digit < 6; digit += 1) {
                    if ((at + digit) == reference->size) {
                        return test_reference_fail(reference, JSON_DEFECT_END_UNEXPECTED, reference->size);
                    }
                    if (!test_reference_is_hex(reference->bytes[at + digit])) {
                        return test_reference_fail(reference, JSON_DEFECT_ESCAPE_INVALID, at);
                    }
                }
                reference->position += 6;
            } else {
                return test_reference_fail(reference, JSON_DEFECT_ESCAPE_INVALID, at);
            }
        } else if (byte < 0x20u) {
            return test_reference_fail(reference, JSON_DEFECT_CONTROL_CHARACTER, at);
        } else if (byte < 0x80u) {
            reference->position += 1;
        } else if (!test_reference_character(reference)) {
            return FALSE;
        }
    }
}

static bool32 test_reference_digits(test_reference_parser* reference) {
    if (!test_reference_more(reference)) {
        return FALSE;
    }
    if ((reference->bytes[reference->position] < '0') || (reference->bytes[reference->position] > '9')) {
        return test_reference_fail(reference, JSON_DEFECT_NUMBER_INVALID, reference->position);
    }
    while ((reference->position < reference->size) && (reference->bytes[reference->position] >= '0') &&
           (reference->bytes[reference->position] <= '9')) {
        reference->position += 1;
    }
    return TRUE;
}

static bool32 test_reference_number(test_reference_parser* reference) {
    usize first;

    if (reference->bytes[reference->position] == '-') {
        reference->position += 1;
    }
    first = reference->position;
    if (!test_reference_digits(reference)) {
        return FALSE;
    }
    if ((reference->bytes[first] == '0') && (reference->position > (first + 1))) {
        return test_reference_fail(reference, JSON_DEFECT_NUMBER_INVALID, first + 1);
    }
    if ((reference->position < reference->size) && (reference->bytes[reference->position] == '.')) {
        reference->position += 1;
        if (!test_reference_digits(reference)) {
            return FALSE;
        }
    }
    if ((reference->position < reference->size) &&
        ((reference->bytes[reference->position] == 'e') || (reference->bytes[reference->position] == 'E'))) {
        reference->position += 1;
        if ((reference->position < reference->size) &&
            ((reference->bytes[reference->position] == '+') || (reference->bytes[reference->position] == '-'))) {
            reference->position += 1;
        }
        if (!test_reference_digits(reference)) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_reference_word(test_reference_parser* reference, const char* word) {
    for (usize index = 0; word[index] != '\0'; index += 1) {
        if (!test_reference_more(reference)) {
            return FALSE;
        }
        if (reference->bytes[reference->position] != (u8)word[index]) {
            return test_reference_fail(reference, JSON_DEFECT_CHARACTER_UNEXPECTED, reference->position);
        }
        reference->position += 1;
    }
    return TRUE;
}

static bool32 test_reference_value(test_reference_parser* reference, usize depth);

static bool32 test_reference_list(test_reference_parser* reference, usize depth, bool32 object) {
    u8 close = object ? '}' : ']';

    if (depth == JSON_NESTING_MAX) {
        return test_reference_fail(reference, JSON_DEFECT_NESTING_TOO_DEEP, reference->position);
    }
    reference->count += 1;
    reference->position += 1;
    test_reference_space_skip(reference);
    if (!test_reference_more(reference)) {
        return FALSE;
    }
    if (reference->bytes[reference->position] == close) {
        reference->position += 1;
        return TRUE;
    }
    for (;;) {
        if (object) {
            test_reference_space_skip(reference);
            if (!test_reference_more(reference)) {
                return FALSE;
            }
            if (reference->bytes[reference->position] != '"') {
                return test_reference_fail(reference, JSON_DEFECT_CHARACTER_UNEXPECTED, reference->position);
            }
            if (!test_reference_string(reference)) {
                return FALSE;
            }
            reference->count += 1;
            test_reference_space_skip(reference);
            if (!test_reference_more(reference)) {
                return FALSE;
            }
            if (reference->bytes[reference->position] != ':') {
                return test_reference_fail(reference, JSON_DEFECT_CHARACTER_UNEXPECTED, reference->position);
            }
            reference->position += 1;
        }
        if (!test_reference_value(reference, depth + 1)) {
            return FALSE;
        }
        test_reference_space_skip(reference);
        if (!test_reference_more(reference)) {
            return FALSE;
        }
        if (reference->bytes[reference->position] == close) {
            reference->position += 1;
            return TRUE;
        }
        if (reference->bytes[reference->position] != ',') {
            return test_reference_fail(reference, JSON_DEFECT_CHARACTER_UNEXPECTED, reference->position);
        }
        reference->position += 1;
    }
}

static bool32 test_reference_value(test_reference_parser* reference, usize depth) {
    u8 byte;

    test_reference_space_skip(reference);
    if (!test_reference_more(reference)) {
        return FALSE;
    }
    byte = reference->bytes[reference->position];
    if ((byte == '[') || (byte == '{')) {
        return test_reference_list(reference, depth, byte == '{');
    }
    reference->count += 1;
    if (byte == '"') {
        return test_reference_string(reference);
    }
    if ((byte == '-') || ((byte >= '0') && (byte <= '9'))) {
        return test_reference_number(reference);
    }
    if (byte == 't') {
        return test_reference_word(reference, "true");
    }
    if (byte == 'f') {
        return test_reference_word(reference, "false");
    }
    if (byte == 'n') {
        return test_reference_word(reference, "null");
    }
    return test_reference_fail(reference, JSON_DEFECT_CHARACTER_UNEXPECTED, reference->position);
}

static void test_reference_parse(test_reference_parser* reference, string text) {
    reference->bytes = (const u8*)text.data;
    reference->size = text.size;
    reference->position = 0;
    reference->count = 0;
    reference->defect = JSON_DEFECT_NONE;
    reference->defect_position = 0;
    if (!test_reference_value(reference, 0)) {
        return;
    }
    test_reference_space_skip(reference);
    if (reference->position != reference->size) {
        test_reference_fail(reference, JSON_DEFECT_CHARACTER_UNEXPECTED, reference->position);
    }
}

/* Adds a random part to a text: a frequent token of the grammar, or one random byte. */
static usize test_random_part(u32* state, char* text, usize size) {
    static const char* const PARTS[] = {
        "{",       "}",           "[",
        "]",       ",",           ":",
        "\"a\"",   "\"\\u00e9\"", "1",
        "-0.5e+3", "true",        "null",
        "false",   " ",           "\"\\ud83d\\ude00\"",
        "0",       "\"\\",        "\"\xc3\xa9\"",
        "12",      "\"x",         "[[",
        "]]",      "{\"k\":",     "e5",
    };
    static const u8 BYTES[] = {'{', '}', '[', ']',  ',',   ':',   '"',   '\\',  '0',   '1',   '9',   '-',  '+',
                               '.', 'e', 'E', 't',  'r',   'u',   'n',   'l',   'f',   'a',   's',   ' ',  '\n',
                               'x', 'b', '/', 0x00, 0x1Fu, 0x80u, 0xC3u, 0xA9u, 0xEDu, 0xA0u, 0xF0u, 0x9Fu};
    u32 choice = test_random_next(state) % 4;

    if (choice != 0) {
        const char* part = PARTS[test_random_next(state) % ARRAY_COUNT(PARTS)];
        usize length = 0;

        while (part[length] != '\0') {
            text[size + length] = part[length];
            length += 1;
        }
        return size + length;
    }
    text[size] = (char)BYTES[test_random_next(state) % ARRAY_COUNT(BYTES)];
    return size + 1;
}

static bool32 test_fuzz_reference_check(void) {
    static test_block block;
    static char text[TEST_FUZZ_PARTS * 16];
    u32 state = 0x2545F491u;
    usize passed = 0;

    for (usize round = 0; round < TEST_FUZZ_CASES; round += 1) {
        usize parts = test_random_next(&state) % (TEST_FUZZ_PARTS + 1);
        usize size = 0;
        test_reference_parser reference;
        json_document document;
        usize total;

        for (usize part = 0; part < parts; part += 1) {
            size = test_random_part(&state, text, size);
        }
        test_reference_parse(&reference, string_make(text, size));
        total = json_parse_size(string_make(text, size));
        document = json_parse(memory_make_span(block.bytes, total), string_make(text, size));

        CHECK(document.values.data != NULL);
        CHECK(document.defect == reference.defect);
        CHECK(document.defect_position == reference.defect_position);
        if (reference.defect == JSON_DEFECT_NONE) {
            CHECK(document.values.size == reference.count);
            CHECK(total == (reference.count * sizeof(json_value)));
            CHECK(document.values.data[0].size <= size);
            error_code_set(ERROR_CODE_NONE);
            CHECK(json_parse(memory_make_span(block.bytes, total - 1), string_make(text, size)).values.data == NULL);
            CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
            passed += 1;
            CHECK(test_parse(&block, string_make(text, size)).values.data != NULL);
        } else {
            CHECK(total == 0);
            CHECK(test_arena_defect_is(string_make(text, size), reference.defect, reference.defect_position,
                                       test_random_next(&state) % 4));
        }
    }

    /* The parts must give enough correct texts for the comparison of the values. */
    return passed > (TEST_FUZZ_CASES / 100);
}

/* One value that the round-trip test wrote, in the sequence of the writes. */
typedef struct test_written {
    json_kind kind;
    u32 count;
    bool32 is_signed;
    u64 number;
    char text[TEST_STRING_CHARACTERS * 4];
    usize text_size;
} test_written;

typedef struct test_tree {
    u32* state;
    json_writer* writer;
    test_written written[TEST_VALUES_MAX];
    usize count;
} test_tree;

static test_written* test_tree_add(test_tree* tree, json_kind kind) {
    test_written* item = &tree->written[tree->count];

    memory_zero(item, sizeof(*item));
    item->kind = kind;
    tree->count += 1;
    return item;
}

/* Writes a random string with the writer, and records its characters. */
static void test_tree_string(test_tree* tree, bool32 name) {
    static const u32 CODE_POINTS[] = {'a', '"', '\\', '/', 0x01, 0x1F, '\n', 0x7F, 0xE9, 0x4E2D, 0x1F600};
    test_written* item = test_tree_add(tree, JSON_KIND_STRING);
    usize characters = test_random_next(tree->state) % (TEST_STRING_CHARACTERS + 1);

    for (usize index = 0; index < characters; index += 1) {
        u32 code_point = CODE_POINTS[test_random_next(tree->state) % ARRAY_COUNT(CODE_POINTS)];
        u8* output = (u8*)item->text + item->text_size;

        if (code_point < 0x80u) {
            output[0] = (u8)code_point;
            item->text_size += 1;
        } else if (code_point < 0x800u) {
            output[0] = (u8)(0xC0u | (code_point >> 6));
            output[1] = (u8)(0x80u | (code_point & 0x3Fu));
            item->text_size += 2;
        } else if (code_point < 0x10000u) {
            output[0] = (u8)(0xE0u | (code_point >> 12));
            output[1] = (u8)(0x80u | ((code_point >> 6) & 0x3Fu));
            output[2] = (u8)(0x80u | (code_point & 0x3Fu));
            item->text_size += 3;
        } else {
            output[0] = (u8)(0xF0u | (code_point >> 18));
            output[1] = (u8)(0x80u | ((code_point >> 12) & 0x3Fu));
            output[2] = (u8)(0x80u | ((code_point >> 6) & 0x3Fu));
            output[3] = (u8)(0x80u | (code_point & 0x3Fu));
            item->text_size += 4;
        }
    }
    if (name) {
        json_write_name(tree->writer, string_make(item->text, item->text_size));
    } else {
        json_write_string(tree->writer, string_make(item->text, item->text_size));
    }
}

static void test_tree_value(test_tree* tree, usize depth) {
    u32 choice = test_random_next(tree->state) % ((depth < TEST_TREE_DEPTH) ? 8 : 6);
    test_written* item;

    if (choice == 0) {
        item = test_tree_add(tree, JSON_KIND_NUMBER);
        item->is_signed = TRUE;
        item->number = test_random_u64(tree->state);
        if ((test_random_next(tree->state) % 4) == 0) {
            item->number >>= (test_random_next(tree->state) % 64);
        }
        json_write_i64(tree->writer, (item->number >= ((u64)1 << 63))
                                         ? ((i64)(item->number - ((u64)1 << 63)) - I64_MAX - 1)
                                         : (i64)item->number);
    } else if (choice == 1) {
        item = test_tree_add(tree, JSON_KIND_NUMBER);
        item->number = test_random_u64(tree->state) >> (test_random_next(tree->state) % 64);
        json_write_u64(tree->writer, item->number);
    } else if (choice == 2) {
        test_tree_string(tree, FALSE);
    } else if (choice == 3) {
        bool32 value = (test_random_next(tree->state) % 2) == 0;

        test_tree_add(tree, value ? JSON_KIND_TRUE : JSON_KIND_FALSE);
        json_write_bool(tree->writer, value);
    } else if (choice < 6) {
        test_tree_add(tree, JSON_KIND_NULL);
        json_write_null(tree->writer);
    } else {
        bool32 object = (choice == 7);
        u32 count = test_random_next(tree->state) % (TEST_TREE_ITEMS + 1);

        item = test_tree_add(tree, object ? JSON_KIND_OBJECT : JSON_KIND_ARRAY);
        item->count = count;
        if (object) {
            json_write_object_start(tree->writer);
        } else {
            json_write_array_start(tree->writer);
        }
        for (u32 index = 0; index < count; index += 1) {
            if (object) {
                test_tree_string(tree, TRUE);
            }
            test_tree_value(tree, depth + 1);
        }
        if (object) {
            json_write_object_end(tree->writer);
        } else {
            json_write_array_end(tree->writer);
        }
    }
}

/* Compares the number of a value with the number that the test wrote. */
static bool32 test_tree_number_is(json_document document, u32 index, const test_written* item) {
    i64 signed_value;
    u64 unsigned_value;

    if (item->is_signed && (item->number >= ((u64)1 << 63))) {
        CHECK(json_number_to_i64(document, index, &signed_value));
        return ((u64)(signed_value + I64_MAX) + 1u) == (item->number - ((u64)1 << 63));
    }
    CHECK(json_number_to_u64(document, index, &unsigned_value));
    return unsigned_value == item->number;
}

static bool32 test_fuzz_round_trip_check(void) {
    static u8 storage[TEST_ARENA_SIZE];
    static test_block block;
    static test_tree tree;
    u32 state = 0x9E3779B9u;

    for (usize round = 0; round < (TEST_FUZZ_CASES / 4); round += 1) {
        arena memory = arena_make(SPAN_FROM_ARRAY(storage));
        json_writer writer = json_writer_start(&memory);
        json_document document;
        string text;

        tree.state = &state;
        tree.writer = &writer;
        tree.count = 0;
        test_tree_value(&tree, 0);
        text = json_writer_end(&writer);
        CHECK(text.data != NULL);

        document = test_parse(&block, text);
        CHECK(document.values.data != NULL);
        CHECK(document.values.size == tree.count);
        for (u32 index = 0; index < tree.count; index += 1) {
            const test_written* item = &tree.written[index];

            CHECK(json_get_kind(document, index) == item->kind);
            if ((item->kind == JSON_KIND_ARRAY) || (item->kind == JSON_KIND_OBJECT)) {
                CHECK(document.values.data[index].count == item->count);
            } else if (item->kind == JSON_KIND_STRING) {
                CHECK(test_decoded_is(document, index, string_make(item->text, item->text_size)));
            } else if (item->kind == JSON_KIND_NUMBER) {
                CHECK(test_tree_number_is(document, index, item));
            }
        }
    }
    return TRUE;
}

static test_function* const TESTS[] = {
    test_values_check,         test_access_check,          test_strings_check,        test_string_failures_check,
    test_numbers_check,        test_fractions_check,       test_long_numbers_check,   test_defects_check,
    test_failures_check,       test_overlap_check,         test_writer_check,         test_writer_failures_check,
    test_fuzz_reference_check, test_fuzz_round_trip_check, test_arena_failures_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
