/**
 * @file
 * Tests of the string builder.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * The random test writes each text a second time with simple code. Between the parts, it takes
 * other memory from the arena. No part of the text can change that memory.
 */

#include "shmo/string_builder.h"

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/utf8.h"
#include "test.h"

#define TEST_TEXT_SIZE 8192
#define TEST_ROUNDS 3000
#define TEST_BLOCK_COUNT 64

static u8 test_memory[KILOBYTES(128)];

/* The expected text. */
typedef struct test_text {
    char bytes[TEST_TEXT_SIZE];
    usize size;
} test_text;

/* A block of other memory, and the value of its bytes. */
typedef struct test_block {
    u8* data;
    usize size;
    u8 value;
} test_block;

static u32 test_random_next(u32* state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static bool32 test_string_is(string text, const char* expected) {
    return (text.data != NULL) && string_match(text, string_from_terminated(expected));
}

static void test_text_add(test_text* text, string part) {
    for (usize index = 0; index < part.size; index += 1) {
        ASSERT_ALWAYS(text->size < TEST_TEXT_SIZE);
        text->bytes[text->size] = part.data[index];
        text->size += 1;
    }
}

/* Each add function, in one text with no other memory between its parts. */
static bool32 test_parts_check(void) {
    static const char EXPECTED[] =
        "name=\xC3\xA9,\xF0\x9F\x98\x80|18446744073709551615|ff|-101|-9223372036854775808|0.1|-2.5e-8|0.1|1e-45|"
        "ababab||inf|zz";
    arena memory = arena_make(memory_make_span(test_memory, sizeof(EXPECTED) - 1));
    string_builder text = string_builder_start(&memory);
    string bar = STRING_LITERAL("|");
    string result;
    f64 large = 1e308;
    f32 small = 1.4e-45f;

    error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
    CHECK((memory.used == 0) && (text.size == 0));
    string_builder_add(&text, STRING_LITERAL("name="));
    CHECK(text.size == 5);
    string_builder_add_code_point(&text, 0xE9u);
    string_builder_add_code_point(&text, ',');
    string_builder_add_code_point(&text, 0x1F600u);
    string_builder_add(&text, bar);
    string_builder_add_u64(&text, U64_MAX, 10);
    string_builder_add(&text, bar);
    string_builder_add_u64(&text, 255, 16);
    string_builder_add(&text, bar);
    string_builder_add_i64(&text, -5, 2);
    string_builder_add(&text, bar);
    string_builder_add_i64(&text, I64_MIN, 10);
    string_builder_add(&text, bar);
    string_builder_add_f64(&text, 0.1);
    string_builder_add(&text, bar);
    string_builder_add_f64(&text, -2.5e-8);
    string_builder_add(&text, bar);
    string_builder_add_f32(&text, 0.1f);
    string_builder_add(&text, bar);
    string_builder_add_f32(&text, small);
    string_builder_add(&text, bar);
    string_builder_add_repeat(&text, STRING_LITERAL("ab"), 3);
    string_builder_add_repeat(&text, STRING_LITERAL("ab"), 0);
    string_builder_add_repeat(&text, STRING_LITERAL(""), 1000);
    string_builder_add(&text, string_make(NULL, 0));
    string_builder_add_repeat(&text, bar, 2);
    string_builder_add_f64(&text, large * 10.0);
    string_builder_add(&text, bar);
    string_builder_add_u64(&text, 1295, 36);
    result = string_builder_end(&text);
    CHECK(string_match(result, string_make(EXPECTED, sizeof(EXPECTED) - 1)));
    CHECK((result.data == (const char*)test_memory) && (memory.used == result.size));
    CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);
    return TRUE;
}

typedef struct test_field {
    const char* part;
    usize width;
    string_alignment alignment;
    u32 fill;
    const char* text;
} test_field;

