/**
 * @file
 * Tests of the floating-point numbers as text.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * The functions have two calculations for a text: one for few digits and a small exponent, and one
 * for each other text. Zeros at the end of a fraction do not change a number, but they make the
 * number of digits large. Thus one test compares the two calculations.
 */

#include "shmo/float_text.h"

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_builder.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_GUARD 0x5A
#define TEST_BLOCK_SIZE 64

/* The number of zeros in the long texts. An exponent of the same magnitude has seven digits. */
#define TEST_ZERO_COUNT 1000000

/* One text and its value in one format. */
typedef struct test_float {
    const char* text;
    float_text_format format;
    u64 bits;
    bool32 rounded;
    bool32 too_large;
} test_float;

/* One value and its shortest decimal text. */
typedef struct test_float_text {
    u64 bits;
    float_text_format format;
    const char* text;
} test_float_text;

static const test_float TEST_FLOATS[] = {
    {"1.0", FLOAT_TEXT_FORMAT_F64, 0x3FF0000000000000u, FALSE, FALSE},
    {"0.1", FLOAT_TEXT_FORMAT_F64, 0x3FB999999999999Au, TRUE, FALSE},
    {"123.5", FLOAT_TEXT_FORMAT_F64, 0x405EE00000000000u, FALSE, FALSE},
    {"1e23", FLOAT_TEXT_FORMAT_F64, 0x44B52D02C7E14AF6u, TRUE, FALSE},
    {"2.5e-8", FLOAT_TEXT_FORMAT_F64, 0x3E5AD7F29ABCAF48u, TRUE, FALSE},
    {"1000.5e-3", FLOAT_TEXT_FORMAT_F64, 0x3FF0020C49BA5E35u, TRUE, FALSE},
    {"1e10", FLOAT_TEXT_FORMAT_F64, 0x4202A05F20000000u, FALSE, FALSE},
    {"0.0000001e7", FLOAT_TEXT_FORMAT_F64, 0x3FF0000000000000u, FALSE, FALSE},
    {"0e999999999999", FLOAT_TEXT_FORMAT_F64, 0, FALSE, FALSE},
    {"9007199254740993.0", FLOAT_TEXT_FORMAT_F64, 0x4340000000000000u, TRUE, FALSE},
    {"9007199254740995.0", FLOAT_TEXT_FORMAT_F64, 0x4340000000000002u, TRUE, FALSE},
    {"1.7976931348623157e308", FLOAT_TEXT_FORMAT_F64, 0x7FEFFFFFFFFFFFFFu, TRUE, FALSE},
    {"1.7976931348623159e308", FLOAT_TEXT_FORMAT_F64, 0x7FF0000000000000u, TRUE, TRUE},
    {"1.0e400", FLOAT_TEXT_FORMAT_F64, 0x7FF0000000000000u, TRUE, TRUE},
    {"4.9e-324", FLOAT_TEXT_FORMAT_F64, 0x0000000000000001u, TRUE, FALSE},
    {"2.4703282292062327e-324", FLOAT_TEXT_FORMAT_F64, 0, TRUE, FALSE},
    {"2.4703282292062328e-324", FLOAT_TEXT_FORMAT_F64, 0x0000000000000001u, TRUE, FALSE},
    {"1.0e-400", FLOAT_TEXT_FORMAT_F64, 0, TRUE, FALSE},
    {"0x1p-1", FLOAT_TEXT_FORMAT_F64, 0x3FE0000000000000u, FALSE, FALSE},
    {"0xE.0p-2", FLOAT_TEXT_FORMAT_F64, 0x400C000000000000u, FALSE, FALSE},
    {"0x1.5555555555555p-2", FLOAT_TEXT_FORMAT_F64, 0x3FD5555555555555u, FALSE, FALSE},
    {"0x1.00000000000008p0", FLOAT_TEXT_FORMAT_F64, 0x3FF0000000000000u, TRUE, FALSE},
    {"0x1.00000000000018p0", FLOAT_TEXT_FORMAT_F64, 0x3FF0000000000002u, TRUE, FALSE},
    {"0x1p-1074", FLOAT_TEXT_FORMAT_F64, 0x0000000000000001u, FALSE, FALSE},
    {"0x1p-1075", FLOAT_TEXT_FORMAT_F64, 0, TRUE, FALSE},
    {"0x1.8p-1075", FLOAT_TEXT_FORMAT_F64, 0x0000000000000001u, TRUE, FALSE},
    {"0x1fffffffffffff.0p971", FLOAT_TEXT_FORMAT_F64, 0x7FEFFFFFFFFFFFFFu, FALSE, FALSE},
    {"0x1p1024", FLOAT_TEXT_FORMAT_F64, 0x7FF0000000000000u, TRUE, TRUE},
    {"0x100000000000000001p0", FLOAT_TEXT_FORMAT_F64, 0x4430000000000000u, TRUE, FALSE},
    {"0x0.0p0", FLOAT_TEXT_FORMAT_F64, 0, FALSE, FALSE},
    {"0.1", FLOAT_TEXT_FORMAT_F32, 0x3DCCCCCDu, TRUE, FALSE},
    {"0.33333334", FLOAT_TEXT_FORMAT_F32, 0x3EAAAAABu, TRUE, FALSE},
    {"16777217.0", FLOAT_TEXT_FORMAT_F32, 0x4B800000u, TRUE, FALSE},
    {"3.4028235e38", FLOAT_TEXT_FORMAT_F32, 0x7F7FFFFFu, TRUE, FALSE},
    {"3.4028236e38", FLOAT_TEXT_FORMAT_F32, 0x7F800000u, TRUE, TRUE},
    {"1.00000005960464477550", FLOAT_TEXT_FORMAT_F32, 0x3F800001u, TRUE, FALSE},
    {"1e-45", FLOAT_TEXT_FORMAT_F32, 0x00000001u, TRUE, FALSE},
    {"7.006492e-46", FLOAT_TEXT_FORMAT_F32, 0, TRUE, FALSE},
    {"7.006493e-46", FLOAT_TEXT_FORMAT_F32, 0x00000001u, TRUE, FALSE},
    {"0x1.000001p0", FLOAT_TEXT_FORMAT_F32, 0x3F800000u, TRUE, FALSE},
    {"0x1.000002p0", FLOAT_TEXT_FORMAT_F32, 0x3F800001u, FALSE, FALSE},
    {"0x1p-149", FLOAT_TEXT_FORMAT_F32, 0x00000001u, FALSE, FALSE},
    {"0x1p-150", FLOAT_TEXT_FORMAT_F32, 0, TRUE, FALSE},
    {"0x1p128", FLOAT_TEXT_FORMAT_F32, 0x7F800000u, TRUE, TRUE},
    {"15", FLOAT_TEXT_FORMAT_F64, 0x402E000000000000u, FALSE, FALSE},
    {"007", FLOAT_TEXT_FORMAT_F32, 0x40E00000u, FALSE, FALSE},
    {"1E+3", FLOAT_TEXT_FORMAT_F64, 0x408F400000000000u, FALSE, FALSE},
    {"0X1.8P+1", FLOAT_TEXT_FORMAT_F32, 0x40400000u, FALSE, FALSE},
    {"0xAbCdEfp0", FLOAT_TEXT_FORMAT_F32, 0x4B2BCDEFu, FALSE, FALSE},
    {"18446744073709551615", FLOAT_TEXT_FORMAT_F64, 0x43F0000000000000u, TRUE, FALSE},
    {"99999999999999999999", FLOAT_TEXT_FORMAT_F64, 0x4415AF1D78B58C40u, TRUE, FALSE},
    {"9007199254740993", FLOAT_TEXT_FORMAT_F64, 0x4340000000000000u, TRUE, FALSE},
    {"9007199254740993.00000000000000000000000000001", FLOAT_TEXT_FORMAT_F64, 0x4340000000000001u, TRUE, FALSE},
    {"1e27", FLOAT_TEXT_FORMAT_F64, 0x4589D971E4FE8402u, TRUE, FALSE},
    {"1e28", FLOAT_TEXT_FORMAT_F64, 0x45C027E72F1F1281u, TRUE, FALSE},
    {"1e-27", FLOAT_TEXT_FORMAT_F64, 0x3A53CE9A36F23C10u, TRUE, FALSE},
    {"1e-28", FLOAT_TEXT_FORMAT_F64, 0x3A1FB0F6BE506019u, TRUE, FALSE},
    {"0.00012345678901234567890123", FLOAT_TEXT_FORMAT_F64, 0x3F202E85BE180B74u, TRUE, FALSE},
    {"000.25e40", FLOAT_TEXT_FORMAT_F64, 0x481D6329F1C35CA5u, TRUE, FALSE},
    {"0.0001e-30", FLOAT_TEXT_FORMAT_F64, 0x38E09D8792FB4C49u, TRUE, FALSE},
    {"00000000000000000000000000012345678901234567890", FLOAT_TEXT_FORMAT_F64, 0x43E56A95319D63E1u, TRUE, FALSE},
    {"5081039905340865346e-16", FLOAT_TEXT_FORMAT_F64, 0x407FC1A9F1FA6FEDu, TRUE, FALSE},
    {"69579277215893236e-16", FLOAT_TEXT_FORMAT_F64, 0x401BD4EB0130A1BBu, TRUE, FALSE},
    {"841614801e-6", FLOAT_TEXT_FORMAT_F64, 0x408A4CEB1CC96463u, TRUE, FALSE},
    {"40675e-26", FLOAT_TEXT_FORMAT_F64, 0x3B7EBBB071A490A9u, TRUE, FALSE},
    {"9737317388674835429e-18", FLOAT_TEXT_FORMAT_F64, 0x40237981AA2E42D6u, TRUE, FALSE},
    {"90737e-17", FLOAT_TEXT_FORMAT_F64, 0x3D6FECDCC571F73Cu, TRUE, FALSE},
    {"1363746626055767873e-21", FLOAT_TEXT_FORMAT_F64, 0x3F5657F7CA2C121Cu, TRUE, FALSE},
    {"0x0.0000000000000000000001p90", FLOAT_TEXT_FORMAT_F64, 0x4010000000000000u, FALSE, FALSE},
    {"1e99999999999999999999999", FLOAT_TEXT_FORMAT_F64, 0x7FF0000000000000u, TRUE, TRUE},
    {"1e-99999999999999999999999", FLOAT_TEXT_FORMAT_F64, 0, TRUE, FALSE},
    {"0x1p99999999999999999999999", FLOAT_TEXT_FORMAT_F64, 0x7FF0000000000000u, TRUE, TRUE},
    {"0x1p-99999999999999999999999", FLOAT_TEXT_FORMAT_F32, 0, TRUE, FALSE},
    {"inf", FLOAT_TEXT_FORMAT_F64, 0x7FF0000000000000u, FALSE, FALSE},
    {"inf", FLOAT_TEXT_FORMAT_F32, 0x7F800000u, FALSE, FALSE},
    {"nan", FLOAT_TEXT_FORMAT_F64, 0x7FF8000000000000u, FALSE, FALSE},
    {"nan", FLOAT_TEXT_FORMAT_F32, 0x7FC00000u, FALSE, FALSE},
};

