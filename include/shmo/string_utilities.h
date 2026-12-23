#ifndef SHMO_STRING_UTILITIES_H
#define SHMO_STRING_UTILITIES_H

/**
 * @file
 * Operations on strings.
 *
 * A `string` refers to bytes that it does not own, and no function changes these bytes.
 * A function that makes a string writes it into a destination `span` that the caller gives.
 * For each such function, a function that has the suffix `_size` gives the necessary size.
 *
 * The destination can overlap the input strings. The function then keeps the bytes of each
 * input string until it copies them. If it cannot do this, it fails.
 *
 * A function that fails sets the error code of the thread, and it does not write to the
 * destination. Refer to error_code.h.
 *
 * A function that has the suffix `_in_arena` does the same work, but it takes the memory for
 * its result from an arena. Refer to docs/interface-rules.md.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/collection.h"
#include "shmo/memory_utilities.h"

/** A sequence of bytes that a function can read but cannot change. It has no terminator. */
typedef struct string {
    /** The first byte. The value can be `NULL` only if `size` is zero. */
    const char* data;
    /** The number of bytes. */
    usize size;
} string;

/**
 * The collections of strings. A `string_list` is a sequence of strings that a function can read
 * but cannot change. A `string_array` is a sequence of strings that a function can change.
 * The functions are `string_list_make`, `string_array_make`, and `string_list_from_array`.
 */
COLLECTION_TYPEDEF(string, string);

/** The result of a search that finds no occurrence. */
#define STRING_INDEX_NONE USIZE_MAX

/** The result of a size function that fails. */
#define STRING_SIZE_INVALID USIZE_MAX

/** Gives a `string` for a string literal. Use it as an expression in a function. */
#define STRING_LITERAL(Literal) string_make(("" Literal ""), sizeof(Literal) - 1)

/** Gives the initial value of a `string` object for a string literal. */
#define STRING_INITIALIZER(Literal) {("" Literal ""), sizeof(Literal) - 1}

/* ---------------------------------------------------------------------------------------------
 * Strings that use the bytes of their inputs
 * ------------------------------------------------------------------------------------------ */

/**
 * Makes a `string` from its parts.
 *
 * @param data The first byte. It can be `NULL` only if `size` is zero.
 * @param size The number of bytes.
 * @return The `string`.
 */
static inline string string_make(const char* data, usize size) {
    string text;

    text.data = data;
    text.size = size;
    return text;
}

/**
 * Makes a `string` from a C string.
 *
 * @param text A sequence of bytes that ends with a zero byte. It can be `NULL`.
 * @return The bytes before the zero byte. The result is empty if `text` is `NULL`.
 */
SHMO_API string string_from_terminated(const char* text);

/**
 * Tells if a string has no bytes.
 *
 * @param text The string.
 * @return `TRUE` if the size is zero, and `FALSE` if not.
 */
static inline bool32 string_is_empty(string text) { return text.size == 0; }

/**
 * Tells if two strings contain the same bytes.
 *
 * @param left The first string.
 * @param right The second string.
 * @return `TRUE` if the sizes and all bytes are equal, and `FALSE` if not.
 */
SHMO_API bool32 string_match(string left, string right);

/**
 * Compares two strings byte by byte. Each byte is an unsigned number.
 *
 * @param left The first string.
 * @param right The second string.
 * @return Zero if the strings are equal. A negative number if `left` comes first in sequence.
 *         A positive number if `right` comes first. A string comes before each longer string
 *         that starts with it.
 */
SHMO_API i32 string_compare(string left, string right);

/**
 * Tells if a string starts with a different string.
 *
 * @param text The string to examine.
 * @param prefix The bytes to look for. An empty prefix gives `TRUE`.
 * @return `TRUE` if the first bytes of `text` are equal to `prefix`, and `FALSE` if not.
 */
SHMO_API bool32 string_starts_with(string text, string prefix);

/**
 * Tells if a string ends with a different string.
 *
 * @param text The string to examine.
 * @param suffix The bytes to look for. An empty suffix gives `TRUE`.
 * @return `TRUE` if the last bytes of `text` are equal to `suffix`, and `FALSE` if not.
 */
SHMO_API bool32 string_ends_with(string text, string suffix);

