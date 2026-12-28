#ifndef SHMO_RUNTIME_H
#define SHMO_RUNTIME_H

/**
 * @file
 * Operations on 64-bit integers that use only 32-bit instructions of the processor, and the
 * remainder of a floating-point division.
 *
 * On a 32-bit processor, a C compiler calls helper functions for the operations on 64-bit
 * integers. runtime.c defines the helper functions with these functions. All other source code
 * uses the C operators.
 *
 * The runtime library shmo_runtime contains these functions and the helper functions. An image
 * that does not use the C runtime library links it. An image that uses the C runtime library
 * gets the helper functions from that library.
 *
 * C has no operator for the remainder of a floating-point division. Source code calls the
 * remainder functions of this file for it. They are in the library shmo, thus an image that uses
 * the C runtime library can call them also.
 */

#include "shmo/base.h"

#if defined(SHMO_STATIC)
/** Marks a function of the runtime library. A static library and its program define `SHMO_STATIC`. */
#define SHMO_RUNTIME_API COMPILER_HIDDEN
#elif defined(SHMO_RUNTIME_BUILD)
/** Marks a function of the runtime library. Its build defines `SHMO_RUNTIME_BUILD`. */
#define SHMO_RUNTIME_API COMPILER_EXPORT
#else
/** Marks a function of the runtime library. An image that uses the library imports the function. */
#define SHMO_RUNTIME_API COMPILER_IMPORT
#endif

/**
 * Divides two unsigned 32-bit integers. The function stops the program if the divisor is zero.
 *
 * @param dividend The number to divide.
 * @param divisor The number to divide by.
 * @param remainder Receives the remainder. It can be `NULL`.
 * @return The quotient.
 */
SHMO_RUNTIME_API u32 runtime_u32_divide(u32 dividend, u32 divisor, u32* remainder);

/**
 * Divides two signed 32-bit integers. The function stops the program if the divisor is zero.
 *
 * @param dividend The number to divide.
 * @param divisor The number to divide by.
 * @param remainder Receives the remainder, which has the sign of the dividend. It can be `NULL`.
 * @return The quotient, with its fraction removed.
 */
SHMO_RUNTIME_API i32 runtime_i32_divide(i32 dividend, i32 divisor, i32* remainder);

/**
 * Divides two unsigned 64-bit integers. The function stops the program if the divisor is zero.
 *
 * @param dividend The number to divide.
 * @param divisor The number to divide by.
 * @param remainder Receives the remainder. It can be `NULL`.
 * @return The quotient.
 */
SHMO_RUNTIME_API u64 runtime_u64_divide(u64 dividend, u64 divisor, u64* remainder);

/**
 * Divides two signed 64-bit integers. The function stops the program if the divisor is zero.
 *
 * @param dividend The number to divide.
 * @param divisor The number to divide by.
 * @param remainder Receives the remainder, which has the sign of the dividend. It can be `NULL`.
 * @return The quotient, with its fraction removed.
 */
SHMO_RUNTIME_API i64 runtime_i64_divide(i64 dividend, i64 divisor, i64* remainder);

/**
 * Multiplies two 64-bit integers. The result is correct for signed and for unsigned numbers.
 *
 * @param left The first number.
 * @param right The second number.
 * @return The lowest 64 bits of the product.
 */
SHMO_RUNTIME_API u64 runtime_u64_multiply(u64 left, u64 right);

/**
 * Moves the bits of a 64-bit integer to the left.
 *
 * @param value The integer.
 * @param count The number of bit positions. A count of 64 or more gives zero.
 * @return The result.
 */
SHMO_RUNTIME_API u64 runtime_u64_shift_left(u64 value, u32 count);

/**
 * Moves the bits of an unsigned 64-bit integer to the right. Zeros fill the highest bits.
 *
 * @param value The integer.
 * @param count The number of bit positions. A count of 64 or more gives zero.
 * @return The result.
 */
SHMO_RUNTIME_API u64 runtime_u64_shift_right(u64 value, u32 count);

/**
 * Moves the bits of a signed 64-bit integer to the right. The sign bit fills the highest bits.
 *
 * @param value The integer.
 * @param count The number of bit positions. A count of 64 or more gives 0 or -1.
 * @return The result.
 */
SHMO_RUNTIME_API i64 runtime_i64_shift_right(i64 value, u32 count);

/**
 * Changes an unsigned 64-bit integer into an `f64`.
 *
 * @param value The integer.
 * @return The floating-point number that is nearest to the integer.
 */
SHMO_RUNTIME_API f64 runtime_u64_to_f64(u64 value);

/**
 * Changes a signed 64-bit integer into an `f64`.
 *
 * @param value The integer.
 * @return The floating-point number that is nearest to the integer.
 */
SHMO_RUNTIME_API f64 runtime_i64_to_f64(i64 value);

/**
 * Changes an unsigned 64-bit integer into an `f32`.
 *
 * @param value The integer.
 * @return The floating-point number that is nearest to the integer.
 */
SHMO_RUNTIME_API f32 runtime_u64_to_f32(u64 value);

/**
 * Changes a signed 64-bit integer into an `f32`.
 *
 * @param value The integer.
 * @return The floating-point number that is nearest to the integer.
 */
SHMO_RUNTIME_API f32 runtime_i64_to_f32(i64 value);

/**
 * Changes an `f64` into an unsigned 64-bit integer.
 *
 * @param value The floating-point number.
 * @return The number with its fraction removed. A number below 1 gives zero. A number that is
 *         too large gives `U64_MAX`.
 */
SHMO_RUNTIME_API u64 runtime_f64_to_u64(f64 value);

/**
 * Changes an `f64` into a signed 64-bit integer.
 *
 * @param value The floating-point number.
 * @return The number with its fraction removed.
 */
SHMO_RUNTIME_API i64 runtime_f64_to_i64(f64 value);

/**
 * Gives the remainder of the division of two `f64` numbers. This is the result of the C
 * function `fmod`. The result is exact.
 *
 * @param dividend The number to divide.
 * @param divisor The number to divide by.
 * @return `dividend - n * divisor`, where `n` is the quotient with its fraction removed. The
 *         result has the sign of the dividend. A divisor of zero, a dividend that is infinite,
 *         and a NaN operand give NaN. An infinite divisor gives the dividend.
 */
SHMO_API f64 runtime_f64_remainder(f64 dividend, f64 divisor);

/**
 * Gives the remainder of the division of two `f32` numbers. This is the result of the C
 * function `fmodf`. The result is exact.
 *
 * @param dividend The number to divide.
 * @param divisor The number to divide by.
 * @return `dividend - n * divisor`, where `n` is the quotient with its fraction removed. The
 *         result has the sign of the dividend. A divisor of zero, a dividend that is infinite,
 *         and a NaN operand give NaN. An infinite divisor gives the dividend.
 */
SHMO_API f32 runtime_f32_remainder(f32 dividend, f32 divisor);

#endif