static const test_float_text TEST_FLOAT_TEXTS[] = {
    {0x3FF0000000000000u, FLOAT_TEXT_FORMAT_F64, "1.0"},
    {0x3FB999999999999Au, FLOAT_TEXT_FORMAT_F64, "0.1"},
    {0x405EE00000000000u, FLOAT_TEXT_FORMAT_F64, "123.5"},
    {0x44B52D02C7E14AF6u, FLOAT_TEXT_FORMAT_F64, "1e23"},
    {0x3E5AD7F29ABCAF48u, FLOAT_TEXT_FORMAT_F64, "2.5e-8"},
    {0x3F1A36E2EB1C432Du, FLOAT_TEXT_FORMAT_F64, "0.0001"},
    {0x3EE4F8B588E368F1u, FLOAT_TEXT_FORMAT_F64, "1e-5"},
    {0x430C6BF526340000u, FLOAT_TEXT_FORMAT_F64, "1000000000000000.0"},
    {0x4341C37937E08000u, FLOAT_TEXT_FORMAT_F64, "1e16"},
    {0x0000000000000001u, FLOAT_TEXT_FORMAT_F64, "5e-324"},
    {0x7FEFFFFFFFFFFFFFu, FLOAT_TEXT_FORMAT_F64, "1.7976931348623157e308"},
    {0x8000000000000000u, FLOAT_TEXT_FORMAT_F64, "-0.0"},
    {0x0000000000000000u, FLOAT_TEXT_FORMAT_F64, "0.0"},
    {0xC00C000000000000u, FLOAT_TEXT_FORMAT_F64, "-3.5"},
    {0x7FF0000000000000u, FLOAT_TEXT_FORMAT_F64, "inf"},
    {0xFFF0000000000000u, FLOAT_TEXT_FORMAT_F64, "-inf"},
    {0xFFF8000000000000u, FLOAT_TEXT_FORMAT_F64, "nan"},
    {0x3EAAAAABu, FLOAT_TEXT_FORMAT_F32, "0.33333334"},
    {0x3DCCCCCDu, FLOAT_TEXT_FORMAT_F32, "0.1"},
    {0x00000001u, FLOAT_TEXT_FORMAT_F32, "1e-45"},
    {0x7F7FFFFFu, FLOAT_TEXT_FORMAT_F32, "3.4028235e38"},
    {0x4B800000u, FLOAT_TEXT_FORMAT_F32, "16777216.0"},
    {0xFF800000u, FLOAT_TEXT_FORMAT_F32, "-inf"},
    {0x7FC00000u, FLOAT_TEXT_FORMAT_F32, "nan"},
};