/**
 * Finds the first occurrence of a pattern in a string. The work does not grow faster than the sum
 * of the two sizes.
 *
 * @param text The string to examine.
 * @param pattern The bytes to look for. An empty pattern occurs at the position zero.
 * @return The position of the first byte of the occurrence, or `STRING_INDEX_NONE`.
 */
SHMO_API usize string_find(string text, string pattern);

/**
 * Finds the last occurrence of a pattern in a string. The work does not grow faster than the sum
 * of the two sizes.
 *
 * @param text The string to examine.
 * @param pattern The bytes to look for. An empty pattern occurs at the position `text.size`.
 * @return The position of the first byte of the occurrence, or `STRING_INDEX_NONE`.
 */
SHMO_API usize string_find_last(string text, string pattern);

/**
 * Gives a part of a string.
 *
 * @param text The string.
 * @param start The position of the first byte of the part.
 * @param end The position after the last byte of the part.
 * @return The part. If `start` is larger than `end`, or `end` is larger than `text.size`,
 *         the function sets `ERROR_CODE_RANGE_INVALID` and gives a `string` that has `NULL` data.
 *         The empty part of a string that has `NULL` data also has `NULL` data, and it is not a
 *         failure. Thus `NULL` data shows a failure only for a string that has data.
 */
SHMO_API string string_slice(string text, usize start, usize end);

/**
 * Removes the white space at the start and at the end of a string. White space is a space,
 * a tab, a line feed, a vertical tab, a form feed, or a carriage return.
 *
 * @param text The string.
 * @return The part of the string between the white space.
 */
SHMO_API string string_trim(string text);

/**
 * Removes the white space at the start of a string.
 *
 * @param text The string.
 * @return The part of the string after the white space.
 */
SHMO_API string string_trim_start(string text);

/**
 * Removes the white space at the end of a string.
 *
 * @param text The string.
 * @return The part of the string before the white space.
 */
SHMO_API string string_trim_end(string text);

/**
 * Divides a string at the first occurrence of a separator.
 *
 * @param text The string.
 * @param separator The bytes to look for. An empty separator does not occur in a string.
 * @param before Receives the part before the separator. Without a separator, it receives `text`.
 * @param after Receives the part after the separator. Without a separator, it receives the
 *        empty string at the end of `text`.
 * @return `TRUE` if the string contains the separator, and `FALSE` if not.
 */
SHMO_API bool32 string_cut(string text, string separator, string* before, string* after);

/* ---------------------------------------------------------------------------------------------
 * Steps through a text
 *
 * An object holds the position in the text. Each step gives the next piece. A piece refers to
 * the bytes of the text. The steps take no memory, and they do not fail.
 * ------------------------------------------------------------------------------------------ */

/** The steps through the parts of a text between the occurrences of a separator. */
typedef struct string_parts {
    /** The bytes that no step gave. */
    string rest;
    /** The separator. */
    string separator;
    /** `TRUE` after the last part. */
    bool32 finished;
} string_parts;

/** The steps through the lines of a text. */
typedef struct string_lines {
    /** The bytes that no step gave. */
    string rest;
} string_lines;

/**
 * Starts the steps through the parts of a text.
 *
 * @param text The text.
 * @param separator The bytes between two parts. A separator that has no bytes does not occur.
 * @return The steps, before the first part.
 */
SHMO_API string_parts string_parts_start(string text, string separator);

/**
 * Gives the next part of a text.
 *
 * A text has one part more than it has separators. Thus a part can be empty, and an empty text
 * has one empty part.
 *
 * @param self The steps.
 * @param part Receives the part, without the separator. It does not change after the last part.
 * @return `TRUE` for a part, or `FALSE` after the last part.
 */
SHMO_API bool32 string_parts_next(string_parts* self, string* part);

/**
 * Starts the steps through the lines of a text.
 *
 * @param text The text.
 * @return The steps, before the first line.
 */
SHMO_API string_lines string_lines_start(string text);

