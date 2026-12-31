#ifndef SHMO_TOML_H
#define SHMO_TOML_H

/**
 * @file
 * TOML text: the parse of a text into a list of values, and the access to the values.
 *
 * The parse follows TOML 1.0. A text that does not obey TOML is not a failure. The parse gives one defect for it,
 * and it does not change the error code of the thread for it.
 *
 * The functions obey the interface rules. A function that fails sets the error code of the thread, and it does not
 * write to the destination. Refer to error_code.h and docs/toml.md.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/collection.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** The result of a size function that fails. */
#define TOML_SIZE_INVALID USIZE_MAX

/** The index of no value. */
#define TOML_VALUE_NONE U32_MAX

/** The largest number of bytes of a text. A position in the text is a `u32`. */
#define TOML_TEXT_SIZE_MAX U32_MAX

/**
 * The largest number of levels of nesting. The root is one level. Each array and each inline table is one level, and
 * so is each part of a key that names a table.
 */
#define TOML_NESTING_MAX 256

/** The kind of a value. */
typedef enum toml_kind {
    /** No value. */
    TOML_KIND_NONE = 0,
    /** The key of a member of a table. */
    TOML_KIND_KEY,
    /** The literal `false`. */
    TOML_KIND_FALSE,
    /** The literal `true`. */
    TOML_KIND_TRUE,
    /** An integer. An `i64` can hold it. */
    TOML_KIND_INTEGER,
    /** A floating-point number, an infinity, or a NaN. */
    TOML_KIND_FLOAT,
    /** A string of each of the four forms. */
    TOML_KIND_STRING,
    /** A date and a time with an offset from UTC. */
    TOML_KIND_OFFSET_DATE_TIME,
    /** A date and a time with no offset. */
    TOML_KIND_LOCAL_DATE_TIME,
    /** A date. */
    TOML_KIND_LOCAL_DATE,
    /** A time. */
    TOML_KIND_LOCAL_TIME,
    /** An array. */
    TOML_KIND_ARRAY,
    /** A table. */
    TOML_KIND_TABLE
} toml_kind;

/** The form in which the text writes a table or an array. */
typedef enum toml_form {
    /** The value is not a table and not an array. */
    TOML_FORM_NONE = 0,
    /** Brackets after a key or in an array: `{ x = 1 }` or `[1, 2]`. No other line of the text can extend it. */
    TOML_FORM_INLINE,
    /** A header: `[table]`, or `[[array]]` for an array and for each of its tables. The root also has this form. */
    TOML_FORM_HEADER,
    /** A table that a dotted key makes, such as `a` in `a.b = 1`. */
    TOML_FORM_DOTTED,
    /** A table that only the header of a table in it names, such as `a` in `[a.b]`. */
    TOML_FORM_IMPLICIT
} toml_form;

