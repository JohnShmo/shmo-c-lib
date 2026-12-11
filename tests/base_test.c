/**
 * @file
 * Tests of the base layer.
 *
 * This file defines the function `main` of the test program. The exit status is zero if
 * all tests pass. If a test fails, the exit status is the position of that test in `TESTS`.
 * The first test has the position 1. The file test.h contains the parts that do this.
 *
 * The tests read sizes and inputs from `volatile` objects. Thus the C compiler cannot calculate
 * a result at build time, and the program calls the runtime functions.
 */

#include "shmo/base.h"

#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/runtime.h"
#include "test.h"

#define TEST_BLOCK_SIZE 192
#define TEST_GUARD 0xA5
#define TEST_TWO_POWER_63 9223372036854775808.0
#define TEST_TWO_POWER_64 18446744073709551616.0

typedef struct TestRecord {
    u64 values[96];
    u8 tail[37];
} TestRecord;

/* The thread-local block of a thread contains three kinds of objects. Some have an initial
 * value, some start at zero, and some need an alignment. */
static THREAD_LOCAL u32 testThreadWord = 0x12345678;
static THREAD_LOCAL u64 testThreadWide = 0x0123456789ABCDEF;
static THREAD_LOCAL u8 testThreadFlag;
static THREAD_LOCAL u8 testThreadBytes[48];

static void test_block_prepare(u8* block, usize size, u8 seed) {
    for (usize index = 0; index < size; index += 1) {
        block[index] = (u8)(seed + index * 7);
    }
}

static COMPILER_FORCE_INLINE i32 test_value_double(i32 value) { return value * 2; }

static COMPILER_NO_INLINE i32 test_value_classify(i32 value) {
    i32 result = 0;

    switch (value) {
        case 0:
            result += 1;
            COMPILER_FALLTHROUGH;
        case 1:
            result += 1;
            break;
        default:
            result = 10;
            break;
    }
    return result;
}

static bool32 test_macros_check(void) {
    volatile i32 low = -4;
    volatile i32 high = 9;
    volatile usize address = 4097;
    volatile u32 alignment = 4096;
    volatile usize top = USIZE_MAX;
    i32 small = low;
    i32 large = high;
    usize value = address;
    usize far = top - 8190;
    u32 step = alignment;
    i32 unread = 0;

    UNUSED(unread);
    CHECK(MIN(small, large) == -4);
    CHECK(MAX(small, large) == 9);
    CHECK(CLAMP(small, 0, large) == 0);
    CHECK(CLAMP(20, small, large) == 9);
    CHECK(CLAMP(5, small, large) == 5);
    CHECK(IS_POWER_OF_TWO(step));
    CHECK(!IS_POWER_OF_TWO(value));
    CHECK(ALIGN_DOWN(value, step) == 4096);
    CHECK(ALIGN_UP(value, step) == 8192);
    CHECK(ALIGN_DOWN(far, step) == USIZE_MAX - 8191);
    CHECK(ALIGN_UP(far, step) == USIZE_MAX - 4095);
    return TRUE;
}

static bool32 test_compiler_macros_check(void) {
    volatile i32 input = 0;

    ASSERT(input == 0);
    ASSERT_ALWAYS(input == 0);
    CHECK(COMPILER_LIKELY(input == 0));
    CHECK(!COMPILER_UNLIKELY(input != 0));
    CHECK(test_value_classify(input) == 2);
    CHECK(test_value_classify(input + 1) == 1);
    CHECK(test_value_classify(input + 2) == 10);
    CHECK(test_value_double(input + 21) == 42);
    if (input != 0) {
        UNREACHABLE();
    }
    return TRUE;
}

static bool32 test_byte_order_check(void) {
    volatile u32 input = 0x01020304u;
    u32 value = input;
    u8 bytes[4];

    memory_copy(bytes, &value, sizeof(bytes));
    CHECK(bytes[0] == (PLATFORM_ENDIAN_LITTLE ? 0x04 : 0x01));
    CHECK(bytes[3] == (PLATFORM_ENDIAN_LITTLE ? 0x01 : 0x04));
    return TRUE;
}

static bool32 test_float_check(void) {
    volatile f32 quarter = 0.25f;
    volatile f64 half = 0.5;

    CHECK(quarter * 4.0f == 1.0f);
    CHECK(half + half == 1.0);
    return TRUE;
}