/**
 * Gives the next line of a text.
 *
 * An LF ends a line, and also a CR and an LF together. A CR alone is a byte of its line. The end
 * of the text ends the last line. A line end that is the last bytes of the text does not start
 * one more line. Thus an empty text has no line.
 *
 * @param self The steps.
 * @param line Receives the line, without the line end. It does not change after the last line.
 * @return `TRUE` for a line, or `FALSE` after the last line.
 */
SHMO_API bool32 string_lines_next(string_lines* self, string* line);

/* ---------------------------------------------------------------------------------------------
 * Strings that the function writes into a destination
 *
 * Each function gives a `string` or a pointer that refers to the start of the destination.
 * On failure, the data of the `string` or the pointer is `NULL`.
 *
 * Each function can fail with three error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * It also shows that a string that has bytes has `NULL` data.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the result is too large for a `usize`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 *
 * Each size function gives `STRING_SIZE_INVALID` on failure.
 *
 * A function that has the suffix `_in_arena` has no destination. It fails with
 * `ERROR_CODE_ARGUMENT_INVALID` for an arena that is `NULL`, and with `ERROR_CODE_ARENA_FULL` for
 * an arena that has too few free bytes. The code `ERROR_CODE_SPAN_OVERLAP` shows a string that is
 * in the free bytes of the arena.
 * ------------------------------------------------------------------------------------------ */

/**
 * Gives the size of the destination that `string_copy` needs.
 *
 * @param text The string to copy.
 * @return The number of bytes.
 */
SHMO_API usize string_copy_size(string text);

/**
 * Copies a string into a destination.
 *
 * @param destination The block that receives the bytes. It can overlap `text`.
 * @param text The string to copy.
 * @return The copy, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_copy(span destination, string text);

/**
 * Copies a string into memory from an arena.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The string to copy.
 * @return The copy, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_copy_in_arena(arena* memory, string text);

/**
 * Gives the size of the destination that `string_concatenate` needs.
 *
 * @param left The first string.
 * @param right The second string.
 * @return The number of bytes, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize string_concatenate_size(string left, string right);

/**
 * Writes two strings one after the other into a destination.
 *
 * @param destination The block that receives the bytes. It can overlap the two strings.
 * @param left The first string.
 * @param right The second string.
 * @return The result, or a `string` that has `NULL` data on failure. The function fails with
 *         `ERROR_CODE_SPAN_OVERLAP` if each string has bytes where the result puts the
 *         other string.
 */
SHMO_API string string_concatenate(span destination, string left, string right);

/**
 * Writes two strings into memory from an arena, one after the other.
 *
 * @param memory The arena that gives the memory for the result.
 * @param left The first string.
 * @param right The second string.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_concatenate_in_arena(arena* memory, string left, string right);

/**
 * Gives the size of the destination that `string_join` needs.
 *
 * @param parts The strings to join. It can be `NULL` only if `count` is zero.
 * @param count The number of strings.
 * @param separator The string to put between each two strings.
 * @return The number of bytes, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize string_join_size(const string* parts, usize count, string separator);

/**
 * Writes a sequence of strings into a destination, with a separator between each two strings.
 *
 * The function writes the strings from the first to the last, or from the last to the first.
 * It selects the sequence that keeps the bytes of each string until it copies them.
 *
 * @param destination The block that receives the bytes. It can overlap the strings and the
 *        separator. It must not overlap the array `parts`.
 * @param parts The strings to join. It can be `NULL` only if `count` is zero.
 * @param count The number of strings.
 * @param separator The string to put between each two strings.
 * @return The result, or a `string` that has `NULL` data on failure. The function fails with
 *         `ERROR_CODE_SPAN_OVERLAP` if the two sequences each change a string before its copy.
 */
SHMO_API string string_join(span destination, const string* parts, usize count, string separator);