/** The defect of a text that does not obey TOML. */
typedef enum toml_defect {
    /** The text obeys TOML. */
    TOML_DEFECT_NONE = 0,
    /** The text ends in a header, a key, an array, or an inline table. */
    TOML_DEFECT_END_UNEXPECTED,
    /** The grammar does not permit this character at its position. */
    TOML_DEFECT_CHARACTER_UNEXPECTED,
    /** The text, also in a comment, contains a control character that is not a tab or the end of a line. */
    TOML_DEFECT_CONTROL_CHARACTER,
    /** The text contains bytes that are not correct UTF-8. */
    TOML_DEFECT_UTF8_INVALID,
    /** A key, or a part of a dotted key, must be at this position. */
    TOML_DEFECT_KEY_MISSING,
    /** A key has no `=` after it. */
    TOML_DEFECT_EQUALS_MISSING,
    /** An `=` has no value after it. */
    TOML_DEFECT_VALUE_MISSING,
    /** A word is not a value. A string with no quotation marks and `True` are examples. */
    TOML_DEFECT_VALUE_INVALID,
    /** A number has an incorrect form. */
    TOML_DEFECT_NUMBER_INVALID,
    /** An integer is smaller than `I64_MIN` or larger than `I64_MAX`. */
    TOML_DEFECT_INTEGER_OUT_OF_RANGE,
    /** A date or a time has an incorrect form, or it does not exist. */
    TOML_DEFECT_TIME_INVALID,
    /** A string has no quotation marks at its end. */
    TOML_DEFECT_STRING_NOT_CLOSED,
    /** A `\` in a string does not start a correct escape sequence. */
    TOML_DEFECT_ESCAPE_INVALID,
    /** A line has more text after its header or after its value. */
    TOML_DEFECT_LINE_END_MISSING,
    /** A value is at a level deeper than `TOML_NESTING_MAX`. */
    TOML_DEFECT_NESTING_TOO_DEEP,
    /** A table has two members with the same key. */
    TOML_DEFECT_KEY_REPEATED,
    /** A header defines a table that the text defined before. */
    TOML_DEFECT_TABLE_REPEATED,
    /** A part of a key names a value that is not a table, but the key needs a member of it. */
    TOML_DEFECT_KEY_NOT_TABLE,
    /** A key or a header adds to a table or an array that it cannot extend. An inline table is an example. */
    TOML_DEFECT_TABLE_CLOSED
} toml_defect;

/**
 * One value of a text. The children of an array are its items. The children of a table are its keys and its values, in
 * pairs: a key, then its value. The index of the value is the index of its key plus one.
 */
typedef struct toml_value {
    /**
     * The position of the first byte of the value in the text. A table or an array from a header has the place of that
     * header. A table that has no header and no brackets has the place of its key.
     */
    u32 start;
    /** The number of bytes from the first byte of the value to its last byte. */
    u32 size;
    /** The index of the array or of the table that has this child. `TOML_VALUE_NONE` for the root. */
    u32 parent;
    /** The index of the next child of the same parent, or `TOML_VALUE_NONE`. */
    u32 next;
    /** The index of the first child, or `TOML_VALUE_NONE`. */
    u32 first;
    /** The index of the last child, or `TOML_VALUE_NONE`. */
    u32 last;
    /** The number of items of an array, or the number of members of a table. Zero for each other kind. */
    u32 count;
    /** For the search of a key: the hash value of a key and its table. */
    u32 hash;
    /** For the search of a key: the index of the first key of the bucket that has the position of this value. */
    u32 bucket;
    /** For the search of a key: the index of the next key of the same bucket. */
    u32 bucket_next;
    /** The kind, a `toml_kind`. */
    u8 kind;
    /** The form of a table or of an array, a `toml_form`. */
    u8 form;
} toml_value;

/**
 * The collections of values. The functions are `toml_value_list_make`, `toml_value_array_make`, and
 * `toml_value_list_from_array`.
 */
COLLECTION_TYPEDEF(toml_value, toml_value);

/** The result of a parse. The document refers to the bytes of the text: keep the text while you use it. */
typedef struct toml_document {
    /** The text. */
    string text;
    /**
     * The values. The first value is the root, a table. A text that has a defect has no values. On failure, the data
     * is `NULL`.
     */
    toml_value_list values;
    /** For the search of a key: the number of buckets. */
    u32 bucket_count;
    /** The defect, or `TOML_DEFECT_NONE`. */
    toml_defect defect;
    /** The position of the first byte of the defect. */
    usize defect_position;
    /** The number of bytes of the defect. Zero for a text that ends too early. */
    usize defect_size;
    /**
     * The position of the first key or table, if the defect is a conflict with it. The defects from
     * `TOML_DEFECT_KEY_REPEATED` to `TOML_DEFECT_TABLE_CLOSED` have such a place. Zero for each other defect.
     */
    usize first_position;
    /** The number of bytes of the first key or table, or zero. */
    usize first_size;
} toml_document;