static u64 test_random_next(u64* state) {
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

static u64 test_get_sign(float_text_format format) {
    return (format == FLOAT_TEXT_FORMAT_F64) ? ((u64)1 << 63) : ((u64)1 << 31);
}

/* Each row of the table, and the same text after a minus sign. */
static bool32 test_decode_check(void) {
    char bytes[TEST_BLOCK_SIZE + 1];

    bytes[0] = '-';
    for (usize index = 0; index < ARRAY_COUNT(TEST_FLOATS); index += 1) {
        const test_float* expected = &TEST_FLOATS[index];
        string text = string_from_terminated(expected->text);
        float_text_value value;

        CHECK(text.size <= TEST_BLOCK_SIZE);
        memory_copy(bytes + 1, text.data, text.size);
        for (usize sign = 0; sign < 2; sign += 1) {
            error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
            CHECK(float_text_decode(string_make(bytes + 1 - sign, text.size + sign), expected->format, &value));
            CHECK(value.bits == (expected->bits | ((sign != 0) ? test_get_sign(expected->format) : 0u)));
            CHECK(value.rounded == expected->rounded);
            CHECK(value.too_large == expected->too_large);
            CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);
        }
    }
    return TRUE;
}

/* Texts with no correct form, each with and without a minus sign. */
static bool32 test_decode_forms_check(void) {
    static const char* const INCORRECT[] = {
        "",        ".",     ".5",   "5.",      "5.e1",    "e5",     "1e",    "1e+",      "1e-",      "1e+-1",
        "1e1.5",   "1.2.3", "+1.5", "--1",     " 1.5",    "1.5 ",   "1.5f",  "1_0.5",    "1,5",      "0x",
        "0x1.8",   "0x1",   "0xp1", "0x.8p1",  "0x1.p1",  "0x1.8p", "0x1pa", "0x1.8e",   "0xg.0p1",  "1p5",
        "0b1.0p1", "infi",  "in",   "Inf",     "INF",     "NaN",    "nan0",  "nan ",     "infinity", "1.5\xC3\xA9",
        "x1",      "1e5 5", "1 e5", "0x1p1.0", "0x1p0x1", "1ee5",   "1.e5",  "\xD9\xA1", "1:0",      "1/2",
    };
    static const char* const CORRECT[] = {"0.5", "5.0", "5.0e1", "1e5", "1e+1", "0x1.8p1", "0x1p1", "0xa.0p1", "nan"};
    char bytes[TEST_BLOCK_SIZE];
    float_text_value value;

    bytes[0] = '-';
    value.bits = 7;
    for (usize index = 0; index < ARRAY_COUNT(INCORRECT); index += 1) {
        string text = string_from_terminated(INCORRECT[index]);

        memory_copy(bytes + 1, text.data, text.size);
        for (usize sign = 0; sign < 2; sign += 1) {
            for (u32 format = FLOAT_TEXT_FORMAT_F32; format <= FLOAT_TEXT_FORMAT_F64; format += 1) {
                error_code_set(ERROR_CODE_NONE);
                CHECK(!float_text_decode(string_make(bytes + 1 - sign, text.size + sign), (float_text_format)format,
                                         &value));
                CHECK((error_code_get() == ERROR_CODE_NUMBER_INVALID) && (value.bits == 7));
            }
        }
    }
    for (usize index = 0; index < ARRAY_COUNT(CORRECT); index += 1) {
        CHECK(float_text_decode(string_from_terminated(CORRECT[index]), FLOAT_TEXT_FORMAT_F32, &value));
    }

    value.bits = 7;
    error_code_set(ERROR_CODE_NONE);
    CHECK(!float_text_decode(string_make(NULL, 0), FLOAT_TEXT_FORMAT_F64, &value));
    CHECK(error_code_get() == ERROR_CODE_NUMBER_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!float_text_decode(string_make(NULL, 3), FLOAT_TEXT_FORMAT_F64, &value));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!float_text_decode(STRING_LITERAL("1.5"), (float_text_format)2, &value) && (value.bits == 7));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!float_text_decode(STRING_LITERAL("1.5"), FLOAT_TEXT_FORMAT_F64, NULL));
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    return TRUE;
}