/**
 * Joins a sequence of strings in memory from an arena, with a separator between each two strings.
 *
 * @param memory The arena that gives the memory for the result.
 * @param parts The strings. It can be `NULL` only if `count` is zero.
 * @param count The number of strings.
 * @param separator The string between two strings. It can be empty.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_join_in_arena(arena* memory, const string* parts, usize count, string separator);

/**
 * Gives the size of the destination that `string_repeat` needs.
 *
 * @param text The string to repeat.
 * @param count The number of copies.
 * @return The number of bytes, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize string_repeat_size(string text, usize count);

/**
 * Writes a number of copies of a string one after the other into a destination.
 *
 * @param destination The block that receives the bytes. It can overlap `text`.
 * @param text The string to repeat.
 * @param count The number of copies.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_repeat(span destination, string text, usize count);

/**
 * Writes a number of copies of a string into memory from an arena, one after the other.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The string to repeat.
 * @param count The number of copies.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_repeat_in_arena(arena* memory, string text, usize count);

/**
 * Gives the size of the destination that `string_replace` needs.
 *
 * @param text The string to examine.
 * @param pattern The bytes to look for. It must not be empty.
 * @param replacement The bytes to put in the position of each occurrence.
 * @return The number of bytes, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize string_replace_size(string text, string pattern, string replacement);

/**
 * Writes a string into a destination with each occurrence of a pattern replaced.
 *
 * The function looks for the occurrences from the start of the string. An occurrence does not
 * start in a different occurrence.
 *
 * @param destination The block that receives the bytes. It can overlap `text`. The function
 *        can use all its bytes while it operates.
 * @param text The string to examine.
 * @param pattern The bytes to look for. An empty pattern gives `ERROR_CODE_ARGUMENT_INVALID`.
 * @param replacement The bytes to put in the position of each occurrence.
 * @return The result, or a `string` that has `NULL` data on failure. The function fails with
 *         `ERROR_CODE_SPAN_OVERLAP` in two conditions. The first is that `pattern` or
 *         `replacement` has bytes where the function writes. The second is that `text` starts
 *         before the destination, overlaps it, and is larger than it.
 */
SHMO_API string string_replace(span destination, string text, string pattern, string replacement);

/**
 * Copies a string into memory from an arena, with each occurrence of a pattern replaced.
 *
 * The function looks for each occurrence one time. `string_replace` with its size function looks three times.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The string to copy.
 * @param pattern The string to find. It must not be empty.
 * @param replacement The string that replaces each occurrence.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_replace_in_arena(arena* memory, string text, string pattern, string replacement);

/**
 * Gives the size of the destination that `string_to_upper` needs.
 *
 * @param text The string to change.
 * @return The number of bytes.
 */
SHMO_API usize string_to_upper_size(string text);

/**
 * Writes a string into a destination with each ASCII letter in upper case.
 *
 * @param destination The block that receives the bytes. It can overlap `text`.
 * @param text The string to change.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_to_upper(span destination, string text);

/**
 * Writes a string into memory from an arena, with each ASCII letter in upper case.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The string to change.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_to_upper_in_arena(arena* memory, string text);

/**
 * Gives the size of the destination that `string_to_lower` needs.
 *
 * @param text The string to change.
 * @return The number of bytes.
 */
SHMO_API usize string_to_lower_size(string text);

/**
 * Writes a string into a destination with each ASCII letter in lower case.
 *
 * @param destination The block that receives the bytes. It can overlap `text`.
 * @param text The string to change.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_to_lower(span destination, string text);

/**
 * Writes a string into memory from an arena, with each ASCII letter in lower case.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The string to change.
 * @return The result, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_to_lower_in_arena(arena* memory, string text);

/**
 * Gives the size of the destination that `string_to_terminated` needs.
 *
 * @param text The string to change into a C string.
 * @return The number of bytes, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize string_to_terminated_size(string text);

/**
 * Writes a string into a destination as a C string, with a zero byte after its last byte.
 * The function does not look for zero bytes in the string.
 *
 * @param destination The block that receives the bytes. It can overlap `text`.
 * @param text The string to change into a C string.
 * @return The start of the destination, or `NULL` on failure.
 */
SHMO_API char* string_to_terminated(span destination, string text);

/**
 * Writes a string into memory from an arena as a C string, with a zero byte after its last byte.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The string to change into a C string.
 * @return The first byte of the C string, or `NULL` on failure.
 */
SHMO_API char* string_to_terminated_in_arena(arena* memory, string text);