/** The parts of a date and a time. A part that the kind of the value does not have is zero. */
typedef struct toml_time_parts {
    /** The year, from 0 to 9999. */
    i32 year;
    /** The month, from 1 to 12. */
    i32 month;
    /** The day of the month, from 1 to 31. */
    i32 day;
    /** The hour, from 0 to 23. */
    i32 hour;
    /** The minute, from 0 to 59. */
    i32 minute;
    /** The second, from 0 to 60. The value 60 is a leap second. */
    i32 second;
    /** The nanosecond, from 0 to 999999999. */
    i32 nanosecond;
    /** The minutes that the local time is ahead of UTC. Negative for a time that is behind UTC. */
    i32 offset_minutes;
} toml_time_parts;

/**
 * Gives the size of the destination that `toml_parse` needs.
 *
 * The function examines the text without memory. Thus it cannot find a key or a table that comes two times, and it
 * counts each part of each header. The document can have fewer values than the destination has room for.
 *
 * @param text The text. It can be `NULL` only if its size is zero.
 * @return The number of bytes, or `TOML_SIZE_INVALID` on failure. The failures are the failures of `toml_parse` that do
 *         not depend on the destination. A text that does not obey the grammar needs zero bytes.
 */
SHMO_API usize toml_parse_size(string text);

/**
 * Parses a text, and writes its values into a destination.
 *
 * The function examines the text two times with the same code. The first time, it finds a defect of the grammar and
 * counts the values. The second time, it writes the values, and it finds a key or a table that is in conflict with a
 * different one. A document with such a defect has no values, but the bytes of the destination can be different.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`. It also shows that the text
 * has bytes and `NULL` data.
 * The code `ERROR_CODE_INPUT_TOO_LARGE` shows that the text has more bytes than `TOML_TEXT_SIZE_MAX`.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the size of the result is too large for a `usize`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than `toml_parse_size` gives.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an address that a `toml_value`
 * permits.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the text.
 *
 * @param destination The block that receives the values.
 * @param text The text. It can be `NULL` only if its size is zero.
 * @return The document. On failure, the data of its values is `NULL`.
 */
SHMO_API toml_document toml_parse(span destination, string text);

/**
 * Parses a text, and takes the memory for its values from an arena.
 *
 * The function examines the text one time: the list of the values grows in the arena. A text that has a defect takes no
 * memory. A defect of the grammar is the result also if the arena is too small. A conflict of two keys or tables is the
 * result only if the arena has sufficient bytes for the values before it.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`, or that the text has bytes and `NULL` data.
 * The code `ERROR_CODE_INPUT_TOO_LARGE` shows that the text has more bytes than `TOML_TEXT_SIZE_MAX`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes for the values.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the text is in the free bytes of the arena.
 *
 * @param memory The arena that gives the memory for the values.
 * @param text The text. It can be `NULL` only if its size is zero.
 * @return The document. On failure, the data of its values is `NULL`.
 */
SHMO_API toml_document toml_parse_in_arena(arena* memory, string text);

/**
 * Gives the kind of a value.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document, or `TOML_VALUE_NONE`.
 * @return The kind, or `TOML_KIND_NONE` for `TOML_VALUE_NONE`.
 */
SHMO_API toml_kind toml_get_kind(toml_document document, u32 value);

/**
 * Gives the first child of an array or of a table. The first child of a table is a key.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document, or `TOML_VALUE_NONE`.
 * @return The index of the first child, or `TOML_VALUE_NONE` if the value has no child.
 */
SHMO_API u32 toml_child_first(toml_document document, u32 value);

/**
 * Gives the next child of the parent of a value. The child after a key is the value of that key.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document, or `TOML_VALUE_NONE`.
 * @return The index of the next child, or `TOML_VALUE_NONE` if the value is the last child.
 */
SHMO_API u32 toml_child_next(toml_document document, u32 value);