static bool32 test_memory_copy_check(void) {
    u8 source[TEST_BLOCK_SIZE];
    u8 destination[TEST_BLOCK_SIZE + 2];
    volatile usize limit = TEST_BLOCK_SIZE;

    test_block_prepare(source, sizeof(source), 3);
    for (usize size = 0; size <= limit; size += 1) {
        memory_fill(destination, TEST_GUARD, sizeof(destination));
        memory_copy(destination + 1, source, size);
        CHECK(destination[0] == TEST_GUARD);
        CHECK(destination[size + 1] == TEST_GUARD);
        for (usize index = 0; index < size; index += 1) {
            CHECK(destination[index + 1] == source[index]);
        }
    }
    return TRUE;
}

static bool32 test_memory_move_check(void) {
    u8 expected[TEST_BLOCK_SIZE];
    u8 block[TEST_BLOCK_SIZE];
    volatile usize limit = 70;

    test_block_prepare(expected, sizeof(expected), 5);
    for (usize shift = 0; shift <= limit; shift += 1) {
        usize size = TEST_BLOCK_SIZE - shift;

        test_block_prepare(block, sizeof(block), 5);
        memory_move(block + shift, block, size);
        for (usize index = 0; index < shift; index += 1) {
            CHECK(block[index] == expected[index]);
        }
        for (usize index = 0; index < size; index += 1) {
            CHECK(block[index + shift] == expected[index]);
        }

        test_block_prepare(block, sizeof(block), 5);
        memory_move(block, block + shift, size);
        for (usize index = 0; index < size; index += 1) {
            CHECK(block[index] == expected[index + shift]);
        }
        for (usize index = size; index < TEST_BLOCK_SIZE; index += 1) {
            CHECK(block[index] == expected[index]);
        }
    }
    return TRUE;
}

static bool32 test_memory_fill_check(void) {
    u8 block[TEST_BLOCK_SIZE + 2];
    volatile usize limit = TEST_BLOCK_SIZE;

    for (usize size = 0; size <= limit; size += 1) {
        memory_fill(block, TEST_GUARD, sizeof(block));
        memory_fill(block + 1, 0x3C, size);
        CHECK(block[0] == TEST_GUARD);
        CHECK(block[size + 1] == TEST_GUARD);
        for (usize index = 0; index < size; index += 1) {
            CHECK(block[index + 1] == 0x3C);
        }

        memory_zero(block + 1, size);
        CHECK(block[0] == TEST_GUARD);
        CHECK(block[size + 1] == TEST_GUARD);
        for (usize index = 0; index < size; index += 1) {
            CHECK(block[index + 1] == 0);
        }
    }
    return TRUE;
}

static bool32 test_memory_compare_check(void) {
    u8 left[TEST_BLOCK_SIZE];
    u8 right[TEST_BLOCK_SIZE];
    volatile usize limit = TEST_BLOCK_SIZE;
    volatile usize none = 0;

    test_block_prepare(left, sizeof(left), 11);
    test_block_prepare(right, sizeof(right), 11);
    CHECK(memory_compare(left, right, none) == 0);
    CHECK(memory_match(left, right, none));
    CHECK(memory_compare(left, right, limit) == 0);
    CHECK(memory_match(left, right, limit));

    for (usize index = 0; index < limit; index += 1) {
        u8 saved = left[index];

        left[index] = 0x7F;
        right[index] = 0x80;
        CHECK(memory_compare(left, right, limit) < 0);
        CHECK(memory_compare(right, left, limit) > 0);
        CHECK(!memory_match(left, right, limit));
        CHECK(memory_match(left, right, index));
        CHECK(memory_match(left + index + 1, right + index + 1, limit - index - 1));
        left[index] = saved;
        right[index] = saved;
    }
    return TRUE;
}