/* ---------------------------------------------------------------------------------------------
 * Numbers as text
 *
 * The base of a number is from `STRING_BASE_MIN` to `STRING_BASE_MAX`. A digit above 9 is a
 * letter: `a` is 10 and `z` is 35. The text has no prefix for the base.
 *
 * A function that writes an integer writes a minus sign before a negative number. It writes
 * lowercase letters, and no zeros before the first digit that is not zero. Zero gives the text
 * `0`. A base that is not correct is a failure with the code `ERROR_CODE_ARGUMENT_INVALID`.
 *
 * A function that reads an integer reads all bytes of the text. The text has one digit or more,
 * and the letters can be uppercase or lowercase. White space, a plus sign, and a separator
 * between the digits are not correct.
 * ------------------------------------------------------------------------------------------ */

/** The smallest base of a number in a text. */
#define STRING_BASE_MIN 2

/** The largest base of a number in a text. */
#define STRING_BASE_MAX 36

/** The largest number of bytes that `string_from_u64` or `string_from_i64` writes: 64 digits and a sign. */
#define STRING_NUMBER_SIZE_MAX 65

/**
 * Gives the size of the destination that `string_from_u64` needs.
 *
 * @param value The number.
 * @param base The base of the text.
 * @return The number of bytes, from 1 to `STRING_NUMBER_SIZE_MAX`, or `STRING_SIZE_INVALID` for
 *         a base that is not correct.
 */
SHMO_API usize string_from_u64_size(u64 value, u32 base);

/**
 * Writes an unsigned integer as text into a destination.
 *
 * @param destination The block that receives the bytes.
 * @param value The number.
 * @param base The base of the text.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_u64(span destination, u64 value, u32 base);

/**
 * Writes an unsigned integer as text into memory from an arena.
 *
 * @param memory The arena that gives the memory for the result.
 * @param value The number.
 * @param base The base of the text.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_u64_in_arena(arena* memory, u64 value, u32 base);

/**
 * Gives the size of the destination that `string_from_i64` needs.
 *
 * @param value The number.
 * @param base The base of the text.
 * @return The number of bytes, from 1 to `STRING_NUMBER_SIZE_MAX`, or `STRING_SIZE_INVALID` for
 *         a base that is not correct.
 */
SHMO_API usize string_from_i64_size(i64 value, u32 base);

/**
 * Writes a signed integer as text into a destination.
 *
 * @param destination The block that receives the bytes.
 * @param value The number.
 * @param base The base of the text.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_i64(span destination, i64 value, u32 base);

/**
 * Writes a signed integer as text into memory from an arena.
 *
 * @param memory The arena that gives the memory for the result.
 * @param value The number.
 * @param base The base of the text.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_i64_in_arena(arena* memory, i64 value, u32 base);

/**
 * Reads an unsigned integer from a text.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the base is not correct, that the result
 * pointer is `NULL`, or that the text has bytes and `NULL` data.
 * The code `ERROR_CODE_NUMBER_INVALID` shows that the text is not a number in the base.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is larger than `U64_MAX`.
 *
 * @param text The text of the number, with no sign.
 * @param base The base of the text.
 * @param value Receives the number. It does not change on failure.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 string_to_u64(string text, u32 base, u64* value);

/**
 * Reads a signed integer from a text.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the base is not correct, that the result
 * pointer is `NULL`, or that the text has bytes and `NULL` data.
 * The code `ERROR_CODE_NUMBER_INVALID` shows that the text is not a number in the base.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is smaller than `I64_MIN` or
 * larger than `I64_MAX`.
 *
 * @param text The text of the number. It can start with a minus sign.
 * @param base The base of the text.
 * @param value Receives the number. It does not change on failure.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 string_to_i64(string text, u32 base, i64* value);

/* ---------------------------------------------------------------------------------------------
 * Floating-point numbers as text
 *
 * A function that writes a number writes the shortest decimal text that gives the same number
 * again, such as `0.1`, `3.0`, and `1e30`. The text always has a fraction or an exponent. An
 * infinity is `inf` or `-inf`, and a NaN is `nan`.
 * ------------------------------------------------------------------------------------------ */

/** The largest number of bytes that `string_from_f64` or `string_from_f32` writes. */
#define STRING_FLOAT_SIZE_MAX 24

/**
 * Gives the size of the destination that `string_from_f64` needs.
 *
 * @param value The number.
 * @return The number of bytes, from 3 to `STRING_FLOAT_SIZE_MAX`.
 */
