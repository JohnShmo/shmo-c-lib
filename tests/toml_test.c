/**
 * @file
 * Tests of the TOML functions.
 *
 * This file defines the function `main` of the test program. The exit status is zero if all
 * tests pass. If a test fails, the exit status is the position of that test in `TESTS`. The first
 * test has the position 1. The file test.h contains the parts that do this.
 *
 * Most tests are rows of three tables. A row of the first table is a text and its values. A row of the second table is
 * a text and the places of its keys and values. A row of the third table is a text and its defect.
 *
 * Each correct parse also runs in an arena.
 */

#include "shmo/toml.h"

#include "arena_check.h"
#include "shmo/arena.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_builder.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_VALUES_MAX 1500
#define TEST_TEXT_SIZE 8192
#define TEST_GUARD 0x5A
#define TEST_FUZZ_CASES 60000
#define TEST_KEY_COUNT 20000
/* The largest number of values whose arenas a test can examine. */
#define TEST_ARENA_VALUES_MAX (TEST_ARENA_RESULT_MAX / sizeof(toml_value))

/* A string literal that can contain zero bytes. */
#define TEXT(Literal) {(Literal), sizeof(Literal) - 1}

/* A destination that starts at an address that a `toml_value` permits. */
typedef union test_block {
    toml_value values[TEST_VALUES_MAX];
    u8 bytes[TEST_VALUES_MAX * sizeof(toml_value)];
} test_block;

/* ---------------------------------------------------------------------------------------------
 * Common operations
 * ------------------------------------------------------------------------------------------ */

static bool32 test_document_match(toml_document left, toml_document right) {
    CHECK((left.text.data == right.text.data) && (left.text.size == right.text.size));
    CHECK((left.defect == right.defect) && (left.defect_position == right.defect_position));
    CHECK((left.defect_size == right.defect_size) && (left.first_position == right.first_position));
    CHECK((left.first_size == right.first_size) && (left.bucket_count == right.bucket_count));
    CHECK(left.values.size == right.values.size);
    for (usize index = 0; index < left.values.size; index += 1) {
        const toml_value* value = left.values.data + index;
        const toml_value* other = right.values.data + index;

        CHECK((value->kind == other->kind) && (value->form == other->form) && (value->count == other->count));
        CHECK((value->start == other->start) && (value->size == other->size) && (value->parent == other->parent));
        CHECK((value->next == other->next) && (value->first == other->first) && (value->last == other->last));
    }
    return TRUE;
}

/* Parses the text of a document in an arena, and compares the two documents. */
static bool32 test_parse_call(arena* memory, const void* input, span* result) {
    const toml_document* expected = (const toml_document*)input;
    toml_document document = toml_parse_in_arena(memory, expected->text);

    *result = memory_make_span((void*)document.values.data, document.values.size * sizeof(toml_value));
    if (document.values.data == NULL) {
        return document.values.size == 0;
    }
    return test_document_match(document, *expected);
}

/* Parses a text into a block that has exactly the size that the size function gives, and into arenas. The values are
 * empty if the functions do not agree. */
static toml_document test_parse(test_block* block, string text) {
    static u8 bytes[sizeof(test_block)];
    arena memory = arena_make(memory_make_span(
        bytes + (ALIGN_UP((uptr)bytes, COMPILER_ALIGN_OF(toml_value)) - (uptr)bytes), sizeof(bytes) - 16));
    usize size = toml_parse_size(text);
    toml_document document = toml_parse(memory_make_span(block->bytes, MIN(size, sizeof(block->bytes))), text);
    usize used = document.values.size * sizeof(toml_value);
    bool32 agrees = (document.values.data != NULL) && (used <= size) &&
                    test_document_match(toml_parse_in_arena(&memory, text), document) && (memory.used == used);

    if (agrees && (document.defect == TOML_DEFECT_NONE) && (document.values.size <= TEST_ARENA_VALUES_MAX)) {
        agrees = test_arena_check(test_parse_call, &document, used, COMPILER_ALIGN_OF(toml_value));
    }
    if (!agrees) {
        document.values = toml_value_list_make(NULL, 0);
    }
    return document;
}

/* A string or a key, and its characters. */
typedef struct test_decoded {
    toml_document document;
    u32 value;
    string expected;
} test_decoded;

static bool32 test_decode_call(arena* memory, const void* input, span* result) {
    const test_decoded* decoded = (const test_decoded*)input;
    string text = toml_string_decode_in_arena(memory, decoded->document, decoded->value);

    *result = memory_make_span((void*)text.data, text.size);
    return (text.data == NULL) ? (text.size == 0) : string_match(text, decoded->expected);
}

static void test_add_text(string_builder* builder, const char* text) {
    string_builder_add(builder, string_from_terminated(text));
}

/* Writes the characters of a string or of a key. Examines that the functions for characters agree. */
static bool32 test_write_characters(string_builder* builder, toml_document document, u32 value) {
    u8 bytes[256];
    test_decoded decoded;
    usize size = toml_string_decode_size(document, value);

    CHECK(size <= sizeof(bytes));
    decoded.document = document;
    decoded.value = value;
    decoded.expected = toml_string_decode(memory_make_span(bytes, size), document, value);
    CHECK((decoded.expected.data != NULL) && (decoded.expected.size == size));
    CHECK(toml_string_match(document, value, decoded.expected));
    CHECK((size == 0) || !toml_string_match(document, value, string_make((const char*)bytes, size - 1)));
    CHECK(test_arena_check(test_decode_call, &decoded, size, 1));
    string_builder_add(builder, decoded.expected);
    return TRUE;
}

