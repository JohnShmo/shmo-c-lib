#ifndef IMAGE_LIBRARY_H
#define IMAGE_LIBRARY_H

/**
 * @file
 * The interface of a shared library that has a copy of shmo of its own. Refer to image_library.c.
 *
 * A program with the C runtime library includes the file also, thus it uses only types of C.
 */

#include "shmo/compiler.h"

#if defined(IMAGE_LIBRARY_BUILD)
/** Marks a function of the library. Its build defines `IMAGE_LIBRARY_BUILD`. */
#define IMAGE_API COMPILER_EXPORT
#else
/** Marks a function of the library. A program imports the function. */
#define IMAGE_API COMPILER_IMPORT
#endif

/** Sets the error code of the copy of shmo in the library. */
IMAGE_API void image_error_set(int code);

/** Gives the error code of the copy of shmo in the library, for the current thread. */
IMAGE_API int image_error_get(void);

/** Writes an environment variable to a buffer, with a zero byte after it. Gives its size, or -1 if it is absent. */
IMAGE_API int image_variable_get(const char* name, char* buffer, int size);

/** Divides two 64-bit integers, and gives the remainder in the last 32 bits of the result. */
IMAGE_API long long image_integers_divide(long long dividend, long long divisor);

/** Gives the sum of the bytes in a stack frame of many pages, which has the value at each position. */
IMAGE_API int image_frame_sum(int value);

/** Writes a number as text in memory of the system, and gives the number of its characters. */
IMAGE_API int image_number_size(double number);

#endif
