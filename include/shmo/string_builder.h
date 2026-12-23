#ifndef SHMO_STRING_BUILDER_H
#define SHMO_STRING_BUILDER_H

/**
 * @file
 * A text that a program writes part by part into memory from an arena.
 *
 * `string_builder_start` starts a text, each add function adds one part, and `string_builder_end`
 * gives the text as one `string`.
 *
 * The caller can take other memory from the arena between two parts. The builder then copies its
 * text into a block that has room for two times the text. Thus the number of bytes that it copies
 * increases as the size of the text. The bytes of the old block stay in the arena until the
 * caller resets it.
 *
 * The first failure stops the builder. It sets the error code, and the builder then ignores each
 * subsequent part. `string_builder_end` reports the failure again. Thus one examination after
 * `string_builder_end` is sufficient.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/error_code.h"
#include "shmo/string_utilities.h"

/** A text in construction. */
typedef struct string_builder {
    /** The arena that gives the memory. */
    arena* memory;
    /** The first byte of the text, or `NULL` before the first part. */
    char* data;
    /** The number of bytes of the text. */
    usize size;
    /** The number of bytes that the builder has from the arena. */
    usize capacity;
    /** The first failure, or `ERROR_CODE_NONE`. */
    error_code failure;
} string_builder;

/** The position of a part in a field that has more room than the part. */
typedef enum string_alignment {
    /** The part is at the start of the field. */
    STRING_ALIGNMENT_LEFT,
    /** The part is at the end of the field. */
    STRING_ALIGNMENT_RIGHT,
    /** The part is in the middle. If the room is not even, its end gets one fill character more. */
    STRING_ALIGNMENT_CENTER
} string_alignment;

/**
 * Starts a text. The builder takes no memory before its first part.
 *
 * If the arena is `NULL`, the builder fails with `ERROR_CODE_ARGUMENT_INVALID`.
 *
 * @param memory The arena that gives the memory for the text.
 * @return The builder.
 */
SHMO_API string_builder string_builder_start(arena* memory);

/**
 * Adds a string to a text.
 *
 * The builder fails with `ERROR_CODE_ARGUMENT_INVALID` if the string has bytes and `NULL` data, or
 * if the arena has no block. The code `ERROR_CODE_SPAN_OVERLAP` shows that the string has bytes in
 * the free bytes of the arena. The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few
 * free bytes. The code `ERROR_CODE_SIZE_OVERFLOW` shows that the text is too large for a `usize`.
 *
 * @param self The builder.
 * @param part The string. It can be a part of the text itself.
 */
SHMO_API void string_builder_add(string_builder* self, string part);

/**
 * Adds a string to a text many times.
 *
 * The failures are the failures of `string_builder_add`.
 *
 * @param self The builder.
 * @param part The string.
 * @param count The number of times. Zero adds nothing.
 */
SHMO_API void string_builder_add_repeat(string_builder* self, string part, usize count);

/**
 * Adds a string in a field to a text. Fill characters before the string, after it, or on its two
 * sides make it as wide as the field.
 *
 * The width counts code points, and not bytes. Bytes that are not correct UTF-8 count as the
 * code points that `utf8_code_points_next` gives. A string that is wider than the field gets no
 * fill characters, and no byte of it goes away.
 *
 * The builder also fails with `ERROR_CODE_ARGUMENT_INVALID` if the alignment is not a
 * `string_alignment`, or if UTF-8 has no form for the fill character. The other failures are the
 * failures of `string_builder_add`.
 *
 * @param self The builder.
 * @param part The string.
 * @param width The number of code points of the field.
 * @param alignment The position of the string in the field.
 * @param fill The fill character.
 */
SHMO_API void string_builder_add_aligned(string_builder* self, string part, usize width, string_alignment alignment,
                                         u32 fill);

/**
 * Adds a code point in UTF-8 to a text. A character such as `','` is a code point.
 *
 * The builder also fails with `ERROR_CODE_ARGUMENT_INVALID` if the value is a surrogate or is
 * above U+10FFFF. The other failures are the failures of `string_builder_add`.
 *
 * @param self The builder.
 * @param code_point The code point.
 */
SHMO_API void string_builder_add_code_point(string_builder* self, u32 code_point);

/**
 * Adds the text of an unsigned integer to a text. The text is the text of `string_from_u64`.
 *
 * The builder also fails with `ERROR_CODE_ARGUMENT_INVALID` if the base is not correct. The other
 * failures are the failures of `string_builder_add`.
 *
 * @param self The builder.
 * @param value The number.
 * @param base The base, from `STRING_BASE_MIN` to `STRING_BASE_MAX`.
 */
SHMO_API void string_builder_add_u64(string_builder* self, u64 value, u32 base);

/**
 * Adds the text of a signed integer to a text. The text is the text of `string_from_i64`.
 *
 * The failures are the failures of `string_builder_add_u64`.
 *
 * @param self The builder.
 * @param value The number.
 * @param base The base, from `STRING_BASE_MIN` to `STRING_BASE_MAX`.
 */
SHMO_API void string_builder_add_i64(string_builder* self, i64 value, u32 base);

/**
 * Adds the shortest text of an `f64` to a text. The text is the text of `string_from_f64`.
 *
 * The failures are the failures of `string_builder_add`.
 *
 * @param self The builder.
 * @param value The number.
 */
SHMO_API void string_builder_add_f64(string_builder* self, f64 value);

/**
 * Adds the shortest text of an `f32` to a text. The text is the text of `string_from_f32`.
 *
 * The failures are the failures of `string_builder_add`.
 *
 * @param self The builder.
 * @param value The number.
 */
SHMO_API void string_builder_add_f32(string_builder* self, f32 value);

/**
 * Ends a text. The builder is then ready for the first part of a new text.
 *
 * After a failure, the function sets the error code of the first failure again.
 *
 * @param self The builder.
 * @return The text, or a `string` that has `NULL` data after a failure. A text that has no parts
 *         has no bytes, and its data is not `NULL`.
 */
SHMO_API string string_builder_end(string_builder* self);

#endif
