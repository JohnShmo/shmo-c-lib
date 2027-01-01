#ifndef SHMO_TEST_H
#define SHMO_TEST_H

/**
 * @file
 * The parts that all test programs use.
 *
 * A test program defines its own function `main`, and gives its table of test functions to
 * `test_table_run`.
 */

#include "shmo/base.h"
#include "shmo/file_io.h"
#include "shmo/start.h"
#include "shmo/string_utilities.h"

/**
 * Writes the place of a check that failed to the standard error stream: `child_test.c:791: the check failed`. A check
 * of a function that failed writes its place after it. Thus the first line is the cause.
 *
 * @param file The source file of the check.
 * @param line The line of the check.
 * @return `FALSE`, the result of the test function.
 */
static inline bool32 test_failure_write(const char* file, u32 line) {
    io_file error = io_get_stream(IO_STREAM_ERROR);
    char digits[10];

    io_write(error, string_from_terminated(file));
    io_write(error, STRING_LITERAL(":"));
    io_write(error, string_from_u64(SPAN_FROM_ARRAY(digits), line, 10));
    io_write(error, STRING_LITERAL(": the check failed\n"));
    return FALSE;
}

/** Writes the place of the check, and returns `FALSE` from a test function, if the condition is false. */
#define CHECK(Condition)                                        \
    do {                                                        \
        if (!(Condition)) {                                     \
            return test_failure_write(__FILE__, (u32)__LINE__); \
        }                                                       \
    } while (0)

/** A function that does one test. It returns `TRUE` if the test passes. */
typedef bool32 test_function(void);

/**
 * Runs the test functions of a table in sequence, and stops at the first test that fails.
 *
 * @param tests The table of test functions.
 * @param count The number of test functions.
 * @return The exit status of the test program. Zero shows that all tests pass. A different
 *         number is the position of the test that fails. The first test has the position 1.
 */
static inline i32 test_table_run(test_function* const* tests, usize count) {
    for (usize index = 0; index < count; index += 1) {
        if (!tests[index]()) {
            return (i32)(index + 1);
        }
    }
    return 0;
}

#endif
