/**
 * @file
 * Tests of the hash functions and of the maps.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * The tests with random operations keep a list of the keys and their values. They compare each map
 * with a search through all of that list.
 */

#include "shmo/map.h"

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/hash.h"
#include "shmo/memory_utilities.h"
#include "test.h"

#define TEST_KEY_COUNT 300
#define TEST_ROUNDS 4000
#define TEST_KEY_SIZE 6

/* The keys and the values that a map must have, in the sequence of the first use of each key. */
typedef struct test_model {
    u32 keys[TEST_KEY_COUNT];
    u64 values[TEST_KEY_COUNT];
    usize count;
} test_model;

static u8 test_memory[MEGABYTES(1)];

/* The bytes of the string keys. */
static char test_key_bytes[TEST_KEY_COUNT][TEST_KEY_SIZE];

static u32 test_random_next(u32* state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static usize test_model_find(const test_model* model, u32 key) {
    for (usize index = 0; index < model->count; index += 1) {
        if (model->keys[index] == key) {
            return index;
        }
    }
    return model->count;
}

static void test_model_set(test_model* model, u32 key, u64 value) {
    usize index = test_model_find(model, key);

    if (index == model->count) {
        model->keys[index] = key;
        model->count += 1;
    }
    model->values[index] = value;
}

/* Gives different strings for different numbers. Many keys are the start of another key, and one key has no bytes. */
static string test_get_key(u32 number) {
    char* bytes = test_key_bytes[number];
    usize size = 0;

    for (u32 rest = number; rest > 0; rest = (rest - 1) / 3) {
        bytes[size] = "ab\0"[(rest - 1) % 3];
        size += 1;
    }
    return string_make(bytes, size);
}

/* Spreads the numbers of the keys: small numbers, numbers with only high bits, and the largest numbers. */
static u64 test_get_number_key(u32 number) {
    switch (number % 3) {
        case 0:
            return number;
        case 1:
            return (u64)number << 48;
        default:
            return ~(u64)number;
    }
}

static bool32 test_hash_check(void) {
    static const char WHOLE[] = "the parts of a text";

    /* The known values of FNV-1a. */
    CHECK(hash_string(string_make(NULL, 0)) == (u64)0xCBF29CE484222325u);
    CHECK(hash_string(STRING_LITERAL("a")) == (u64)0xAF63DC4C8601EC8Cu);
    CHECK(hash_string(STRING_LITERAL("foobar")) == (u64)0x85944171F73967E8u);
    CHECK(hash_string(STRING_LITERAL("\xFF")) == ((HASH_START ^ 0xFFu) * (u64)0x100000001B3u));

    for (usize split = 0; split < sizeof(WHOLE); split += 1) {
        u64 hash = hash_add_bytes(HASH_START, WHOLE, split);

        CHECK(hash_add_bytes(hash, WHOLE + split, sizeof(WHOLE) - split) ==
              hash_add_bytes(HASH_START, WHOLE, sizeof(WHOLE)));
    }

    /* The first numbers of the generator SplitMix64 for the seeds 0 and 1234567. */
    CHECK(hash_add_u64(0, (u64)0x9E3779B97F4A7C15u) == (u64)0xE220A8397B1DCDAFu);
    CHECK(hash_add_u64(0, (u64)0x9E3779B97F4A7C15u + 1234567u) == (u64)6457827717110365317u);
    CHECK(hash_add_u64((u64)0x9E3779B97F4A7C15u, 0) == (u64)0xE220A8397B1DCDAFu);
    CHECK(hash_add_u64(hash_add_u64(HASH_START, 1), 2) != hash_add_u64(hash_add_u64(HASH_START, 2), 1));
    return TRUE;
}

static bool32 test_string_map_is(const string_map* map, const test_model* model) {
    CHECK(map->count == model->count);
    for (usize index = 0; index < model->count; index += 1) {
        CHECK(string_match(map->entries[index].key, test_get_key(model->keys[index])));
        CHECK(map->entries[index].value == model->values[index]);
    }
    for (u32 key = 0; key < TEST_KEY_COUNT; key += 1) {
        usize index = test_model_find(model, key);
        u64 value = 987654321;

        CHECK(string_map_find(map, test_get_key(key), &value) == (index < model->count));
        CHECK(value == ((index < model->count) ? model->values[index] : 987654321u));
        CHECK(string_map_find(map, test_get_key(key), NULL) == (index < model->count));
    }
    return TRUE;
}

static bool32 test_u64_map_is(const u64_map* map, const test_model* model) {
    CHECK(map->count == model->count);
    for (usize index = 0; index < model->count; index += 1) {
        CHECK(map->entries[index].key == test_get_number_key(model->keys[index]));
        CHECK(map->entries[index].value == model->values[index]);
    }
    for (u32 key = 0; key < TEST_KEY_COUNT; key += 1) {
        usize index = test_model_find(model, key);
        u64 value = 987654321;

        CHECK(u64_map_find(map, test_get_number_key(key), &value) == (index < model->count));
        CHECK(value == ((index < model->count) ? model->values[index] : 987654321u));
        CHECK(u64_map_find(map, test_get_number_key(key), NULL) == (index < model->count));
    }
    return TRUE;
}

/* Random keys get random values. Other memory of the arena comes between the blocks of the maps. */
static bool32 test_random_check(void) {
    static const usize COUNTS[] = {0, 1, 7, 8, 9, 100, TEST_KEY_COUNT};
    static test_model model;
    u32 state = 0x1234567u;

    for (usize index = 0; index < ARRAY_COUNT(COUNTS); index += 1) {
        arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
        string_map strings = string_map_make(&memory, COUNTS[index]);
        u64_map numbers = u64_map_make(&memory, COUNTS[index]);
        usize start = memory.used;

        CHECK((strings.entries != NULL) && (numbers.entries != NULL));
        model.count = 0;
        CHECK(test_string_map_is(&strings, &model) && test_u64_map_is(&numbers, &model));
        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        for (usize round = 0; round < TEST_ROUNDS; round += 1) {
            u32 key = test_random_next(&state) % ((round < 40) ? 12u : TEST_KEY_COUNT);
            u64 value = ((u64)test_random_next(&state) << 32) | test_random_next(&state);
            u8* other = ARENA_ALLOCATE_ARRAY(&memory, u8, 3);

            CHECK(other != NULL);
            memory_fill(other, 0xEE, 3);
            test_model_set(&model, key, value);
            CHECK(string_map_set(&strings, test_get_key(key), value));
            CHECK(u64_map_set(&numbers, test_get_number_key(key), value));
            CHECK((other[0] == 0xEE) && (other[1] == 0xEE) && (other[2] == 0xEE));
            if ((round < 60) || ((round % 500) == 0)) {
                CHECK(test_string_map_is(&strings, &model) && test_u64_map_is(&numbers, &model));
            }
        }
        CHECK(error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK((model.count == TEST_KEY_COUNT) && test_string_map_is(&strings, &model));
        CHECK(test_u64_map_is(&numbers, &model));

        /* A map that has memory for all its keys from the start takes no more. */
        if (COUNTS[index] == TEST_KEY_COUNT) {
            CHECK(memory.used == (start + (3 * TEST_ROUNDS)));
        }
    }
    return TRUE;
}

/* A map that cannot grow stays the same, and it grows again when the arena has room. */
static bool32 test_full_check(void) {
    for (usize room = 0; room < 2000; room += 13) {
        arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
        static test_model model;
        string_map strings = string_map_make(&memory, 5);
        u64_map numbers = u64_map_make(&memory, 5);
        bool32 strings_full = FALSE;
        bool32 numbers_full = FALSE;

        CHECK((strings.entries != NULL) && (numbers.entries != NULL));
        memory.size = memory.used + room;
        model.count = 0;
        for (u32 key = 0; key < 60; key += 1) {
            usize used = memory.used;

            error_code_set(ERROR_CODE_NONE);
            if (!string_map_set(&strings, test_get_key(key), key + 5u)) {
                CHECK((error_code_get() == ERROR_CODE_ARENA_FULL) && (memory.used == used));
                strings_full = TRUE;
                break;
            }
            used = memory.used;
            if (!u64_map_set(&numbers, test_get_number_key(key), key + 5u)) {
                CHECK((error_code_get() == ERROR_CODE_ARENA_FULL) && (memory.used == used));
                numbers_full = TRUE;
                break;
            }
            test_model_set(&model, key, key + 5u);
        }
        CHECK(strings_full || numbers_full);
        CHECK(!strings_full || test_string_map_is(&strings, &model));
        CHECK(!numbers_full || test_u64_map_is(&numbers, &model));

        /* A key that the map has gets a new value, also when the arena is full. */
        CHECK(u64_map_set(&numbers, test_get_number_key(2), 99) && string_map_set(&strings, test_get_key(2), 99));
        test_model_set(&model, 2, 99);
        memory.size = sizeof(test_memory);
        for (u32 key = (u32)strings.count; key < 80; key += 1) {
            CHECK(string_map_set(&strings, test_get_key(key), key));
        }
        for (u32 key = (u32)numbers.count; key < 80; key += 1) {
            CHECK(u64_map_set(&numbers, test_get_number_key(key), key));
        }
        for (u32 key = (u32)model.count; key < 80; key += 1) {
            test_model_set(&model, key, key);
        }
        if (strings_full) {
            CHECK(test_string_map_is(&strings, &model));
        }
        if (numbers_full) {
            CHECK(test_u64_map_is(&numbers, &model));
        }
    }
    return TRUE;
}

/* The memory of a map that grows is less than two times the memory of its last block. */
static bool32 test_growth_check(void) {
    arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
    arena other = arena_make(memory_make_span(test_memory + (sizeof(test_memory) / 2), sizeof(test_memory) / 2));
    u64_map map = u64_map_make(&memory, 0);

    CHECK((map.entries != NULL) && (memory.used == 0));
    for (u64 key = 0; key < 5000; key += 1) {
        CHECK(u64_map_set(&map, key * 1024u, key));
    }
    CHECK(u64_map_make(&other, map.capacity).entries != NULL);
    CHECK(memory.used < (2 * other.used));
    for (u64 key = 0; key < 5000; key += 1) {
        u64 value = 1;

        CHECK(u64_map_find(&map, key * 1024u, &value) && (value == key));
        CHECK(!u64_map_find(&map, (key * 1024u) + 1u, NULL));
    }
    return TRUE;
}

/* Two different keys with one hash value are two keys. The test gives the entry of the first key the hash value of each
 * other key, thus some of the searches read that entry. */
static bool32 test_equal_hashes_check(void) {
    arena memory = arena_make(SPAN_FROM_ARRAY(test_memory));
    string_map map = string_map_make(&memory, 1);
    string first = test_get_key(1);
    u64 value = 6;
    u32 same_slot = 0;

    CHECK(string_map_set(&map, first, 5));
    for (u32 key = 2; key < TEST_KEY_COUNT; key += 1) {
        u64 hash = hash_string(test_get_key(key));

        map.entries[0].hash = hash;
        CHECK(!string_map_find(&map, test_get_key(key), &value) && (value == 6));
        same_slot += (u32)(((hash ^ (hash >> 32) ^ hash_string(first) ^ (hash_string(first) >> 32)) & 1u) == 0);
    }
    CHECK((same_slot > 50) && (map.slot_mask == 1));
    return TRUE;
}

static bool32 test_failures_check(void) {
    static const usize INCORRECT[] = {MAP_COUNT_MAX + 1, USIZE_MAX};
    arena memory = arena_make(memory_make_span(test_memory, 400));
    arena none = arena_make(memory_make_span(NULL, 0));
    string_map strings;
    u64_map numbers;

    error_code_set(ERROR_CODE_NONE);
    strings = string_map_make(NULL, 4);
    CHECK((strings.entries == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_map_set(&strings, STRING_LITERAL("a"), 1) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    CHECK(!string_map_find(&strings, STRING_LITERAL("a"), NULL));
    error_code_set(ERROR_CODE_NONE);
    numbers = u64_map_make(&none, 0);
    CHECK((numbers.entries == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!u64_map_set(&numbers, 1, 1) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    CHECK(!u64_map_find(&numbers, 1, NULL));

    for (usize index = 0; index < ARRAY_COUNT(INCORRECT); index += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK(string_map_make(&memory, INCORRECT[index]).entries == NULL);
        CHECK((error_code_get() == ERROR_CODE_SIZE_OVERFLOW) && (memory.used == 0));
        error_code_set(ERROR_CODE_NONE);
        CHECK(u64_map_make(&memory, INCORRECT[index]).entries == NULL);
        CHECK((error_code_get() == ERROR_CODE_SIZE_OVERFLOW) && (memory.used == 0));
    }

    /* The entries fit and the slots do not fit: the arena gets the memory of the entries back. */
    error_code_set(ERROR_CODE_NONE);
    CHECK(u64_map_make(&memory, 20).entries == NULL);
    CHECK((error_code_get() == ERROR_CODE_ARENA_FULL) && (memory.used == 0));

    strings = string_map_make(&memory, 2);
    CHECK(strings.entries != NULL);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_map_set(&strings, string_make(NULL, 1), 1) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    CHECK(string_map_set(&strings, string_make(NULL, 0), 6) && string_map_find(&strings, STRING_LITERAL(""), NULL));

    /* A key in the free bytes of the arena, and a key in a part of the arena. */
    memory_copy(test_memory + 399, "k", 1);
    error_code_set(ERROR_CODE_NONE);
    CHECK(!string_map_set(&strings, string_make((const char*)test_memory + 399, 1), 1));
    CHECK((error_code_get() == ERROR_CODE_SPAN_OVERLAP) && (strings.count == 1));
    memory.size = 399;
    CHECK(string_map_set(&strings, string_make((const char*)test_memory + 399, 1), 1) && (strings.count == 2));
    return TRUE;
}

static test_function* const TESTS[] = {
    test_hash_check,   test_random_check,       test_full_check,
    test_growth_check, test_equal_hashes_check, test_failures_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