static bool32 test_aligned_check(void) {
    static const test_field FIELDS[] = {
        {"7f", 6, STRING_ALIGNMENT_RIGHT, '0', "00007f"},
        {"7f", 6, STRING_ALIGNMENT_LEFT, ' ', "7f    "},
        {"7f", 6, STRING_ALIGNMENT_CENTER, '-', "--7f--"},
        {"7f", 7, STRING_ALIGNMENT_CENTER, '-', "--7f---"},
        {"7f", 3, STRING_ALIGNMENT_CENTER, '-', "7f-"},
        {"7f", 2, STRING_ALIGNMENT_CENTER, '-', "7f"},
        {"7f", 1, STRING_ALIGNMENT_RIGHT, '-', "7f"},
        {"7f", 0, STRING_ALIGNMENT_LEFT, '-', "7f"},
        {"", 3, STRING_ALIGNMENT_RIGHT, '.', "..."},
        {"", 3, STRING_ALIGNMENT_CENTER, 0x20ACu, "\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC"},
        {"\xC3\xA9\xC3\xA9", 4, STRING_ALIGNMENT_RIGHT, '*', "**\xC3\xA9\xC3\xA9"},
        {"\xF0\x9F\x98\x80", 2, STRING_ALIGNMENT_LEFT, 0xE9u, "\xF0\x9F\x98\x80\xC3\xA9"},
        {"\xFF\xE4\xB8", 4, STRING_ALIGNMENT_RIGHT, '*', "**\xFF\xE4\xB8"},
    };

    for (usize index = 0; index < ARRAY_COUNT(FIELDS); index += 1) {
        const test_field* field = &FIELDS[index];
        arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
        string_builder text = string_builder_start(&memory);

        string_builder_add_aligned(&text, string_from_terminated(field->part), field->width, field->alignment,
                                   field->fill);
        CHECK(test_string_is(string_builder_end(&text), field->text));
    }
    return TRUE;
}

/* Adds one random part to the text and to the expected text. */
static void test_add_random(string_builder* text, test_text* expected, u32* state) {
    static const string WORDS[] = {STRING_INITIALIZER("a"), STRING_INITIALIZER(""), STRING_INITIALIZER("two words"),
                                   STRING_INITIALIZER("\xC3\xA9")};
    string word = WORDS[test_random_next(state) % ARRAY_COUNT(WORDS)];
    char digits[STRING_NUMBER_SIZE_MAX];
    u32 count = test_random_next(state) % 5u;
    u64 number = ((u64)test_random_next(state) << 32) >> (test_random_next(state) % 60u);

    switch (test_random_next(state) % 6u) {
        case 0:
            string_builder_add_repeat(text, word, count);
            for (u32 index = 0; index < count; index += 1) {
                test_text_add(expected, word);
            }
            break;
        case 1:
            string_builder_add_u64(text, number, 2 + (count * 7));
            test_text_add(expected, string_from_u64(SPAN_FROM_ARRAY(digits), number, 2 + (count * 7)));
            break;
        case 2:
            /* A part of the text itself. */
            if (text->size > 0) {
                usize start = test_random_next(state) % text->size;
                usize size = MIN(text->size - start, 40u);

                string_builder_add(text, string_make(text->data + start, size));
                test_text_add(expected, string_make(expected->bytes + start, size));
            }
            break;
        case 3:
            string_builder_add_aligned(text, word, 6, STRING_ALIGNMENT_RIGHT, '_');
            for (usize index = (word.data[0] == '\xC3') ? 1 : word.size; index < 6; index += 1) {
                test_text_add(expected, STRING_LITERAL("_"));
            }
            test_text_add(expected, word);
            break;
        case 4:
            string_builder_add_code_point(text, 'x');
            test_text_add(expected, STRING_LITERAL("x"));
            break;
        default:
            string_builder_add(text, word);
            test_text_add(expected, word);
            break;
    }
}

static bool32 test_blocks_are_same(const test_block* blocks, usize count) {
    for (usize index = 0; index < count; index += 1) {
        for (usize byte = 0; byte < blocks[index].size; byte += 1) {
            CHECK(blocks[index].data[byte] == blocks[index].value);
        }
    }
    return TRUE;
}

/* Random texts, two at a time in one arena, with other memory between the parts. Then the same texts in an arena that
 * has too few bytes. */