static bool32 test_span_check(void) {
    u8 block[16];
    Span whole = SPAN_FROM_ARRAY(block);
    Span part = memory_span_make(block + 4, 8);

    CHECK(whole.data == block);
    CHECK(whole.size == 16);
    CHECK(part.data == block + 4);
    CHECK(part.size == 8);
    CHECK(memory_overlap(block, 8, block + 7, 4));
    CHECK(memory_overlap(block + 7, 4, block, 8));
    CHECK(!memory_overlap(block, 8, block + 8, 4));
    CHECK(!memory_overlap(block + 8, 4, block, 8));
    CHECK(memory_overlap(block + 4, 2, block, 16));
    CHECK(memory_overlap(block, 16, block + 4, 2));
    CHECK(memory_overlap(block, 16, block, 16));
    CHECK(!memory_overlap(block + 4, 0, block, 16));
    CHECK(!memory_overlap(block, 16, block + 4, 0));
    return TRUE;
}

static bool32 test_thread_local_check(void) {
    u32* volatile word = &testThreadWord;
    u64* volatile wide = &testThreadWide;
    u8* volatile flag = &testThreadFlag;
    u8* volatile bytes = testThreadBytes;
    volatile usize count = sizeof(testThreadBytes);

    CHECK(*word == 0x12345678);
    CHECK(*wide == 0x0123456789ABCDEF);
    CHECK(*flag == 0);
    CHECK(((uptr)word % COMPILER_ALIGN_OF(u32)) == 0);
    CHECK(((uptr)wide % COMPILER_ALIGN_OF(u64)) == 0);
    for (usize index = 0; index < count; index += 1) {
        CHECK(bytes[index] == 0);
    }

    for (usize index = 0; index < count; index += 1) {
        bytes[index] = (u8)(index + 1);
    }
    *flag = 0xFF;
    testThreadWord += 1;
    testThreadWide = ~testThreadWide;
    CHECK(*word == 0x12345679);
    CHECK(*wide == 0xFEDCBA9876543210);
    CHECK(testThreadFlag == 0xFF);
    for (usize index = 0; index < count; index += 1) {
        CHECK(testThreadBytes[index] == (u8)(index + 1));
    }
    return TRUE;
}