/**
 * Finds the value of a member of a table. The time does not depend on the number of members.
 *
 * @param document A document that `toml_parse` gave.
 * @param table The index of a value of the document, or `TOML_VALUE_NONE`.
 * @param name The key of the member, in UTF-8 with no escape sequences. It is one part: a `.` does not divide it.
 * @return The index of the value of the member, or `TOML_VALUE_NONE`. A value that is not a table has no members.
 */
SHMO_API u32 toml_find_member(toml_document document, u32 table, string name);

/**
 * Gives the key of a value.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document, or `TOML_VALUE_NONE`.
 * @return The index of the key, or `TOML_VALUE_NONE` if the value is not the value of a member of a table.
 */
SHMO_API u32 toml_get_key(toml_document document, u32 value);

/**
 * Gives the text of a value, as the document contains it. A string includes its quotation marks and its escape
 * sequences. A table or an array from a header gives the text of that header.
 *
 * The function fails with `ERROR_CODE_ARGUMENT_INVALID` if the value is `TOML_VALUE_NONE`.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document.
 * @return The bytes of the value in the text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string toml_get_text(toml_document document, u32 value);

/**
 * Compares the characters of a string value or of a key with a text.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document, or `TOML_VALUE_NONE`.
 * @param expected The text in UTF-8.
 * @return `TRUE` if the value is a string or a key, and its characters are the bytes of the text.
 */
SHMO_API bool32 toml_string_match(toml_document document, u32 value, string expected);

/**
 * Gives the size of the destination that `toml_string_decode` needs.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document.
 * @return The number of bytes, or `TOML_SIZE_INVALID` on failure.
 */
SHMO_API usize toml_string_decode_size(toml_document document, u32 value);

/**
 * Writes the characters of a string value or of a key in UTF-8. The function replaces each escape sequence with its
 * character. Each end of a line in a multi-line string gives one line feed.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is not a string and not a key, or that the data of the
 * destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the text of the value.
 *
 * @param destination The block that receives the characters.
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document.
 * @return The characters in the destination, or a `string` that has `NULL` data on failure.
 */
SHMO_API string toml_string_decode(span destination, toml_document document, u32 value);

/**
 * Writes the characters of a string value or of a key in UTF-8 into memory from an arena, as `toml_string_decode` does.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`, or that the value is not a string and not a
 * key.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes for the characters.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the text of the value is in the free bytes of the arena.
 *
 * @param memory The arena that gives the memory for the characters.
 * @param document A document that `toml_parse` or `toml_parse_in_arena` gave.
 * @param value The index of a value of the document.
 * @return The characters, or a `string` that has `NULL` data on failure.
 */
SHMO_API string toml_string_decode_in_arena(arena* memory, toml_document document, u32 value);

/**
 * Gives the value of an integer as an `i64`. The parse makes sure that an `i64` can hold each integer.
 *
 * The function fails with `ERROR_CODE_ARGUMENT_INVALID` if the value is not an integer, or if the result pointer is
 * `NULL`. The value `1.0` is not an integer.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document.
 * @param result The object that receives the integer. The function changes it only on success.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 toml_number_to_i64(toml_document document, u32 value, i64* result);

/**
 * Gives the value of a floating-point number or of an integer as an `f64`. The result is the `f64` that is nearest to
 * the number.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is not a number, or that the result pointer is `NULL`.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is too large for an `f64`.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document.
 * @param result The object that receives the number. The function changes it only on success.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 toml_number_to_f64(toml_document document, u32 value, f64* result);

/**
 * Gives the parts of a date, of a time, or of a date and a time. The kind of the value tells which parts it has.
 * The digits of a second after the ninth digit of its fraction have no effect.
 *
 * The function fails with `ERROR_CODE_ARGUMENT_INVALID` if the value is not a date or a time, or if the result pointer
 * is `NULL`.
 *
 * @param document A document that `toml_parse` gave.
 * @param value The index of a value of the document.
 * @param result The object that receives the parts. The function changes it only on success.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 toml_time_to_parts(toml_document document, u32 value, toml_time_parts* result);

#endif
