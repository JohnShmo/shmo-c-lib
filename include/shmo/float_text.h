#ifndef SHMO_FLOAT_TEXT_H
#define SHMO_FLOAT_TEXT_H

/**
 * @file
 * Floating-point numbers as text, in the two directions.
 *
 * The functions use the bits of a value and not the value. Thus they use only operations on
 * integers, and each processor gives the same result. For a value of the type `f32` or `f64`,
 * use `string_from_f64`, `string_to_f64`, and the related functions of string_utilities.h.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** The largest number of bytes that `float_text_encode` writes. */
#define FLOAT_TEXT_SIZE_MAX 24

/** A floating-point format. */
typedef enum float_text_format {
    /** The format binary32 of IEEE 754, the format of an `f32`. */
    FLOAT_TEXT_FORMAT_F32,
    /** The format binary64 of IEEE 754, the format of an `f64`. */
    FLOAT_TEXT_FORMAT_F64
} float_text_format;

/** The value of a text in one format. */
typedef struct float_text_value {
    /**
     * The bits of the value. A value of the format binary32 has its 32 bits in the low bits. A
     * value that is too large is an infinity.
     */
    u64 bits;
    /** `TRUE` if the value of the text is not a value of the format, and the result is its nearest value. */
    bool32 rounded;
    /** `TRUE` if the number is so large that its nearest value is an infinity. */
    bool32 too_large;
} float_text_value;

/**
 * Reads a floating-point number from a text.
 *
 * The result is the value of the format that is nearest to the number of the text. If two values
 * are equally near, it is the value whose last bit is zero. A number that is too small for the
 * format gives zero or a subnormal value.
 *
 * A text has one of these forms after an optional minus sign:
 * - Decimal digits, such as `15`, `0.1`, and `2.5e-8`. The fraction and the exponent are optional.
 * - Hexadecimal digits, such as `0x1.8p1`. The exponent after `p` is a power of two in decimal
 *   digits, and it is necessary. The fraction is optional.
 * - The word `inf` for an infinity, or the word `nan`.
 *
 * A `.` has a digit on each side. The letters of the digits, `x`, `e`, and `p` can be uppercase
 * or lowercase. An exponent can have a plus sign or a minus sign.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the result pointer is `NULL`, or that the format
 * is not a `float_text_format`. It also shows that the text has bytes and `NULL` data.
 * The code `ERROR_CODE_NUMBER_INVALID` shows that the text has no correct form.
 *
 * @param text The text. The function reads all of its bytes.
 * @param format The format of the value.
 * @param value Receives the value. It does not change on failure.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 float_text_decode(string text, float_text_format format, float_text_value* value);

/**
 * Gives the size of the destination that `float_text_encode` needs.
 *
 * The function fails with `ERROR_CODE_ARGUMENT_INVALID` if the format is not a
 * `float_text_format`. A value of the format binary32 that has bits above its low 32 bits gives
 * the same failure.
 *
 * @param bits The bits of the value.
 * @param format The format of the value.
 * @return The number of bytes, from 3 to `FLOAT_TEXT_SIZE_MAX`, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize float_text_encode_size(u64 bits, float_text_format format);

/**
 * Writes the shortest decimal text that gives a floating-point value again.
 *
 * The text has a fraction or an exponent, such as `0.1`, `3.0`, `1e30`, or `2.5e-8`. A negative
 * value starts with `-`. An infinity is `inf` or `-inf`, and each NaN value is `nan`. A value
 * whose decimal exponent is from -4 to 15 has no exponent in the text.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`. It
 * also shows that the format is not a `float_text_format`, or that a value of the format binary32
 * has bits above its low 32 bits.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the text.
 *
 * @param destination The block that receives the text.
 * @param bits The bits of the value.
 * @param format The format of the value.
 * @return The text in the destination, or a `string` that has `NULL` data on failure.
 */
SHMO_API string float_text_encode(span destination, u64 bits, float_text_format format);

/**
 * Writes the shortest decimal text of a floating-point value into memory from an arena.
 *
 * The text and the incorrect arguments are the same as for `float_text_encode`. The code
 * `ERROR_CODE_ARENA_FULL` shows that the arena has fewer free bytes than the text.
 *
 * @param memory The arena that gives the memory for the text.
 * @param bits The bits of the value.
 * @param format The format of the value.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string float_text_encode_in_arena(arena* memory, u64 bits, float_text_format format);

#endif