static bool32 test_write_scalar(string_builder* builder, toml_document document, u32 value) {
    toml_kind kind = toml_get_kind(document, value);
    toml_time_parts parts;
    i64 integer = 0;
    f64 number = 0;

    switch (kind) {
        case TOML_KIND_FALSE:
        case TOML_KIND_TRUE:
            test_add_text(builder, (kind == TOML_KIND_TRUE) ? "true" : "false");
            return TRUE;
        case TOML_KIND_INTEGER:
            CHECK(toml_number_to_i64(document, value, &integer));
            string_builder_add_i64(builder, integer, 10);
            return TRUE;
        case TOML_KIND_FLOAT:
            CHECK(toml_number_to_f64(document, value, &number));
            string_builder_add_f64(builder, number);
            return TRUE;
        case TOML_KIND_STRING:
            test_add_text(builder, "'");
            CHECK(test_write_characters(builder, document, value));
            test_add_text(builder, "'");
            return TRUE;
        case TOML_KIND_OFFSET_DATE_TIME:
        case TOML_KIND_LOCAL_DATE_TIME:
        case TOML_KIND_LOCAL_DATE:
        case TOML_KIND_LOCAL_TIME: {
            i32 numbers[8];

            CHECK(toml_time_to_parts(document, value, &parts));
            numbers[0] = parts.year;
            numbers[1] = parts.month;
            numbers[2] = parts.day;
            numbers[3] = parts.hour;
            numbers[4] = parts.minute;
            numbers[5] = parts.second;
            numbers[6] = parts.nanosecond;
            numbers[7] = parts.offset_minutes;
            test_add_text(builder, (kind == TOML_KIND_OFFSET_DATE_TIME)  ? "offset"
                                   : (kind == TOML_KIND_LOCAL_DATE_TIME) ? "local"
                                   : (kind == TOML_KIND_LOCAL_DATE)      ? "date"
                                                                         : "time");
            for (usize index = 0; index < ARRAY_COUNT(numbers); index += 1) {
                test_add_text(builder, (index == 0) ? "(" : ",");
                string_builder_add_i64(builder, numbers[index], 10);
            }
            test_add_text(builder, ")");
            return TRUE;
        }
        case TOML_KIND_NONE:
        case TOML_KIND_KEY:
        case TOML_KIND_ARRAY:
        case TOML_KIND_TABLE:
        default:
            return FALSE;
    }
}

/*
 * Writes a value and all values in it. A letter before a table or an array shows its form. The letter is `h` for a
 * header, `d` for a dotted key, and `i` for an implicit table. The function examines the links of the values.
 */
