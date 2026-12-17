/**
 * @file
 * Tests of the thread-local objects of a program whose own objects need an alignment of 4 bytes only.
 *
 * On Linux, a program that links the static libraries makes its own thread-local block. The block of such a
 * program can have a size that is not a multiple of the size of a pointer. The error code of the library is one
 * object of 4 bytes in the block. With `TEST_THREAD_STORAGE_ODD`, the program has one object more. Thus one of the
 * two programs has an odd number of objects of 4 bytes.
 */

#include "shmo/base.h"
#include "shmo/error_code.h"
#include "test.h"

static THREAD_LOCAL i32 test_first = 0x11111111;
static THREAD_LOCAL i32 test_second = 0x22222222;
#if defined(TEST_THREAD_STORAGE_ODD)
static THREAD_LOCAL i32 test_third = 0x33333333;
#endif

static bool32 test_initial_values_check(void) {
    i32* volatile first = &test_first;
    i32* volatile second = &test_second;

    CHECK(*first == 0x11111111);
    CHECK(*second == 0x22222222);
    CHECK(((uptr)first % COMPILER_ALIGN_OF(i32)) == 0);
    CHECK(((uptr)second % COMPILER_ALIGN_OF(i32)) == 0);
#if defined(TEST_THREAD_STORAGE_ODD)
    {
        i32* volatile third = &test_third;

        CHECK(*third == 0x33333333);
    }
#endif
    CHECK(error_code_get() == ERROR_CODE_NONE);
    return TRUE;
}

/* A write of one object changes no other object. The error code of the library is one of the objects. */
static bool32 test_writes_check(void) {
    i32* volatile first = &test_first;
    i32* volatile second = &test_second;

    error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
    CHECK((*first == 0x11111111) && (*second == 0x22222222));
    *first = 5;
    CHECK((test_first == 5) && (*second == 0x22222222));
    *second = 6;
    CHECK((test_first == 5) && (test_second == 6));
#if defined(TEST_THREAD_STORAGE_ODD)
    {
        i32* volatile third = &test_third;

        CHECK(*third == 0x33333333);
        *third = 7;
        CHECK((test_first == 5) && (test_second == 6) && (test_third == 7));
    }
#endif
    CHECK(error_code_get() == ERROR_CODE_SPAN_TOO_SMALL);
    error_code_set(ERROR_CODE_NONE);
    CHECK((test_first == 5) && (test_second == 6));
    return TRUE;
}

static test_function* const TESTS[] = {
    test_initial_values_check,
    test_writes_check,
};

i32 main(string_list args) {
    UNUSED(args);
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