SHMO_API usize string_from_f64_size(f64 value);

/**
 * Writes the shortest decimal text of an `f64` into a destination.
 *
 * @param destination The block that receives the bytes.
 * @param value The number.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_f64(span destination, f64 value);

/**
 * Writes the shortest decimal text of an `f64` into memory from an arena.
 *
 * @param memory The arena that gives the memory for the result.
 * @param value The number.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_f64_in_arena(arena* memory, f64 value);

/**
 * Gives the size of the destination that `string_from_f32` needs.
 *
 * @param value The number.
 * @return The number of bytes, from 3 to `STRING_FLOAT_SIZE_MAX`.
 */
SHMO_API usize string_from_f32_size(f32 value);

/**
 * Writes the shortest decimal text of an `f32` into a destination.
 *
 * @param destination The block that receives the bytes.
 * @param value The number.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_f32(span destination, f32 value);

/**
 * Writes the shortest decimal text of an `f32` into memory from an arena.
 *
 * @param memory The arena that gives the memory for the result.
 * @param value The number.
 * @return The text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string string_from_f32_in_arena(arena* memory, f32 value);

/**
 * Reads an `f64` from a text.
 *
 * The result is the `f64` that is nearest to the number of the text. The forms of the text are
 * the forms of `float_text_decode`. Refer to float_text.h.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the result pointer is `NULL`, or that the
 * text has bytes and `NULL` data.
 * The code `ERROR_CODE_NUMBER_INVALID` shows that the text is not a number.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is too large for an `f64`.
 *
 * @param text The text of the number.
 * @param value Receives the number. It does not change on failure.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 string_to_f64(string text, f64* value);

/**
 * Reads an `f32` from a text.
 *
 * The result is the `f32` that is nearest to the number of the text. The forms of the text are
 * the forms of `float_text_decode`. Refer to float_text.h.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the result pointer is `NULL`, or that the
 * text has bytes and `NULL` data.
 * The code `ERROR_CODE_NUMBER_INVALID` shows that the text is not a number.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is too large for an `f32`.
 *
 * @param text The text of the number.
 * @param value Receives the number. It does not change on failure.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 string_to_f32(string text, f32* value);

/* ---------------------------------------------------------------------------------------------
 * Lists of strings that the function writes into a destination
 *
 * The function writes `string` objects into the destination. On failure, the data of the
 * list is `NULL`.
 * ------------------------------------------------------------------------------------------ */

/**
 * Gives the size of the destination that `string_list_from_terminated` needs.
 *
 * @param texts The C strings. It can be `NULL` only if `count` is zero.
 * @param count The number of C strings.
 * @return The number of bytes, or `STRING_SIZE_INVALID` on failure.
 */
SHMO_API usize string_list_from_terminated_size(const char* const* texts, usize count);

/**
 * Makes a list of strings from an array of C strings.
 *
 * The function writes one `string` for each C string into the destination. It does not copy
 * the bytes of the C strings. Thus the list is correct only while the C strings stay in memory.
 *
 * The function can fail with these error codes, in addition to the three common codes.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an
 * address that a `string` permits.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the array `texts` or
 * one of the C strings.
 *
 * @param destination The block that receives the `string` objects.
 * @param texts The C strings. It can be `NULL` only if `count` is zero. An element that is
 *        `NULL` gives an empty string.
 * @param count The number of C strings.
 * @return The list, or a `string_list` that has `NULL` data on failure. A list that has no
 *         strings has the data of the destination.
 */
SHMO_API string_list string_list_from_terminated(span destination, const char* const* texts, usize count);

/**
 * Makes a list of strings from an array of C strings, with memory from an arena.
 *
 * The function does not copy the bytes of the C strings. Thus the list is correct only while the C strings stay
 * in memory.
 *
 * @param memory The arena that gives the memory for the result.
 * @param texts The C strings. It can be `NULL` only if `count` is zero. An element that is
 *        `NULL` gives an empty string.
 * @param count The number of C strings.
 * @return The list, or a `string_list` that has `NULL` data on failure.
 */
SHMO_API string_list string_list_from_terminated_in_arena(arena* memory, const char* const* texts, usize count);

#endif