static bool32 test_write_value(string_builder* builder, toml_document document, u32 value) {
    static const char* const FORMS[] = {"", "", "h", "d", "i"};
    const toml_value* item = &document.values.data[value];
    bool32 table = toml_get_kind(document, value) == TOML_KIND_TABLE;
    u32 count = 0;
    u32 last = TOML_VALUE_NONE;

    CHECK(((usize)item->start + item->size) <= document.text.size);
    if (!table && (toml_get_kind(document, value) != TOML_KIND_ARRAY)) {
        CHECK((item->form == TOML_FORM_NONE) && (item->count == 0));
        CHECK(toml_child_first(document, value) == TOML_VALUE_NONE);
        return test_write_scalar(builder, document, value);
    }
    test_add_text(builder, FORMS[item->form]);
    test_add_text(builder, table ? "{" : "[");
    for (u32 child = toml_child_first(document, value); child != TOML_VALUE_NONE;
         child = toml_child_next(document, child)) {
        test_add_text(builder, (count == 0) ? "" : " ");
        CHECK(document.values.data[child].parent == value);
        CHECK(toml_get_key(document, child) == TOML_VALUE_NONE);
        if (table) {
            u8 bytes[256];

            CHECK(toml_get_kind(document, child) == TOML_KIND_KEY);
            CHECK(toml_child_next(document, child) == (child + 1));
            CHECK(toml_get_key(document, child + 1) == child);
            CHECK(toml_find_member(document, value, toml_string_decode(SPAN_FROM_ARRAY(bytes), document, child)) ==
                  (child + 1));
            CHECK(test_write_characters(builder, document, child));
            test_add_text(builder, "=");
            child += 1;
            CHECK(document.values.data[child].parent == value);
        }
        CHECK(test_write_value(builder, document, child));
        last = child;
        count += 1;
    }
    test_add_text(builder, table ? "}" : "]");
    CHECK((item->count == count) && (item->last == last));
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Values
 * ------------------------------------------------------------------------------------------ */

typedef struct test_values_row {
    string text;
    const char* values;
} test_values_row;

static const test_values_row VALUES_ROWS[] = {
    /* Lines, comments, and white space. */
    {TEXT(""), "h{}"},
    {TEXT("\xEF\xBB\xBF"), "h{}"},
    {TEXT("\xEF\xBB\xBF# a\r\nb=1"), "h{b=1}"},
    {TEXT(" \t# \xc3\xa9\tx \"\n\r\n\n  a\t = 1 # b = 2\r\nc=2"), "h{a=1 c=2}"},
    /* Keys. */
    {TEXT("a-_1 = 1\n1234 = 2\n\"a b\" = 3\n'c\\d' = 4\n\"\" = 5\n\"\\u0065\\U0001F600\" = 6"),
     "h{a-_1=1 1234=2 a b=3 c\\d=4 =5 e\xf0\x9f\x98\x80=6}"},
    {TEXT("a.b . 'c.d'\t.\"\" = 1\na.e = 2\n3.14 = 3"), "h{a=d{b=d{c.d=d{=1}} e=2} 3=d{14=3}}"},
    {TEXT("true = 1\ninf = 2\n1979-05-27 = 3"), "h{true=1 inf=2 1979-05-27=3}"},
    /* Integers. */
    {TEXT("a = [0, +0, -0, +99, -17, 1_2_3, 9223372036854775807, -9223372036854775808]"),
     "h{a=[0 0 0 99 -17 123 9223372036854775807 -9223372036854775808]}"},
    {TEXT("a = [0xDEAD_beef, 0o755, 0b1101_0110, 0x0, 0x0000000000000000000007fffffffffffffff]"),
     "h{a=[3735928559 493 214 0 9223372036854775807]}"},
    {TEXT("a = [0b0_111111111111111111111111111111111111111111111111111111111111111, 0x00_01]"),
     "h{a=[9223372036854775807 1]}"},
    /* Floating-point numbers. */
    {TEXT("a = [1.0, +3.1415, -0.01, 5e+22, 1e06, -2E-2, 6.626e-34, 224_617.445_991_228, 1_0e1_0, 0e0, -0.0]"),
     "h{a=[1.0 3.1415 -0.01 5e22 1000000.0 -0.02 6.626e-34 224617.445991228 100000000000.0 0.0 -0.0]}"},
    {TEXT("a = [inf, +inf, -inf, nan, +nan, 9007199254740993.0, 0.000_000_000_000_000_000_000_000_000_1]"),
     "h{a=[inf inf -inf nan nan 9007199254740992.0 1e-28]}"},
    {TEXT("a = true\nb = false"), "h{a=true b=false}"},
    /* Dates and times. */
    {TEXT("a = 1979-05-27T07:32:00Z\nb = 1979-05-27 00:32:00.999999-07:30\nc = 1979-05-27t07:32:00.1234567899z"),
     "h{a=offset(1979,5,27,7,32,0,0,0) b=offset(1979,5,27,0,32,0,999999000,-450) "
     "c=offset(1979,5,27,7,32,0,123456789,0)}"},
    {TEXT("a = 1979-05-27T07:32:00\nb = 0000-02-29 23:59:60.5\nc = 2000-02-29 # d\nd = 9999-12-31"),
     "h{a=local(1979,5,27,7,32,0,0,0) b=local(0,2,29,23,59,60,500000000,0) c=date(2000,2,29,0,0,0,0,0) "
     "d=date(9999,12,31,0,0,0,0,0)}"},
    {TEXT("a = 07:32:00\nb = 00:00:00.000000001\nc = 2024-01-31T12:00:00+23:59"),
     "h{a=time(0,0,0,7,32,0,0,0) b=time(0,0,0,0,0,0,1,0) c=offset(2024,1,31,12,0,0,0,1439)}"},
    /* Strings. */
    {TEXT("a = \"\\b\\t\\n\\f\\r\\\"\\\\\\u00e9\\u4E2D\\U0001f600 #\"\nb = 'C:\\n\"\t'\nc = \"\"\nd = ''"),
     "h{a='\b\t\n\f\r\"\\\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80 #' b='C:\\n\"\t' c='' d=''}"},
    {TEXT("a = \"\"\"\nb\r\n  c\"\"\\\"\"\"\"\"\nb = \"\"\"a \\\n\n \t b\\  \r\n  \"\"\"\nc = \"\"\"\"\"\""),
     "h{a='b\n  c\"\"\"\"' b='a b' c=''}"},
    {TEXT("a = '''\r\nb\\\r\nc''d'''''\nb = '''a'''\nc = '''\n\nb'''"), "h{a='b\\\nc''d''' b='a' c='\nb'}"},
    /* Arrays and inline tables. */
    {TEXT("a = [ # b\n 1 # c\n , 'd', [\r\n], [[ 2.5 ], true,],\n\n]\nb = []"), "h{a=[1 'd' [] [[2.5] true]] b=[]}"},
    {TEXT("a = { }\nb = {c = 1, d.e = [\n1,\n{f = '''\n'''}], d.g = {}}"), "h{a={} b={c=1 d=d{e=[1 {f=''}] g={}}}}"},
    /* Tables. A header defines a table that a different header named before. */
    {TEXT("[a]\n[b.\"c\" . d]\ne = 1\n[b]\nf = 2\n[b.g]"), "h{a=h{} b=h{c=i{d=h{e=1}} f=2 g=h{}}}"},
    {TEXT("[a.b.c]\nd = 1\n[a]\nb.e = 2\n[a.b.f]"), "h{a=h{b=d{c=h{d=1} e=2 f=h{}}}}"},
    {TEXT("[a]\nb.c = 1\n[a.b.d]\ne = 2\n[[a.b.f]]"), "h{a=h{b=d{c=1 d=h{e=2} f=h[h{}]}}}"},
    {TEXT("[[a]]\nb = 1\n[[a]]\n[[a]]\nb = 2\n[a.c]\nd = 3\n[[a.e]]\n[[a.e]]\nf = 4\n[[a]]\n[a.c]"),
     "h{a=h[h{b=1} h{} h{b=2 c=h{d=3} e=h[h{} h{f=4}]} h{c=h{}}]}"},
};

static bool32 test_values_check(void) {
    static test_block block;
    static char written[TEST_TEXT_SIZE];

    for (usize index = 0; index < ARRAY_COUNT(VALUES_ROWS); index += 1) {
        const test_values_row* row = &VALUES_ROWS[index];
        arena memory = arena_make(SPAN_FROM_ARRAY(written));
        string_builder builder = string_builder_start(&memory);
        toml_document document;

        error_code_set(ERROR_CODE_NONE);
        document = test_parse(&block, row->text);
        CHECK((document.values.data != NULL) && (document.defect == TOML_DEFECT_NONE));
        CHECK(test_write_value(&builder, document, 0));
        CHECK(string_match(string_builder_end(&builder), string_from_terminated(row->values)));
    }
    return TRUE;
}

/* The places of keys and values. A path has one name for each step, and `/` divides the names. A name that is a digit
 * in an array is the position of an item. */
typedef struct test_place_row {
    const char* text;
    const char* path;
    /* The text of the key, or NULL for an item. */
    const char* key;
    const char* value;
} test_place_row;

#define TEST_PLACES                                                                                     \
    "a . \"b\" = [ 1, { x = 'y' } ] # c\n[ t.u ] # d\nv = \"\"\"z\"\"\"\n[ t ]\n[[ l . m ]]\n[[l.m]]\n" \
    "n = 1979-05-27 07:32:00Z\n"

static const test_place_row PLACE_ROWS[] = {
    {TEST_PLACES, "a", "a", "a"},
    {TEST_PLACES, "a/b", "\"b\"", "[ 1, { x = 'y' } ]"},
    {TEST_PLACES, "a/b/0", NULL, "1"},
    {TEST_PLACES, "a/b/1", NULL, "{ x = 'y' }"},
    {TEST_PLACES, "a/b/1/x", "x", "'y'"},
    {TEST_PLACES, "t", "t", "[ t ]"},
    {TEST_PLACES, "t/u", "u", "[ t.u ]"},
    {TEST_PLACES, "t/u/v", "v", "\"\"\"z\"\"\""},
    {TEST_PLACES, "l", "l", "l"},
    {TEST_PLACES, "l/m", "m", "[[ l . m ]]"},
    {TEST_PLACES, "l/m/0", NULL, "[[ l . m ]]"},
    {TEST_PLACES, "l/m/1", NULL, "[[l.m]]"},
    {TEST_PLACES, "l/m/1/n", "n", "1979-05-27 07:32:00Z"},
    {TEST_PLACES, "l/m/2", NULL, NULL},
    {TEST_PLACES, "a/c", NULL, NULL},
    {TEST_PLACES, "a.b", NULL, NULL},
    {TEST_PLACES, "a/b/x", NULL, NULL},
};

static bool32 test_places_check(void) {
    static test_block block;

    for (usize index = 0; index < ARRAY_COUNT(PLACE_ROWS); index += 1) {
        const test_place_row* row = &PLACE_ROWS[index];
        toml_document document = test_parse(&block, string_from_terminated(row->text));
        string_parts parts = string_parts_start(string_from_terminated(row->path), STRING_LITERAL("/"));
        string name;
        u32 value = 0;
        u32 key;

        CHECK((document.values.data != NULL) && (document.defect == TOML_DEFECT_NONE));
        CHECK(string_match(toml_get_text(document, 0), document.text));
        while (string_parts_next(&parts, &name)) {
            if (toml_get_kind(document, value) == TOML_KIND_ARRAY) {
                u32 item = toml_child_first(document, value);

                for (char step = '0'; step < name.data[0]; step += 1) {
                    item = toml_child_next(document, item);
                }
                value = item;
            } else {
                value = toml_find_member(document, value, name);
            }
        }
        if (row->value == NULL) {
            CHECK(value == TOML_VALUE_NONE);
            continue;
        }
        CHECK(string_match(toml_get_text(document, value), string_from_terminated(row->value)));
        key = toml_get_key(document, value);
        CHECK((key == TOML_VALUE_NONE) == (row->key == NULL));
        CHECK((row->key == NULL) || string_match(toml_get_text(document, key), string_from_terminated(row->key)));
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Defects
 * ------------------------------------------------------------------------------------------ */

typedef struct test_defect_row {
    string text;
    toml_defect defect;
    /* The position and the size of the defect, and of the first key or table. */
    u16 places[4];
} test_defect_row;

static const test_defect_row DEFECT_ROWS[] = {
    {TEXT("a"), TOML_DEFECT_EQUALS_MISSING, {0, 1, 0, 0}},
    {TEXT("x=1\na . b  \n"), TOML_DEFECT_EQUALS_MISSING, {4, 5, 0, 0}},
    {TEXT("a b = 1"), TOML_DEFECT_EQUALS_MISSING, {0, 1, 0, 0}},
    {TEXT("a = {b}"), TOML_DEFECT_EQUALS_MISSING, {5, 1, 0, 0}},
    {TEXT("\"\"\"a\"\"\" = 1"), TOML_DEFECT_EQUALS_MISSING, {0, 2, 0, 0}},
    {TEXT("= 1"), TOML_DEFECT_KEY_MISSING, {0, 1, 0, 0}},
    {TEXT("a. = 1"), TOML_DEFECT_KEY_MISSING, {3, 1, 0, 0}},
    {TEXT("a..b = 1"), TOML_DEFECT_KEY_MISSING, {2, 1, 0, 0}},
    {TEXT("[]"), TOML_DEFECT_KEY_MISSING, {1, 1, 0, 0}},
    {TEXT("[a.\r\nb]"), TOML_DEFECT_KEY_MISSING, {3, 2, 0, 0}},
    {TEXT("\xc3\xa9 = 1"), TOML_DEFECT_KEY_MISSING, {0, 2, 0, 0}},
    {TEXT("a=1\n\xEF\xBB\xBF"), TOML_DEFECT_KEY_MISSING, {4, 3, 0, 0}},
    {TEXT("a = {b = 1, }"), TOML_DEFECT_KEY_MISSING, {12, 1, 0, 0}},
    {TEXT("a = {b = 1,\n c = 2}"), TOML_DEFECT_KEY_MISSING, {11, 1, 0, 0}},
    {TEXT("["), TOML_DEFECT_END_UNEXPECTED, {1, 0, 0, 0}},
    {TEXT("[a"), TOML_DEFECT_END_UNEXPECTED, {2, 0, 0, 0}},
    {TEXT("a ."), TOML_DEFECT_END_UNEXPECTED, {3, 0, 0, 0}},
    {TEXT("a = [1, # b\n"), TOML_DEFECT_END_UNEXPECTED, {12, 0, 0, 0}},
    {TEXT("a = {b = 1 "), TOML_DEFECT_END_UNEXPECTED, {11, 0, 0, 0}},
    {TEXT("[a\n]"), TOML_DEFECT_CHARACTER_UNEXPECTED, {2, 1, 0, 0}},
    {TEXT("[[a] ]"), TOML_DEFECT_CHARACTER_UNEXPECTED, {4, 1, 0, 0}},
    {TEXT("a = @"), TOML_DEFECT_CHARACTER_UNEXPECTED, {4, 1, 0, 0}},
    {TEXT("a = [,1]"), TOML_DEFECT_CHARACTER_UNEXPECTED, {5, 1, 0, 0}},
    {TEXT("a = [1,,2]"), TOML_DEFECT_CHARACTER_UNEXPECTED, {7, 1, 0, 0}},
    {TEXT("a = [1 2]"), TOML_DEFECT_CHARACTER_UNEXPECTED, {7, 1, 0, 0}},
    {TEXT("a = [1}"), TOML_DEFECT_CHARACTER_UNEXPECTED, {6, 1, 0, 0}},
    {TEXT("a = {b = 1 # c\n}"), TOML_DEFECT_CHARACTER_UNEXPECTED, {11, 1, 0, 0}},
    {TEXT("# a\x01"), TOML_DEFECT_CONTROL_CHARACTER, {3, 1, 0, 0}},
    {TEXT("# a\rb"), TOML_DEFECT_CONTROL_CHARACTER, {3, 1, 0, 0}},
    {TEXT("a = 1\r"), TOML_DEFECT_CONTROL_CHARACTER, {5, 1, 0, 0}},
    {TEXT("a = '\x7f'"), TOML_DEFECT_CONTROL_CHARACTER, {5, 1, 0, 0}},
    {TEXT("a = \"\0\""), TOML_DEFECT_CONTROL_CHARACTER, {5, 1, 0, 0}},
    {TEXT("a = '''\r'''"), TOML_DEFECT_CONTROL_CHARACTER, {7, 1, 0, 0}},
    {TEXT("\0"), TOML_DEFECT_CONTROL_CHARACTER, {0, 1, 0, 0}},
    {TEXT("# \xc3"), TOML_DEFECT_UTF8_INVALID, {2, 1, 0, 0}},
    {TEXT("a = '\xed\xa0\x80'"), TOML_DEFECT_UTF8_INVALID, {5, 1, 0, 0}},
    {TEXT("a\xff = 1"), TOML_DEFECT_EQUALS_MISSING, {0, 1, 0, 0}},
    {TEXT("a = 1 \xff"), TOML_DEFECT_UTF8_INVALID, {6, 1, 0, 0}},
    {TEXT("ab ="), TOML_DEFECT_VALUE_MISSING, {3, 1, 0, 0}},
    {TEXT("ab = # c\n"), TOML_DEFECT_VALUE_MISSING, {3, 1, 0, 0}},
    {TEXT("a = {b =, c = 1}"), TOML_DEFECT_VALUE_MISSING, {7, 1, 0, 0}},
    {TEXT("a = {b = }"), TOML_DEFECT_VALUE_MISSING, {7, 1, 0, 0}},
    {TEXT("a = hello world"), TOML_DEFECT_VALUE_INVALID, {4, 5, 0, 0}},
    {TEXT("a = [True]"), TOML_DEFECT_VALUE_INVALID, {5, 4, 0, 0}},
    {TEXT("a = 012"), TOML_DEFECT_NUMBER_INVALID, {4, 3, 0, 0}},
    {TEXT("a = 1__0"), TOML_DEFECT_NUMBER_INVALID, {4, 4, 0, 0}},
    {TEXT("a = 1_"), TOML_DEFECT_NUMBER_INVALID, {4, 2, 0, 0}},
    {TEXT("a = +0x1"), TOML_DEFECT_NUMBER_INVALID, {4, 4, 0, 0}},
    {TEXT("a = 0XFF"), TOML_DEFECT_NUMBER_INVALID, {4, 4, 0, 0}},
    {TEXT("a = 0b2"), TOML_DEFECT_NUMBER_INVALID, {4, 3, 0, 0}},
    {TEXT("a = 0x_1"), TOML_DEFECT_NUMBER_INVALID, {4, 4, 0, 0}},
    {TEXT("a = .5"), TOML_DEFECT_NUMBER_INVALID, {4, 2, 0, 0}},
    {TEXT("a = 5. # b"), TOML_DEFECT_NUMBER_INVALID, {4, 2, 0, 0}},
    {TEXT("a = 1.e5"), TOML_DEFECT_NUMBER_INVALID, {4, 4, 0, 0}},
    {TEXT("a = 1e"), TOML_DEFECT_NUMBER_INVALID, {4, 2, 0, 0}},
    {TEXT("a = 1._5"), TOML_DEFECT_NUMBER_INVALID, {4, 4, 0, 0}},
    {TEXT("a = -"), TOML_DEFECT_NUMBER_INVALID, {4, 1, 0, 0}},
    {TEXT("a = 9223372036854775808"), TOML_DEFECT_INTEGER_OUT_OF_RANGE, {4, 19, 0, 0}},
    {TEXT("a = -9223372036854775809"), TOML_DEFECT_INTEGER_OUT_OF_RANGE, {4, 20, 0, 0}},
    {TEXT("a = 0x8000000000000000"), TOML_DEFECT_INTEGER_OUT_OF_RANGE, {4, 18, 0, 0}},
    {TEXT("a = 0b11111111111111111111111111111111111111111111111111111111111111111"),
     TOML_DEFECT_INTEGER_OUT_OF_RANGE,
     {4, 67, 0, 0}},
    {TEXT("a = 1900-02-29"), TOML_DEFECT_TIME_INVALID, {4, 10, 0, 0}},
    {TEXT("a = 2021-04-31"), TOML_DEFECT_TIME_INVALID, {4, 10, 0, 0}},
    {TEXT("a = 2021-00-01"), TOML_DEFECT_TIME_INVALID, {4, 10, 0, 0}},
    {TEXT("a = 2021-13-01"), TOML_DEFECT_TIME_INVALID, {4, 10, 0, 0}},
    {TEXT("a = 2021-1-1"), TOML_DEFECT_TIME_INVALID, {4, 8, 0, 0}},
    {TEXT("a = 2021-01-01 7:00:00"), TOML_DEFECT_TIME_INVALID, {4, 18, 0, 0}},
    {TEXT("a = 2021-01-01T"), TOML_DEFECT_TIME_INVALID, {4, 11, 0, 0}},
    {TEXT("a = 24:00:00"), TOML_DEFECT_TIME_INVALID, {4, 8, 0, 0}},
    {TEXT("a = 12:60:00"), TOML_DEFECT_TIME_INVALID, {4, 8, 0, 0}},
    {TEXT("a = 12:00:61"), TOML_DEFECT_TIME_INVALID, {4, 8, 0, 0}},
    {TEXT("a = 12:00"), TOML_DEFECT_TIME_INVALID, {4, 5, 0, 0}},
    {TEXT("a = 12:00:00."), TOML_DEFECT_TIME_INVALID, {4, 9, 0, 0}},
    {TEXT("a = 12:00:00Z"), TOML_DEFECT_TIME_INVALID, {4, 9, 0, 0}},
    {TEXT("a = 2021-01-01T12:00:00+24:00"), TOML_DEFECT_TIME_INVALID, {4, 25, 0, 0}},
    {TEXT("a = \"b\nc = 1"), TOML_DEFECT_STRING_NOT_CLOSED, {4, 2, 0, 0}},
    {TEXT("a = 'b"), TOML_DEFECT_STRING_NOT_CLOSED, {4, 2, 0, 0}},
    {TEXT("a = \"b\\"), TOML_DEFECT_STRING_NOT_CLOSED, {4, 3, 0, 0}},
    {TEXT("a = \"\"\"b\"\"\nc = 1\n"), TOML_DEFECT_STRING_NOT_CLOSED, {4, 3, 0, 0}},
    {TEXT("'a\n' = 1"), TOML_DEFECT_STRING_NOT_CLOSED, {0, 2, 0, 0}},
    {TEXT("a = \"b\\e\""), TOML_DEFECT_ESCAPE_INVALID, {6, 2, 0, 0}},
    {TEXT("a = \"\\/\""), TOML_DEFECT_ESCAPE_INVALID, {5, 2, 0, 0}},
    {TEXT("a = \"\\u12g4\""), TOML_DEFECT_ESCAPE_INVALID, {5, 4, 0, 0}},
    {TEXT("a = \"\\ud800\\udc00\""), TOML_DEFECT_ESCAPE_INVALID, {5, 6, 0, 0}},
    {TEXT("a = \"\\U00110000\""), TOML_DEFECT_ESCAPE_INVALID, {5, 10, 0, 0}},
    {TEXT("a = \"\"\"\\ b\n\"\"\""), TOML_DEFECT_ESCAPE_INVALID, {7, 2, 0, 0}},
    {TEXT("a = 1 b = 2"), TOML_DEFECT_LINE_END_MISSING, {6, 1, 0, 0}},
    {TEXT("[a] b = 2"), TOML_DEFECT_LINE_END_MISSING, {4, 1, 0, 0}},
    {TEXT("a = \"\"\"\"\"\"\"\"\"\""), TOML_DEFECT_LINE_END_MISSING, {12, 1, 0, 0}},
    {TEXT("a = 2021-01-01 b"), TOML_DEFECT_LINE_END_MISSING, {15, 1, 0, 0}},
    /* A member that has the key of a different member. */
    {TEXT("ab = 1\n\"\\u0061b\" = 2"), TOML_DEFECT_KEY_REPEATED, {7, 9, 0, 2}},
    {TEXT("[a]\nb.c = 1\nb.c = 2"), TOML_DEFECT_KEY_REPEATED, {14, 1, 6, 1}},
    {TEXT("a.b = 1\na = 2"), TOML_DEFECT_KEY_REPEATED, {8, 1, 0, 1}},
    {TEXT("[a.b]\n[a]\nb = 1"), TOML_DEFECT_KEY_REPEATED, {10, 1, 0, 5}},
    {TEXT("a = {b = 1, 'b' = 2}"), TOML_DEFECT_KEY_REPEATED, {12, 3, 5, 1}},
    {TEXT("a = [{b.c = 1, b = 2}]"), TOML_DEFECT_KEY_REPEATED, {15, 1, 6, 1}},
    {TEXT("a = 1\n[a]"), TOML_DEFECT_KEY_REPEATED, {6, 3, 0, 1}},
    {TEXT("a = 1\n[[a]]"), TOML_DEFECT_KEY_REPEATED, {6, 5, 0, 1}},
    /* A header that defines a table again. */
    {TEXT("[a]\n[b]\n[ a ]"), TOML_DEFECT_TABLE_REPEATED, {8, 5, 0, 3}},
    {TEXT("[a.b]\n[a]\n[a]"), TOML_DEFECT_TABLE_REPEATED, {10, 3, 6, 3}},
    {TEXT("[a]\nb.c = 1\n[a.b]"), TOML_DEFECT_TABLE_REPEATED, {12, 5, 4, 1}},
    {TEXT("a = {}\n[a]"), TOML_DEFECT_TABLE_REPEATED, {7, 3, 0, 1}},
    {TEXT("[[a]]\n[a]"), TOML_DEFECT_TABLE_REPEATED, {6, 3, 0, 5}},
    {TEXT("[a]\n[[a]]"), TOML_DEFECT_TABLE_REPEATED, {4, 5, 0, 3}},
    {TEXT("[a.b]\n[[a]]"), TOML_DEFECT_TABLE_REPEATED, {6, 5, 1, 1}},
    {TEXT("[[a]]\n[a.b]\n[a.b]"), TOML_DEFECT_TABLE_REPEATED, {12, 5, 6, 5}},
    /* A part of a key that is not a table. */
    {TEXT("a = 1\na.b = 2"), TOML_DEFECT_KEY_NOT_TABLE, {6, 1, 0, 1}},
    {TEXT("a.b = 1\na.b.c.d = 2"), TOML_DEFECT_KEY_NOT_TABLE, {10, 1, 2, 1}},
    {TEXT("a = 1\n[a.b]"), TOML_DEFECT_KEY_NOT_TABLE, {7, 1, 0, 1}},
    {TEXT("a = []\na.b = 2"), TOML_DEFECT_KEY_NOT_TABLE, {7, 1, 0, 1}},
    /* A table or an array that has all its values. */
    {TEXT("a = {b = {}}\na.c = 2"), TOML_DEFECT_TABLE_CLOSED, {13, 1, 0, 1}},
    {TEXT("a = {b = {}, b.c = 2}"), TOML_DEFECT_TABLE_CLOSED, {13, 1, 5, 1}},
    {TEXT("a = {}\n[a.b]"), TOML_DEFECT_TABLE_CLOSED, {8, 1, 0, 1}},
    {TEXT("a = [{}]\n[a.b]"), TOML_DEFECT_TABLE_CLOSED, {10, 1, 0, 1}},
    {TEXT("a = [{}]\n[[a]]"), TOML_DEFECT_TABLE_CLOSED, {9, 5, 0, 1}},
    {TEXT("[a.b]\n[a]\nb.c = 1"), TOML_DEFECT_TABLE_CLOSED, {10, 1, 0, 5}},
    {TEXT("[[a.b]]\n[a]\nb.c = 1"), TOML_DEFECT_TABLE_CLOSED, {12, 1, 0, 7}},
    /* A defect of the grammar comes before a conflict. */
    {TEXT("a = 1\na = 2\nb"), TOML_DEFECT_EQUALS_MISSING, {12, 1, 0, 0}},
};

static bool32 test_defect_is(toml_document document, const test_defect_row* row) {
    CHECK((document.values.data != NULL) && (document.values.size == 0));
    CHECK(document.defect == row->defect);
    CHECK((document.defect_position == row->places[0]) && (document.defect_size == row->places[1]));
    CHECK((document.first_position == row->places[2]) && (document.first_size == row->places[3]));
    return TRUE;
}

static bool32 test_defects_check(void) {
    static test_block block;

    for (usize index = 0; index < ARRAY_COUNT(DEFECT_ROWS); index += 1) {
        const test_defect_row* row = &DEFECT_ROWS[index];
        arena memory = test_arena_make(4, 4, FALSE);
        toml_document document;

        /* A defect is not a failure, thus the error code stays the same. */
        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK(test_defect_is(test_parse(&block, row->text), row));
        CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);

        /* A defect of the grammar needs no memory. */
        document = toml_parse_in_arena(&memory, row->text);
        if (row->defect < TOML_DEFECT_KEY_REPEATED) {
            CHECK(toml_parse_size(row->text) == 0);
            CHECK(test_defect_is(document, row));
            CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);
        } else {
            CHECK((document.values.data == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
        }
        CHECK(memory.used == 4);
    }
    return TRUE;
}

/* The deepest nesting, and one level more: parts of a key, parts of a header, arrays, and inline tables. */
static bool32 test_nesting_check(void) {
    static test_block block;
    static char bytes[TEST_TEXT_SIZE];
    /* The start, the part that comes for each level, the middle, and the end for each level. */
    static const char* const FORMS[][4] = {
        {"", "a.", "b = 1", ""}, {"[a", ".a", "]", ""},       {"[[a", ".a", "]]\nb = 1", ""},
        {"a = ", "[", "", "]"},  {"a = ", "{a = ", "1", "}"}, {"[a]\nb.c = ", "[", "", "]"},
    };
    /* The levels that the root and the start take. */
    static const usize LEVELS[] = {1, 2, 2, 1, 1, 3};

    for (usize index = 0; index < ARRAY_COUNT(FORMS); index += 1) {
        for (usize more = 0; more < 2; more += 1) {
            arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
            string_builder builder = string_builder_start(&memory);
            usize count = (TOML_NESTING_MAX - LEVELS[index]) + more;
            toml_document document;

            test_add_text(&builder, FORMS[index][0]);
            string_builder_add_repeat(&builder, string_from_terminated(FORMS[index][1]), count);
            test_add_text(&builder, FORMS[index][2]);
            string_builder_add_repeat(&builder, string_from_terminated(FORMS[index][3]), count);
            document = test_parse(&block, string_builder_end(&builder));
            CHECK(document.values.data != NULL);
            CHECK(document.defect == ((more == 0) ? TOML_DEFECT_NONE : TOML_DEFECT_NESTING_TOO_DEEP));
            CHECK(document.defect_size == more);
        }
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Arguments and failures
 * ------------------------------------------------------------------------------------------ */

static bool32 test_access_check(void) {
    static test_block block;
    toml_document document = test_parse(&block, STRING_LITERAL("a = 'b'\nc = 1\nd = 1.5\ne = 07:32:00\nf = 1e400"));
    u32 text = toml_find_member(document, 0, STRING_LITERAL("a"));
    u32 integer = toml_find_member(document, 0, STRING_LITERAL("c"));
    u32 fraction = toml_find_member(document, 0, STRING_LITERAL("d"));
    u32 time = toml_find_member(document, 0, STRING_LITERAL("e"));
    u32 large = toml_find_member(document, 0, STRING_LITERAL("f"));
    char bytes[8];
    toml_time_parts parts;
    i64 signed_result = 77;
    f64 float_result = 0.75;

    CHECK(document.values.data != NULL);
    CHECK(toml_get_kind(document, TOML_VALUE_NONE) == TOML_KIND_NONE);
    CHECK(toml_child_first(document, TOML_VALUE_NONE) == TOML_VALUE_NONE);
    CHECK(toml_child_next(document, TOML_VALUE_NONE) == TOML_VALUE_NONE);
    CHECK(toml_find_member(document, TOML_VALUE_NONE, STRING_LITERAL("a")) == TOML_VALUE_NONE);
    CHECK(toml_find_member(document, text, STRING_LITERAL("a")) == TOML_VALUE_NONE);
    CHECK(toml_find_member(document, 0, STRING_LITERAL("")) == TOML_VALUE_NONE);
    CHECK((toml_get_key(document, TOML_VALUE_NONE) == TOML_VALUE_NONE) &&
          (toml_get_key(document, 0) == TOML_VALUE_NONE));
    CHECK(!toml_string_match(document, TOML_VALUE_NONE, STRING_LITERAL("")));
    CHECK(!toml_string_match(document, integer, STRING_LITERAL("1")));

#define CHECK_FAILURE(Failure, Code)       \
    do {                                   \
        error_code_set(ERROR_CODE_NONE);   \
        CHECK(Failure);                    \
        CHECK(error_code_get() == (Code)); \
    } while (0)

    CHECK_FAILURE(toml_get_text(document, TOML_VALUE_NONE).data == NULL, ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_string_decode_size(document, integer) == TOML_SIZE_INVALID, ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_string_decode(SPAN_FROM_ARRAY(bytes), document, integer).data == NULL,
                  ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_string_decode(memory_make_span(NULL, 8), document, text).data == NULL,
                  ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_string_decode(memory_make_span(bytes, 0), document, text).data == NULL,
                  ERROR_CODE_SPAN_TOO_SMALL);
    CHECK_FAILURE(!toml_number_to_i64(document, integer, NULL), ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(!toml_number_to_i64(document, fraction, &signed_result), ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(!toml_number_to_i64(document, TOML_VALUE_NONE, &signed_result), ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(!toml_number_to_f64(document, fraction, NULL), ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(!toml_number_to_f64(document, text, &float_result), ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(!toml_number_to_f64(document, large, &float_result), ERROR_CODE_NUMBER_OUT_OF_RANGE);
    CHECK_FAILURE(!toml_time_to_parts(document, time, NULL), ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(!toml_time_to_parts(document, integer, &parts), ERROR_CODE_ARGUMENT_INVALID);
    CHECK((signed_result == 77) && (float_result > 0.7) && (float_result < 0.8));

    /* An integer is also a number with no fraction. */
    CHECK(toml_number_to_f64(document, integer, &float_result) && (float_result > 0.9) && (float_result < 1.1));
    return TRUE;
}

static bool32 test_parse_failures_check(void) {
    static test_block block;
    static char bytes[256];
    string text = STRING_LITERAL("a = 1\nb = [2]");
    usize size = toml_parse_size(text);
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));

    CHECK(size == (6 * sizeof(toml_value)));
    memory_fill(block.bytes, TEST_GUARD, sizeof(block.bytes));
    CHECK_FAILURE(toml_parse(memory_make_span(NULL, size), text).values.data == NULL, ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_parse(SPAN_FROM_ARRAY(block.bytes), string_make(NULL, 1)).values.data == NULL,
                  ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_parse_size(string_make(NULL, 1)) == TOML_SIZE_INVALID, ERROR_CODE_ARGUMENT_INVALID);
    CHECK_FAILURE(toml_parse(memory_make_span(block.bytes, size - 1), text).values.data == NULL,
                  ERROR_CODE_SPAN_TOO_SMALL);
    CHECK_FAILURE(toml_parse(memory_make_span(block.bytes + 1, size), text).values.data == NULL,
                  ERROR_CODE_SPAN_MISALIGNED);
    for (usize index = 0; index < sizeof(block.bytes); index += 1) {
        CHECK(block.bytes[index] == TEST_GUARD);
    }
    memory_copy(block.bytes + size - 1, text.data, text.size);
    CHECK_FAILURE(
        toml_parse(memory_make_span(block.bytes, size), string_make((const char*)block.bytes + size - 1, text.size))
                .values.data == NULL,
        ERROR_CODE_SPAN_OVERLAP);
    memory_copy(bytes + 128, text.data, text.size);
    CHECK_FAILURE(toml_parse_in_arena(&memory, string_make(bytes + 128, text.size)).values.data == NULL,
                  ERROR_CODE_SPAN_OVERLAP);
    CHECK(memory.used == 0);
    /* A size of the destination that is larger than the result is correct: a header can name a known table. */
    CHECK(toml_parse_size(STRING_LITERAL("[a.b]\n[a.c]")) == (9 * sizeof(toml_value)));
    CHECK(test_parse(&block, STRING_LITERAL("[a.b]\n[a.c]")).values.size == 7);
    return TRUE;
}

/* Many keys in one table and in many tables. A search of all keys for each key takes too long for this test. */
static bool32 test_many_keys_check(void) {
    static toml_value values[(6 * TEST_KEY_COUNT) + 1];
    static char bytes[40 * TEST_KEY_COUNT];
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    string_builder builder = string_builder_start(&memory);
    toml_document document;
    char name[16];

    for (u32 index = 0; index < TEST_KEY_COUNT; index += 1) {
        test_add_text(&builder, "key_");
        string_builder_add_u64(&builder, index, 10);
        test_add_text(&builder, " = 1\n");
    }
    for (u32 index = 0; index < TEST_KEY_COUNT; index += 1) {
        test_add_text(&builder, "[table_");
        string_builder_add_u64(&builder, index, 10);
        test_add_text(&builder, "]\nkey = 1\n");
    }
    document = toml_parse(memory_make_span(values, sizeof(values)), string_builder_end(&builder));
    CHECK((document.defect == TOML_DEFECT_NONE) && (document.values.size == ARRAY_COUNT(values)));
    CHECK(document.values.data[0].count == (2 * TEST_KEY_COUNT));
    for (u32 index = 0; index < TEST_KEY_COUNT; index += 1) {
        memory_copy(name, "key_", 4);
        CHECK(
            toml_find_member(document, 0,
                             string_make(name, 4 + string_from_u64(memory_make_span(name + 4, 12), index, 10).size)) ==
            ((2 * index) + 2));
    }
    CHECK(toml_find_member(document, 0, STRING_LITERAL("key_20000")) == TOML_VALUE_NONE);
    CHECK(toml_find_member(document, 0, STRING_LITERAL("key")) == TOML_VALUE_NONE);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Fuzzer tests
 * ------------------------------------------------------------------------------------------ */

static const string SAMPLE = TEXT(
    "# \xc3\xa9\n\"a\\u00e9\".b = \"x\\n\\U0001F600\"\r\n[c.'d']\ne = [ 1, 0xff, -2.5e-3, [ inf ], ] # f\n"
    "g = { h = true, i.j = 1979-05-27 07:32:00.5-07:00 }\n[[k]]\nl = \"\"\"\nm\\\n  n\"\"\"\"\"\n[[k]]\n"
    "o = '''\r\np''q'''\n[k.r]\ns = 07:32:00\n[c]\nt = {}\n");

/* Makes sure that the bytes after a text have no effect: the parse does not read them. */
static bool32 test_text_check(char* bytes, usize size) {
    static const char ENDS[] = "\"'\n]}=10\xBF";
    static test_block blocks[2];
    toml_document first;

    bytes[size] = '\0';
    first = test_parse(&blocks[0], string_make(bytes, size));
    CHECK(first.values.data != NULL);
    CHECK((first.defect == TOML_DEFECT_NONE) || ((first.defect_position + first.defect_size) <= size));
    CHECK((first.defect >= TOML_DEFECT_KEY_REPEATED) == (first.first_size > 0));
    for (usize index = 0; index < (sizeof(ENDS) - 1); index += 1) {
        toml_document second;

        bytes[size] = ENDS[index];
        second = toml_parse(SPAN_FROM_ARRAY(blocks[1].bytes), string_make(bytes, size));
        CHECK(test_document_match(first, second));
    }
    return TRUE;
}

/* The text stops at each byte. */
static bool32 test_ends_check(void) {
    char bytes[512];

    CHECK((SAMPLE.size + 1) <= sizeof(bytes));
    for (usize size = 0; size <= SAMPLE.size; size += 1) {
        memory_copy(bytes, SAMPLE.data, SAMPLE.size);
        CHECK(test_text_check(bytes, size));
    }
    return TRUE;
}

static u32 test_random_next(u32* state) {
    u32 value = *state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

/* Changes some bytes of a correct text. A correct result has correct links. */
static bool32 test_changes_check(void) {
    static const char BYTES[] = "\"'\\[]{}=.,#\n\r\t \0_+-:0179abcegkTZ\xc3\xa9\xff";
    static test_block block;
    static char written[TEST_TEXT_SIZE];
    char bytes[512];
    u32 state = 0x2F6E2B1u;
    usize correct = 0;

    for (usize test = 0; test < TEST_FUZZ_CASES; test += 1) {
        usize size = SAMPLE.size;
        usize count = 1 + (test_random_next(&state) % 3u);
        toml_document document;

        memory_copy(bytes, SAMPLE.data, size);
        for (usize change = 0; change < count; change += 1) {
            usize at = test_random_next(&state) % size;

            if ((test_random_next(&state) % 4u) == 0) {
                memory_move(bytes + at, bytes + at + 1, size - at - 1);
                size -= 1;
            } else {
                bytes[at] = BYTES[test_random_next(&state) % (sizeof(BYTES) - 1)];
            }
        }
        if ((test % 64) == 0) {
            CHECK(test_text_check(bytes, size));
        }
        document = toml_parse(SPAN_FROM_ARRAY(block.bytes), string_make(bytes, size));
        CHECK(document.values.data != NULL);
        if (document.defect == TOML_DEFECT_NONE) {
            correct += 1;
        }
        if ((document.defect == TOML_DEFECT_NONE) && ((correct % 16) == 0)) {
            arena memory = arena_make(SPAN_FROM_ARRAY(written));
            string_builder builder = string_builder_start(&memory);

            CHECK(test_write_value(&builder, document, 0));
            CHECK(string_builder_end(&builder).data != NULL);
        }
    }
    return correct > (TEST_FUZZ_CASES / 16);
}

static test_function* const TESTS[] = {
    test_values_check,         test_places_check,    test_defects_check, test_nesting_check, test_access_check,
    test_parse_failures_check, test_many_keys_check, test_ends_check,    test_changes_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