static bool32 test_random_check(void) {
    static test_text expected[2];
    u32 state = 0xBEEF01u;

    for (u32 round = 0; round < TEST_ROUNDS; round += 1) {
        test_block blocks[TEST_BLOCK_COUNT];
        usize block_count = 0;
        usize other = 0;
        arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
        string_builder texts[2];
        u32 parts = test_random_next(&state) % 60u;
        u32 blocks_every = 1 + (test_random_next(&state) % 8u);

        if ((round % 2) != 0) {
            memory.size = test_random_next(&state) % 1500u;
        }
        for (usize index = 0; index < 2; index += 1) {
            texts[index] = string_builder_start(&memory);
            expected[index].size = 0;
        }
        for (u32 part = 0; part < parts; part += 1) {
            usize index = ((round % 3) == 0) ? 0 : (test_random_next(&state) % 2u);

            test_add_random(&texts[index], &expected[index], &state);
            if (((part % blocks_every) == 0) && (block_count < TEST_BLOCK_COUNT)) {
                test_block* block = &blocks[block_count];

                block->size = test_random_next(&state) % 9u;
                block->value = (u8)test_random_next(&state);
                block->data = (u8*)arena_allocate(&memory, block->size, 1);
                if (block->data != NULL) {
                    memory_fill(block->data, block->value, block->size);
                    other += block->size;
                    block_count += 1;
                }
            }
        }
        for (usize index = 0; index < 2; index += 1) {
            error_code failure = texts[index].failure;
            string result;

            error_code_set(ERROR_CODE_NONE);
            result = string_builder_end(&texts[index]);
            CHECK(((round % 2) != 0) || (result.data != NULL));
            if (result.data == NULL) {
                CHECK((failure == ERROR_CODE_ARENA_FULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
            } else {
                CHECK((failure == ERROR_CODE_NONE) && (error_code_get() == ERROR_CODE_NONE));
                CHECK(string_match(result, string_make(expected[index].bytes, expected[index].size)));
            }
        }
        CHECK(test_blocks_are_same(blocks, block_count));
        CHECK(memory.used <= (other + (4 * (expected[0].size + expected[1].size)) + 8));
    }
    return TRUE;
}

/* The memory increases as the size of the text, also with other memory after each part. */
static bool32 test_growth_check(void) {
    for (usize count = 100; count <= 6400; count *= 2) {
        arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
        string_builder text = string_builder_start(&memory);
        string result;

        for (usize index = 0; index < count; index += 1) {
            string_builder_add(&text, STRING_LITERAL("abc"));
            CHECK(arena_allocate(&memory, 1, 1) != NULL);
        }
        result = string_builder_end(&text);
        CHECK((result.data != NULL) && (result.size == (3 * count)));
        CHECK(memory.used <= (count + (4 * result.size)));
    }
    return TRUE;
}

/* The builder gives the bytes back that it does not need, if they are the last bytes of the arena. */
static bool32 test_memory_check(void) {
    arena memory = arena_make(memory_make_span(test_memory, 100));
    string_builder text = string_builder_start(&memory);
    string result;

    string_builder_add(&text, STRING_LITERAL("abcd"));
    CHECK(arena_allocate(&memory, 1, 1) != NULL);
    string_builder_add(&text, STRING_LITERAL("ef"));
    CHECK((text.capacity == 12) && (memory.used == 17));
    result = string_builder_end(&text);
    CHECK(test_string_is(result, "abcdef") && (memory.used == 11));

    /* The builder is ready for the next text, which starts after the first one. */
    string_builder_add(&text, STRING_LITERAL("next"));
    result = string_builder_end(&text);
    CHECK(test_string_is(result, "next") && (result.data == (const char*)test_memory + 11));

    /* A text with no parts has data and no bytes. */
    result = string_builder_end(&text);
    CHECK((result.data != NULL) && (result.size == 0) && (memory.used == 15));

    /* The arena has no room for two times the text, but it has room for the text. */
    string_builder_add_repeat(&text, STRING_LITERAL("z"), 30);
    CHECK((arena_allocate(&memory, 1, 1) != NULL) && (memory.used == 46));
    string_builder_add(&text, STRING_LITERAL("y"));
    CHECK((text.failure == ERROR_CODE_NONE) && (text.capacity == 31) && (memory.used == 77));
    string_builder_add_repeat(&text, STRING_LITERAL("x"), 23);
    CHECK((text.failure == ERROR_CODE_NONE) && (memory.used == 100));
    result = string_builder_end(&text);
    CHECK((result.size == 54) && (result.data[29] == 'z') && (result.data[30] == 'y') && (result.data[53] == 'x'));
    return TRUE;
}

typedef enum test_defect {
    TEST_DEFECT_ARENA,
    TEST_DEFECT_BLOCK,
    TEST_DEFECT_STRING,
    TEST_DEFECT_REPEAT,
    TEST_DEFECT_OVERLAP,
    TEST_DEFECT_SIZE,
    TEST_DEFECT_FULL,
    TEST_DEFECT_BASE,
    TEST_DEFECT_SIGNED_BASE,
    TEST_DEFECT_CODE_POINT,
    TEST_DEFECT_FILL,
    TEST_DEFECT_ALIGNMENT,
    TEST_DEFECT_COUNT
} test_defect;

/* Makes one failure, and gives its error code. */
static error_code test_make_failure(string_builder* text, test_defect defect) {
    switch (defect) {
        case TEST_DEFECT_STRING:
            string_builder_add(text, string_make(NULL, 1));
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_REPEAT:
            string_builder_add_repeat(text, string_make(NULL, 1), 0);
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_OVERLAP:
            string_builder_add(text, string_make((const char*)test_memory + 99, 1));
            return ERROR_CODE_SPAN_OVERLAP;
        case TEST_DEFECT_SIZE:
            string_builder_add_repeat(text, STRING_LITERAL("abc"), (USIZE_MAX / 3) + 1);
            return ERROR_CODE_SIZE_OVERFLOW;
        case TEST_DEFECT_FULL:
            string_builder_add_repeat(text, STRING_LITERAL("a"), 101);
            return ERROR_CODE_ARENA_FULL;
        case TEST_DEFECT_BASE:
            string_builder_add_u64(text, 4, 1);
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_SIGNED_BASE:
            string_builder_add_i64(text, 4, 37);
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_CODE_POINT:
            string_builder_add_code_point(text, 0xD800u);
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_FILL:
            string_builder_add_aligned(text, STRING_LITERAL("a"), 1, STRING_ALIGNMENT_LEFT, 0x110000u);
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_ALIGNMENT:
            string_builder_add_aligned(text, STRING_LITERAL("a"), 4, (string_alignment)3, ' ');
            return ERROR_CODE_ARGUMENT_INVALID;
        case TEST_DEFECT_ARENA:
        case TEST_DEFECT_BLOCK:
        case TEST_DEFECT_COUNT:
        default:
            string_builder_add(text, STRING_LITERAL("a"));
            return ERROR_CODE_ARGUMENT_INVALID;
    }
}

/* Each failure as the first part, after a part, and after other memory. A second failure and more parts change nothing.
 */
static bool32 test_failures_check(void) {
    for (u32 defect = 0; defect < TEST_DEFECT_COUNT; defect += 1) {
        for (u32 place = 0; place < 3; place += 1) {
            arena memory = arena_make(memory_make_span((defect == TEST_DEFECT_BLOCK) ? NULL : test_memory, 100));
            string_builder text;
            error_code code;
            usize used = 0;

            error_code_set(ERROR_CODE_NONE);
            text = string_builder_start((defect == TEST_DEFECT_ARENA) ? NULL : &memory);
            if (defect >= TEST_DEFECT_STRING) {
                if (place > 0) {
                    string_builder_add(&text, STRING_LITERAL("before"));
                }
                if (place > 1) {
                    CHECK(arena_allocate(&memory, 5, 1) != NULL);
                    used = memory.used;
                }
                CHECK(error_code_get() == ERROR_CODE_NONE);
            }
            code = test_make_failure(&text, (test_defect)defect);
            CHECK((text.failure == code) && (error_code_get() == code) && (memory.used == used));

            string_builder_add_u64(&text, 4, 1000);
            string_builder_add(&text, string_make(NULL, 5));
            string_builder_add_repeat(&text, STRING_LITERAL("abc"), USIZE_MAX);
            string_builder_add_aligned(&text, STRING_LITERAL("abc"), 5, STRING_ALIGNMENT_LEFT, ' ');
            string_builder_add_code_point(&text, 'a');
            string_builder_add_f64(&text, 1.5);
            string_builder_add_f32(&text, 1.5f);
            string_builder_add_i64(&text, -1, 10);
            CHECK((text.failure == code) && (text.size == 0) && (memory.used == used));
            error_code_set(ERROR_CODE_NONE);
            CHECK(string_builder_end(&text).data == NULL);
            CHECK((error_code_get() == code) && (memory.used == used));

            /* The builder is ready for a new text if its arena is correct. */
            string_builder_add(&text, STRING_LITERAL("new"));
            CHECK(test_string_is(string_builder_end(&text), "new") == (defect >= TEST_DEFECT_STRING));
        }
    }
    return TRUE;
}

static test_function* const TESTS[] = {
    test_parts_check, test_aligned_check, test_random_check, test_growth_check, test_memory_check, test_failures_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
