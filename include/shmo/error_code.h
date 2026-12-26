#ifndef SHMO_ERROR_CODE_H
#define SHMO_ERROR_CODE_H

/**
 * @file
 * The error code of the current thread.
 *
 * A library function that fails sets the error code before it returns. A function that
 * succeeds does not change the error code. Thus, read the error code only after a function
 * shows a failure with its result.
 */

#include "shmo/base.h"

/** The cause of the failure of a library function. */
typedef enum error_code {
    /** No function failed. */
    ERROR_CODE_NONE = 0,
    /** An argument has a value that the function does not permit. */
    ERROR_CODE_ARGUMENT_INVALID,
    /** A range of positions is not in the object, or its start is after its end. */
    ERROR_CODE_RANGE_INVALID,
    /** The size of the result is too large for a `usize`. */
    ERROR_CODE_SIZE_OVERFLOW,
    /** The destination `span` has fewer bytes than the result. */
    ERROR_CODE_SPAN_TOO_SMALL,
    /** The destination `span` overlaps the inputs in a way that the function cannot resolve. */
    ERROR_CODE_SPAN_OVERLAP,
    /** The destination `span` does not start at an address that the type of the result permits. */
    ERROR_CODE_SPAN_MISALIGNED,
    /** The path is empty, contains a zero byte, or is not text that the system permits. */
    ERROR_CODE_PATH_INVALID,
    /** The path has more bytes than the platform layer or the system permits. */
    ERROR_CODE_PATH_TOO_LONG,
    /** The path of a directory names a thing that is not a directory. */
    ERROR_CODE_PATH_NOT_DIRECTORY,
    /** The path of a new directory names a thing that exists. */
    ERROR_CODE_PATH_EXISTS,
    /** Nothing has the path. */
    ERROR_CODE_FILE_NOT_FOUND,
    /** The system does not permit the access to the file. */
    ERROR_CODE_FILE_ACCESS_DENIED,
    /** The path of a file names a directory. */
    ERROR_CODE_FILE_IS_DIRECTORY,
    /** The file has no size. A pipe and a console are examples. */
    ERROR_CODE_FILE_SIZE_UNKNOWN,
    /** The device has no space for the bytes. */
    ERROR_CODE_STORAGE_FULL,
    /** The system gives no memory of that size. */
    ERROR_CODE_MEMORY_UNAVAILABLE,
    /** The process does not have that standard stream. */
    ERROR_CODE_STREAM_UNAVAILABLE,
    /** The environment of the process has no variable with that name. */
    ERROR_CODE_VARIABLE_NOT_FOUND,
    /** The system gave an error that has no code of its own. */
    ERROR_CODE_SYSTEM_FAILED,
    /** The input has more bytes or more parts than the numbers of the result can count. */
    ERROR_CODE_INPUT_TOO_LARGE,
    /** The arena has too few free bytes for the part. */
    ERROR_CODE_ARENA_FULL,
    /** The command line has more arguments than `PLATFORM_ARGUMENT_COUNT_MAX`. */
    ERROR_CODE_ARGUMENTS_TOO_MANY,
    /** The type of the result has no value that is equal to the number. */
    ERROR_CODE_NUMBER_OUT_OF_RANGE,
    /** The text is not a number of the form that the function reads. */
    ERROR_CODE_NUMBER_INVALID
} error_code;

/**
 * Gives the error code of the current thread.
 *
 * @return The code that the last failed library function set in this thread. The result is
 *         `ERROR_CODE_NONE` if no function failed.
 */
SHMO_API error_code error_code_get(void);

/**
 * Sets the error code of the current thread.
 *
 * @param code The cause of the failure. `ERROR_CODE_NONE` removes the record of a failure.
 */
SHMO_API void error_code_set(error_code code);

#endif