static bool32 test_error_code_check(void) {
    CHECK(error_code_get() == ERROR_CODE_NONE);
    error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    error_code_set(ERROR_CODE_RANGE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_RANGE_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    return TRUE;
}

static bool32 test_struct_copy_check(void) {
    TestRecord first = {{0}, {0}};
    TestRecord second;
    volatile usize count = ARRAY_COUNT(first.values);

    for (usize index = 0; index < count; index += 1) {
        CHECK(first.values[index] == 0);
        first.values[index] = index * 3 + 1;
    }
    first.tail[36] = 9;
    second = first;
    for (usize index = 0; index < count; index += 1) {
        CHECK(second.values[index] == index * 3 + 1);
    }
    CHECK(second.tail[0] == 0);
    CHECK(second.tail[36] == 9);
    return TRUE;
}

static COMPILER_NO_INLINE bool32 test_large_frame_check(void) {
    u8 frame[KILOBYTES(64)];
    volatile usize size = sizeof(frame);

    memory_fill(frame, 0x5A, size);
    CHECK(frame[0] == 0x5A);
    CHECK(frame[size - 1] == 0x5A);
    return TRUE;
}

/* Integers that are near the limits of the 32-bit words and of the floating-point types. */
static const u64 TEST_INTEGERS[] = {
    0x0000000000000000, 0x0000000000000001, 0x0000000000000002, 0x0000000000000003, 0x000000000000000A,
    0x00000000000000FF, 0x000000000000FFFF, 0x0000000000010000, 0x0000000001000001, 0x0000000001000003,
    0x000000003B9ACA07, 0x000000007FFFFFFF, 0x0000000080000000, 0x00000000FFFFFFFF, 0x0000000100000000,
    0x0000000100000001, 0x00000001FFFFFFFF, 0x0020000000000001, 0x0020000000000003, 0x0123456789ABCDEF,
    0x1000001000000001, 0x7FFFFFFFFFFFFFFF, 0x8000000000000000, 0x8000000000000001, 0x8000008000000001,
    0xC000000000000401, 0xFEDCBA9876543210, 0xFFFFFF8000000000, 0xFFFFFFFF00000000, 0xFFFFFFFFFFFFF800,
    0xFFFFFFFFFFFFFFFE, 0xFFFFFFFFFFFFFFFF,
};

static u64 test_random_next(u64* state) {
    u64 value = *state;

    value ^= value << 13;
    value ^= value >> 7;
    value ^= value << 17;
    *state = value;
    return value;
}

/* Gives a number that has a random count of significant bits. */
static u64 test_random_integer_next(u64* state) {
    u64 value = test_random_next(state);

    return value >> (test_random_next(state) & 63);
}

/* The C operators give the two results in one function. Thus the compiler can call a helper
 * function that gives the two results. */
static COMPILER_NO_INLINE void test_u64_divide(u64 dividend, u64 divisor, u64* quotient, u64* remainder) {
    *quotient = dividend / divisor;
    *remainder = dividend % divisor;
}

static COMPILER_NO_INLINE void test_i64_divide(i64 dividend, i64 divisor, i64* quotient, i64* remainder) {
    *quotient = dividend / divisor;
    *remainder = dividend % divisor;
}

static bool32 test_divide_pair_check(u64 dividend, u64 divisor) {
    volatile u64 left = dividend;
    volatile u64 right = divisor;
    u64 first = left;
    u64 second = right;
    i64 signedFirst = (i64)first;
    i64 signedSecond = (i64)second;
    u64 remainder = 0;
    i64 signedRemainder = 0;
    u32 smallRemainder = 0;
    i32 smallSignedRemainder = 0;
    u64 quotient;
    u64 expectedQuotient = 0;
    u64 expectedRemainder = 0;

    if (second == 0) {
        return TRUE;
    }
    quotient = runtime_u64_divide(first, second, &remainder);
    CHECK(remainder < second);
    CHECK(quotient * second + remainder == first);
    CHECK(quotient == first / second);
    CHECK(remainder == first % second);
    CHECK(runtime_u64_divide(first, second, NULL) == quotient);
    test_u64_divide(first, second, &expectedQuotient, &expectedRemainder);
    CHECK(quotient == expectedQuotient);
    CHECK(remainder == expectedRemainder);

    if ((signedFirst != I64_MIN) || (signedSecond != -1)) {
        i64 signedQuotient = 0;
        i64 signedRest = 0;

        CHECK(runtime_i64_divide(signedFirst, signedSecond, &signedRemainder) == signedFirst / signedSecond);
        CHECK(signedRemainder == signedFirst % signedSecond);
        test_i64_divide(signedFirst, signedSecond, &signedQuotient, &signedRest);
        CHECK(runtime_i64_divide(signedFirst, signedSecond, NULL) == signedQuotient);
        CHECK(signedRemainder == signedRest);
        CHECK(signedQuotient * signedSecond + signedRest == signedFirst);
    }

    if ((u32)second != 0) {
        CHECK(runtime_u32_divide((u32)first, (u32)second, &smallRemainder) == (u32)first / (u32)second);
        CHECK(smallRemainder == (u32)first % (u32)second);
        if (((i32)first != I32_MIN) || ((i32)second != -1)) {
            CHECK(runtime_i32_divide((i32)first, (i32)second, &smallSignedRemainder) == (i32)first / (i32)second);
            CHECK(smallSignedRemainder == (i32)first % (i32)second);
        }
    }
    return TRUE;
}

static bool32 test_divide_check(void) {
    volatile usize count = ARRAY_COUNT(TEST_INTEGERS);
    volatile u32 rounds = 2000;
    u64 state = 0x9E3779B97F4A7C15;
    u64 remainder = 0;
    i64 signedRemainder = 0;
    u32 smallRemainder = 0;
    i32 smallSignedRemainder = 0;

    CHECK(runtime_u64_divide(0xFFFFFFFFFFFFFFFF, 0x100000000, &remainder) == 0xFFFFFFFF);
    CHECK(remainder == 0xFFFFFFFF);
    CHECK(runtime_u64_divide(1000000000000000000, 1000000007, &remainder) == 999999993);
    CHECK(remainder == 49);
    CHECK(runtime_u64_divide(5, 0x8000000000000001, &remainder) == 0);
    CHECK(remainder == 5);
    CHECK(runtime_u64_divide(0xFFFFFFFFFFFFFFFF, 0x8000000000000000, &remainder) == 1);
    CHECK(remainder == 0x7FFFFFFFFFFFFFFF);
    CHECK(runtime_i64_divide(-7, 2, &signedRemainder) == -3);
    CHECK(signedRemainder == -1);
    CHECK(runtime_i64_divide(7, -2, &signedRemainder) == -3);
    CHECK(signedRemainder == 1);
    CHECK(runtime_i64_divide(-7, -2, &signedRemainder) == 3);
    CHECK(signedRemainder == -1);
    CHECK(runtime_u32_divide(U32_MAX, 10, &smallRemainder) == 429496729);
    CHECK(smallRemainder == 5);
    CHECK(runtime_i32_divide(I32_MIN, 3, &smallSignedRemainder) == -715827882);
    CHECK(smallSignedRemainder == -2);

    for (usize left = 0; left < count; left += 1) {
        for (usize right = 0; right < count; right += 1) {
            CHECK(test_divide_pair_check(TEST_INTEGERS[left], TEST_INTEGERS[right]));
        }
    }
    for (u32 index = 0; index < rounds; index += 1) {
        u64 dividend = test_random_integer_next(&state);
        u64 divisor = test_random_integer_next(&state);

        CHECK(test_divide_pair_check(dividend, divisor));
    }
    return TRUE;
}

static bool32 test_multiply_check(void) {
    volatile usize count = ARRAY_COUNT(TEST_INTEGERS);
    volatile u32 rounds = 2000;
    u64 state = 0x243F6A8885A308D3;

    CHECK(runtime_u64_multiply(0xFFFFFFFF, 0xFFFFFFFF) == 0xFFFFFFFE00000001);
    CHECK(runtime_u64_multiply(0x100000001, 0x100000001) == 0x0000000200000001);
    CHECK(runtime_u64_multiply(U64_MAX, U64_MAX) == 1);
    CHECK(runtime_u64_multiply(0x0123456789ABCDEF, 0x10) == 0x123456789ABCDEF0);

    for (usize left = 0; left < count; left += 1) {
        for (usize right = 0; right < count; right += 1) {
            u64 first = TEST_INTEGERS[left];
            u64 second = TEST_INTEGERS[right];

            CHECK(runtime_u64_multiply(first, second) == first * second);
        }
    }
    for (u32 index = 0; index < rounds; index += 1) {
        u64 first = test_random_integer_next(&state);
        u64 second = test_random_integer_next(&state);

        CHECK(runtime_u64_multiply(first, second) == first * second);
    }
    return TRUE;
}

static bool32 test_shift_check(void) {
    volatile usize count = ARRAY_COUNT(TEST_INTEGERS);
    volatile u32 limit = 64;

    CHECK(runtime_u64_shift_left(1, 63) == 0x8000000000000000);
    CHECK(runtime_u64_shift_left(0x0123456789ABCDEF, 4) == 0x123456789ABCDEF0);
    CHECK(runtime_u64_shift_left(0x0123456789ABCDEF, 32) == 0x89ABCDEF00000000);
    CHECK(runtime_u64_shift_right(0x8000000000000000, 63) == 1);
    CHECK(runtime_u64_shift_right(0x0123456789ABCDEF, 36) == 0x00123456);
    CHECK(runtime_i64_shift_right(I64_MIN, 63) == -1);
    CHECK(runtime_i64_shift_right(I64_MIN, 32) == I32_MIN);
    CHECK(runtime_i64_shift_right(-256, 4) == -16);

    for (usize index = 0; index < count; index += 1) {
        u64 value = TEST_INTEGERS[index];
        i64 signedValue = (i64)value;

        for (u32 shift = 0; shift < limit; shift += 1) {
            CHECK(runtime_u64_shift_left(value, shift) == value << shift);
            CHECK(runtime_u64_shift_right(value, shift) == value >> shift);
            CHECK(runtime_i64_shift_right(signedValue, shift) == signedValue >> shift);
        }
        CHECK(runtime_u64_shift_left(value, limit) == 0);
        CHECK(runtime_u64_shift_right(value, limit) == 0);
        CHECK(runtime_i64_shift_right(signedValue, limit) == ((signedValue < 0) ? -1 : 0));
    }
    return TRUE;
}

static bool32 test_convert_value_check(u64 input) {
    volatile u64 source = input;
    u64 value = source;
    i64 signedValue = (i64)value;
    f64 wide = (f64)value;
    f64 signedWide = (f64)signedValue;
    f32 narrow = (f32)value;
    f32 signedNarrow = (f32)signedValue;

    CHECK(runtime_u64_to_f64(value) == wide);
    CHECK(runtime_i64_to_f64(signedValue) == signedWide);
    CHECK(runtime_u64_to_f32(value) == narrow);
    CHECK(runtime_i64_to_f32(signedValue) == signedNarrow);

    if (wide < TEST_TWO_POWER_64) {
        CHECK(runtime_f64_to_u64(wide) == (u64)wide);
        CHECK(runtime_f64_to_u64(wide * 0.75) == (u64)(wide * 0.75));
    }
    if ((signedWide < TEST_TWO_POWER_63) && (signedWide >= -TEST_TWO_POWER_63)) {
        CHECK(runtime_f64_to_i64(signedWide) == (i64)signedWide);
        CHECK(runtime_f64_to_i64(signedWide * 0.75) == (i64)(signedWide * 0.75));
    }
    if (narrow < (f32)TEST_TWO_POWER_64) {
        CHECK(runtime_f64_to_u64((f64)narrow) == (u64)narrow);
    }
    if ((signedNarrow < (f32)TEST_TWO_POWER_63) && (signedNarrow >= -(f32)TEST_TWO_POWER_63)) {
        CHECK(runtime_f64_to_i64((f64)signedNarrow) == (i64)signedNarrow);
    }
    return TRUE;
}

static bool32 test_convert_check(void) {
    volatile usize count = ARRAY_COUNT(TEST_INTEGERS);
    volatile u32 rounds = 2000;
    u64 state = 0x452821E638D01377;

    CHECK(runtime_u64_to_f64(0) == 0.0);
    CHECK(runtime_u64_to_f64(1) == 1.0);
    CHECK(runtime_u64_to_f64(U64_MAX) == TEST_TWO_POWER_64);
    CHECK(runtime_u64_to_f64(0x0020000000000001) == 9007199254740992.0);
    CHECK(runtime_u64_to_f64(0x0020000000000003) == 9007199254740996.0);
    CHECK(runtime_u64_to_f64(0xC000000000000401) == 13835058055282165760.0);
    CHECK(runtime_i64_to_f64(I64_MIN) == -TEST_TWO_POWER_63);
    CHECK(runtime_i64_to_f64(-1) == -1.0);
    CHECK(runtime_u64_to_f32(0x0000000001000001) == 16777216.0f);
    CHECK(runtime_u64_to_f32(0x0000000001000003) == 16777220.0f);
    CHECK(runtime_u64_to_f32(0x1000001000000001) == 1152921642045800448.0f);
    CHECK(runtime_u64_to_f32(0x8000008000000001) == 9223373136366403584.0f);
    CHECK(runtime_u64_to_f32(U64_MAX) == (f32)TEST_TWO_POWER_64);
    CHECK(runtime_i64_to_f32(-16777217) == -16777216.0f);
    CHECK(runtime_f64_to_u64(0.99) == 0);
    CHECK(runtime_f64_to_u64(4294967296.5) == 0x100000000);
    CHECK(runtime_f64_to_u64(1e18) == 1000000000000000000);
    CHECK(runtime_f64_to_u64(TEST_TWO_POWER_63) == 0x8000000000000000);
    CHECK(runtime_f64_to_u64(18446744073709549568.0) == 0xFFFFFFFFFFFFF800);
    CHECK(runtime_f64_to_i64(-1.5) == -1);
    CHECK(runtime_f64_to_i64(123456789012.75) == 123456789012);
    CHECK(runtime_f64_to_i64(-TEST_TWO_POWER_63) == I64_MIN);

    for (usize index = 0; index < count; index += 1) {
        CHECK(test_convert_value_check(TEST_INTEGERS[index]));
    }
    for (u32 index = 0; index < rounds; index += 1) {
        CHECK(test_convert_value_check(test_random_integer_next(&state)));
    }
    return TRUE;
}

static TestFunction* const TESTS[] = {
    test_macros_check,      test_compiler_macros_check, test_byte_order_check,  test_float_check,
    test_memory_copy_check, test_memory_move_check,     test_memory_fill_check, test_memory_compare_check,
    test_span_check,        test_thread_local_check,    test_error_code_check,  test_struct_copy_check,
    test_large_frame_check, test_divide_check,          test_multiply_check,    test_shift_check,
    test_convert_check,
};

i32 main(StringList args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
