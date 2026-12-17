/**
 * @file
 * A test program for the arguments that the platform layer collects.
 *
 * A different program starts this program, and the command line tells which arguments this
 * program must receive. Thus one test examines the full path from the operating system to
 * the function `main`.
 *
 * The command line has one of two forms.
 *
 * In the first form, the argument `--` divides the command line. Each argument before it
 * is one expected value. An expected value is the letter `x`, and then two hexadecimal digits
 * for each byte. The arguments after `--` must be equal to the expected values.
 *
 * In the second form, the first argument is `--count`, and the second argument is a decimal
 * number. The process must have that number of arguments, with the name of the program.
 *
 * The exit status is zero if the arguments are correct. A process that has too many arguments
 * gets a list with `NULL` data. The program then gives the exit status 2, but only if the error
 * code is `ERROR_CODE_ARGUMENTS_TOO_MANY`. No other case gives the exit status 2.
 */

#include "shmo/error_code.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"

/** The exit status if the command line does not have one of the two forms. */
#define TEST_EXIT_FORM_INVALID 3

/** The exit status if the number of arguments is not the expected number. */
#define TEST_EXIT_COUNT_DIFFERENT 4

/** The exit status if an argument does not have the expected bytes. */
#define TEST_EXIT_BYTES_DIFFERENT 5

/** The exit status if the list of arguments has `NULL` data and a different error code. */
#define TEST_EXIT_LIST_FAILED 6

STATIC_ASSERT(PLATFORM_EXIT_ARGUMENTS_REFUSED < TEST_EXIT_FORM_INVALID, statuses_differ_from_refusal);

static bool32 test_digit_read(char digit, u32 base, u32* value) {
    u32 number;

    if ((digit >= '0') && (digit <= '9')) {
        number = (u32)(digit - '0');
    } else if ((digit >= 'a') && (digit <= 'f')) {
        number = (u32)(digit - 'a') + 10;
    } else if ((digit >= 'A') && (digit <= 'F')) {
        number = (u32)(digit - 'A') + 10;
    } else {
        return FALSE;
    }
    *value = number;
    return number < base;
}

static bool32 test_number_read(string text, usize* number) {
    usize total = 0;

    if (text.size == 0) {
        return FALSE;
    }
    for (usize index = 0; index < text.size; index += 1) {
        u32 digit;

        if (!test_digit_read(text.data[index], 10, &digit)) {
            return FALSE;
        }
        total = (total * 10) + digit;
    }
    *number = total;
    return TRUE;
}

/* Compares an argument with an expected value. Gives zero if they are equal. */
static i32 test_argument_compare(string expected, string argument) {
    if ((expected.size == 0) || (expected.data[0] != 'x') || ((expected.size % 2) != 1)) {
        return TEST_EXIT_FORM_INVALID;
    }
    if (((expected.size - 1) / 2) != argument.size) {
        return TEST_EXIT_BYTES_DIFFERENT;
    }
    for (usize index = 0; index < argument.size; index += 1) {
        u32 high;
        u32 low;

        if (!test_digit_read(expected.data[1 + (index * 2)], 16, &high) ||
            !test_digit_read(expected.data[2 + (index * 2)], 16, &low)) {
            return TEST_EXIT_FORM_INVALID;
        }
        if ((u8)argument.data[index] != (u8)((high * 16) + low)) {
            return TEST_EXIT_BYTES_DIFFERENT;
        }
    }
    return 0;
}

i32 main(string_list args) {
    usize separator = 1;
    usize expected_count;

    if (args.data == NULL) {
        return (error_code_get() == ERROR_CODE_ARGUMENTS_TOO_MANY) ? PLATFORM_EXIT_ARGUMENTS_REFUSED
                                                                   : TEST_EXIT_LIST_FAILED;
    }
    for (usize index = 0; index < args.size; index += 1) {
        if ((args.data[index].data == NULL) && (args.data[index].size > 0)) {
            return TEST_EXIT_BYTES_DIFFERENT;
        }
    }

    if ((args.size >= 3) && string_match(args.data[1], STRING_LITERAL("--count"))) {
        usize count;

        if (!test_number_read(args.data[2], &count)) {
            return TEST_EXIT_FORM_INVALID;
        }
        return (args.size == count) ? 0 : TEST_EXIT_COUNT_DIFFERENT;
    }

    while ((separator < args.size) && !string_match(args.data[separator], STRING_LITERAL("--"))) {
        separator += 1;
    }
    if (separator >= args.size) {
        return TEST_EXIT_FORM_INVALID;
    }
    expected_count = separator - 1;
    if ((args.size - separator - 1) != expected_count) {
        return TEST_EXIT_COUNT_DIFFERENT;
    }
    for (usize index = 0; index < expected_count; index += 1) {
        i32 status = test_argument_compare(args.data[1 + index], args.data[separator + 1 + index]);

        if (status != 0) {
            return status;
        }
    }
    return 0;
}