/* Writes `head`, then a digit many times, then `tail`. */
static string test_make_long_text(const char* head, usize count, char digit, const char* tail) {
    static char bytes[TEST_ZERO_COUNT + 64];
    string first = string_from_terminated(head);
    string last = string_from_terminated(tail);

    memory_copy(bytes, first.data, first.size);
    memory_fill(bytes + first.size, (u8)digit, count);
    memory_copy(bytes + first.size + count, last.data, last.size);
    return string_make(bytes, first.size + count + last.size);
}

static bool32 test_long_is(string text, u64 bits, bool32 rounded) {
    float_text_value value;

    CHECK(float_text_decode(text, FLOAT_TEXT_FORMAT_F64, &value));
    return (value.bits == bits) && (value.rounded == rounded);
}

/* Many digits and an exponent that brings the number back. */
static bool32 test_decode_long_check(void) {
    CHECK(test_long_is(test_make_long_text("0.", TEST_ZERO_COUNT, '0', "1e1000001"), 0x3FF0000000000000u, FALSE));
    CHECK(test_long_is(test_make_long_text("0.", TEST_ZERO_COUNT, '0', "25e1000000"), 0x3FD0000000000000u, FALSE));
    CHECK(test_long_is(test_make_long_text("1", TEST_ZERO_COUNT, '0', "e-1000000"), 0x3FF0000000000000u, FALSE));
    CHECK(test_long_is(test_make_long_text("1", TEST_ZERO_COUNT, '0', "e-1000001"), 0x3FB999999999999Au, TRUE));
    CHECK(test_long_is(test_make_long_text("0x0.", 250000, '0', "1p1000004"), 0x3FF0000000000000u, FALSE));
    CHECK(test_long_is(test_make_long_text("0x3", 250000, '0', "p-1000000"), 0x4008000000000000u, FALSE));

    /* The last digit decides the direction of a number that is halfway between two values. */
    CHECK(test_long_is(test_make_long_text("9007199254740993.", 100000, '0', "0"), 0x4340000000000000u, TRUE));
    CHECK(test_long_is(test_make_long_text("9007199254740993.", 100000, '0', "1"), 0x4340000000000001u, TRUE));
    CHECK(test_long_is(test_make_long_text("9007199254740992.", 100000, '9', "9"), 0x4340000000000000u, TRUE));
    CHECK(test_long_is(test_make_long_text("0x20000000000001.", 100000, '0', "0p0"), 0x4340000000000000u, TRUE));
    CHECK(test_long_is(test_make_long_text("0x20000000000001.", 100000, '0', "1p0"), 0x4340000000000001u, TRUE));
    return TRUE;
}

