#ifndef SHMO_UTF8_H
#define SHMO_UTF8_H

/**
 * @file
 * The decoding and the encoding of one code point in UTF-8.
 *
 * Correct UTF-8 is the form that RFC 3629 defines. An overlong form, the form of a surrogate
 * (U+D800 to U+DFFF), and a code point above U+10FFFF are not correct.
 *
 * The functions obey the interface rules. A function that fails sets the error code of the
 * thread, and it does not write to the destination. Refer to error_code.h.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** The size that a function gives when it fails. */
#define UTF8_SIZE_INVALID USIZE_MAX

/** The position that a search gives when it finds nothing. */
#define UTF8_INDEX_NONE USIZE_MAX

/** The value that the functions give for bytes that are not correct UTF-8. */
#define UTF8_CODE_POINT_INVALID 0xFFFFFFFFu

/** The largest code point. */
#define UTF8_CODE_POINT_MAX 0x10FFFFu

/** The largest number of bytes of one code point. */
#define UTF8_CODE_POINT_SIZE_MAX 4

/**
 * Decodes the code point that starts at a position of a text.
 *
 * Bytes that are not correct UTF-8 are a result, and not a failure. For such bytes, the
 * function gives the size of the longest start of a correct sequence, and a minimum of one
 * byte. This is the "maximal subpart" of the Unicode standard. Thus a caller can continue
 * after the incorrect bytes.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that `code_point` is `NULL`, or that the text
 * has bytes and `NULL` data.
 * The code `ERROR_CODE_RANGE_INVALID` shows that `position` is not smaller than the size of
 * the text.
 *
 * @param text The text.
 * @param position The position of the first byte to decode.
 * @param code_point Receives the code point, or `UTF8_CODE_POINT_INVALID` for bytes that are
 *        not correct UTF-8. It does not change on failure.
 * @return The number of bytes that the function decoded, from 1 to 4, or `UTF8_SIZE_INVALID`
 *         on failure.
 */
SHMO_API usize utf8_decode_code_point(string text, usize position, u32* code_point);

/**
 * Gives the size of the destination that `utf8_code_point_encode` needs.
 *
 * The function fails with `ERROR_CODE_ARGUMENT_INVALID` if the value is a surrogate or is
 * above `UTF8_CODE_POINT_MAX`.
 *
 * @param code_point The code point.
 * @return The number of bytes, from 1 to 4, or `UTF8_SIZE_INVALID` on failure.
 */
SHMO_API usize utf8_code_point_encode_size(u32 code_point);

/**
 * Writes the UTF-8 bytes of a code point into a destination.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * It also shows that the value is a surrogate or is above `UTF8_CODE_POINT_MAX`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 *
 * @param destination The block that receives the bytes.
 * @param code_point The code point.
 * @return The bytes, or a `string` that has `NULL` data on failure.
 */
SHMO_API string utf8_code_point_encode(span destination, u32 code_point);

/**
 * Writes the UTF-8 bytes of a code point into memory from an arena.
 *
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is a surrogate or is above
 * `UTF8_CODE_POINT_MAX`, or that the arena is `NULL` or has no block.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has fewer free bytes than the result.
 *
 * @param memory The arena that gives the memory for the bytes.
 * @param code_point The code point.
 * @return The bytes, or a `string` that has `NULL` data on failure.
 */
SHMO_API string utf8_code_point_encode_in_arena(arena* memory, u32 code_point);

/**
 * Finds the first bytes of a text that are not correct UTF-8.
 *
 * @param text The text.
 * @return The position of the first byte of the first incorrect sequence, or `UTF8_INDEX_NONE`
 *         if all of the text is correct UTF-8.
 */
SHMO_API usize utf8_find_invalid(string text);

/** The steps through the code points of a text. */
typedef struct utf8_code_points {
    /** The text. */
    string text;
    /** The position of the first byte that no step decoded. */
    usize position;
} utf8_code_points;

/**
 * Starts the steps through the code points of a text. The steps take no memory, and they do not fail.
 *
 * @param text The text.
 * @return The steps, before the first code point.
 */
SHMO_API utf8_code_points utf8_code_points_start(string text);

/**
 * Gives the next code point of a text.
 *
 * Bytes that are not correct UTF-8 give `UTF8_CODE_POINT_INVALID`. The next step continues after
 * these bytes, as `utf8_decode_code_point` tells. The step moves `position` after the bytes that
 * it decoded. Thus the difference of two positions is the number of bytes of a code point.
 *
 * @param self The steps.
 * @param code_point Receives the code point. It does not change after the last code point.
 * @return `TRUE` for a code point, or `FALSE` at the end of the text.
 */
SHMO_API bool32 utf8_code_points_next(utf8_code_points* self, u32* code_point);

#endif
