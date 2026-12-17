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

/** Returns `FALSE` from a test function if the condition is false. */
#define CHECK(Condition)    \
    do {                    \
        if (!(Condition)) { \
            return FALSE;   \
        }                   \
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