/* A power of five divided by the same power of ten is a power of two, thus the value is exact for each power. */
static bool32 test_decode_powers_check(void) {
    u64 power = 1;

    for (u32 exponent = 0; exponent <= 27; exponent += 1) {
        char bytes[TEST_BLOCK_SIZE];
        arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
        string_builder text = string_builder_start(&memory);

        string_builder_add_u64(&text, power, 10);
        string_builder_add(&text, STRING_LITERAL("e-"));
        string_builder_add_u64(&text, exponent, 10);
        CHECK(test_long_is(string_builder_end(&text), (u64)(1023u - exponent) << 52, FALSE));
        power *= 5u;
    }
    return TRUE;
}

/* The two calculations give the same value for each random number. */
static bool32 test_decode_ways_check(void) {
    u64 state = 0x9E3779B97F4A7C15u;

    for (u32 round = 0; round < 20000; round += 1) {
        char bytes[2 * TEST_BLOCK_SIZE];
        string_builder text;
        arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
        float_text_format format =
            ((test_random_next(&state) & 1u) != 0) ? FLOAT_TEXT_FORMAT_F32 : FLOAT_TEXT_FORMAT_F64;
        u64 mantissa = test_random_next(&state) >> (test_random_next(&state) % 64u);
        i64 exponent = (i64)(test_random_next(&state) % 55u) - 27;
        float_text_value few;
        float_text_value many;
        string whole;

        mantissa %= (u64)10000000000000000000u;
        text = string_builder_start(&memory);
        string_builder_add_u64(&text, mantissa, 10);
        string_builder_add_code_point(&text, 'e');
        string_builder_add_i64(&text, exponent, 10);
        whole = string_builder_end(&text);
        CHECK(whole.data != NULL);
        CHECK(float_text_decode(whole, format, &few));

        text = string_builder_start(&memory);
        string_builder_add_u64(&text, mantissa, 10);
        string_builder_add_code_point(&text, '.');
        string_builder_add_repeat(&text, STRING_LITERAL("0"), 20);
        string_builder_add_code_point(&text, 'e');
        string_builder_add_i64(&text, exponent, 10);
        whole = string_builder_end(&text);
        CHECK(whole.data != NULL);
        CHECK(float_text_decode(whole, format, &many));
        CHECK((few.bits == many.bits) && (few.rounded == many.rounded) && (few.too_large == many.too_large));
    }
    return TRUE;
}

static bool32 test_block_is_guard(const u8* block, usize start, usize end) {
    for (usize index = start; index < end; index += 1) {
        if (block[index] != TEST_GUARD) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 test_arena_encode_call(arena* memory, const void* input, span* result) {
    const test_float_text* row = (const test_float_text*)input;
    string text = float_text_encode_in_arena(memory, row->bits, row->format);

    *result = memory_make_span((void*)text.data, text.size);
    return (text.data == NULL) || string_match(text, string_from_terminated(row->text));
}

static bool32 test_encode_check(void) {
    static const test_float_text INCORRECT[] = {
        {0x100000000u, FLOAT_TEXT_FORMAT_F32, "bits above the format"},
        {0, (float_text_format)2, "a format that is not correct"},
    };
    u8 block[TEST_BLOCK_SIZE];
    arena memory;

    for (usize index = 0; index < ARRAY_COUNT(TEST_FLOAT_TEXTS); index += 1) {
        const test_float_text* expected = &TEST_FLOAT_TEXTS[index];
        string text = string_from_terminated(expected->text);
        usize size = float_text_encode_size(expected->bits, expected->format);
        string result;

        CHECK(size == text.size);
        memory_fill(block, TEST_GUARD, sizeof(block));
        error_code_set(ERROR_CODE_NONE);
        CHECK(float_text_encode(memory_make_span(block, size - 1), expected->bits, expected->format).data == NULL);
        CHECK((error_code_get() == ERROR_CODE_SPAN_TOO_SMALL) && test_block_is_guard(block, 0, sizeof(block)));
        result = float_text_encode(memory_make_span(block, size), expected->bits, expected->format);
        CHECK(string_match(result, text) && (result.data == (const char*)block));
        CHECK(test_block_is_guard(block, size, sizeof(block)));
        CHECK(test_arena_check(test_arena_encode_call, expected, size, 1));
    }
    /* The text -2.2250738585072014e-308 has the largest size. */
    CHECK(float_text_encode_size(0x8010000000000000u, FLOAT_TEXT_FORMAT_F64) == FLOAT_TEXT_SIZE_MAX);

    memory = test_arena_make(3, 100, FALSE);
    memory_fill(block, TEST_GUARD, sizeof(block));
    for (usize index = 0; index < ARRAY_COUNT(INCORRECT); index += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(float_text_encode_size(INCORRECT[index].bits, INCORRECT[index].format) == STRING_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        error_code_set(ERROR_CODE_NONE);
        CHECK(float_text_encode(SPAN_FROM_ARRAY(block), INCORRECT[index].bits, INCORRECT[index].format).data == NULL);
        CHECK((error_code_get() == ERROR_CODE_ARGUMENT_INVALID) && test_block_is_guard(block, 0, sizeof(block)));
        CHECK(test_arena_failure_is(test_arena_encode_call, &INCORRECT[index], &memory, ERROR_CODE_ARGUMENT_INVALID));
    }
    error_code_set(ERROR_CODE_NONE);
    CHECK(float_text_encode(memory_make_span(NULL, 8), 0x3FB999999999999Au, FLOAT_TEXT_FORMAT_F64).data == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    return TRUE;
}

/* The text of each value gives the value again, and no text has more than the largest size. The values have random
 * bits, each exponent, and also subnormal values. */
static bool32 test_round_trip_check(void) {
    u8 block[FLOAT_TEXT_SIZE_MAX];
    u64 state = 0x2545F4914F6CDD1Du;

    for (u32 round = 0; round < 6000; round += 1) {
        float_text_format format = ((round & 1u) != 0) ? FLOAT_TEXT_FORMAT_F32 : FLOAT_TEXT_FORMAT_F64;
        u64 sign = test_get_sign(format);
        u64 limit = (format == FLOAT_TEXT_FORMAT_F64) ? 0x7FF0000000000000u : 0x7F800000u;
        u64 bits = test_random_next(&state) & ((sign << 1) - 1u);
        float_text_value value;
        string text;

        if ((round % 5u) == 0) {
            bits = (bits & (sign - 1u)) >> (state >> 58);
        } else if ((round % 5u) == 1) {
            /* A power of two: the next smaller value is nearer than the next larger value. */
            bits &= limit;
        }
        if ((bits & limit) == limit) {
            continue;
        }
        text = float_text_encode(SPAN_FROM_ARRAY(block), bits, format);
        CHECK(text.data != NULL);
        CHECK(float_text_decode(text, format, &value));
        CHECK((value.bits == bits) && !value.too_large);
    }
    return TRUE;
}

static test_function* const TESTS[] = {
    test_decode_check,      test_decode_forms_check, test_decode_long_check, test_decode_powers_check,
    test_decode_ways_check, test_encode_check,       test_round_trip_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
