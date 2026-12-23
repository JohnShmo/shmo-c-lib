#ifndef SHMO_JSON_H
#define SHMO_JSON_H

/**
 * @file
 * JSON text: the parse of a text into a list of values, the access to the values, and a writer.
 * The writer makes a text in an arena.
 *
 * The parse follows RFC 8259. A text that does not obey the grammar is not a failure. The parse
 * gives one defect for it, and it does not change the error code of the thread for it.
 *
 * The functions obey the interface rules. A function that fails sets the error code of the
 * thread, and it does not write to the destination. Refer to error_code.h and docs/json.md.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/collection.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** The result of a size function that fails. */
#define JSON_SIZE_INVALID USIZE_MAX

/** The index of no value. */
#define JSON_VALUE_NONE U32_MAX

/** The largest number of bytes of a text. A position in the text is a `u32`. */
#define JSON_TEXT_SIZE_MAX U32_MAX

/** The largest number of levels of nesting. Each array and each object is one level. */
#define JSON_NESTING_MAX 256

/** The kind of a value. */
typedef enum json_kind {
    /** No value. */
    JSON_KIND_NONE = 0,
    /** The literal `null`. */
    JSON_KIND_NULL,
    /** The literal `false`. */
    JSON_KIND_FALSE,
    /** The literal `true`. */
    JSON_KIND_TRUE,
    /** A number. */
    JSON_KIND_NUMBER,
    /** A string. */
    JSON_KIND_STRING,
    /** An array. */
    JSON_KIND_ARRAY,
    /** An object. */
    JSON_KIND_OBJECT
} json_kind;

/** The defect of a text that does not obey the grammar. */
typedef enum json_defect {
    /** The text obeys the grammar. */
    JSON_DEFECT_NONE = 0,
    /** The text ends before its value is complete. An empty text is an example. */
    JSON_DEFECT_END_UNEXPECTED,
    /** The grammar does not permit this byte at its position. */
    JSON_DEFECT_CHARACTER_UNEXPECTED,
    /** A number does not have a digit where the grammar needs one, or it has a zero before a digit. */
    JSON_DEFECT_NUMBER_INVALID,
    /** A string contains a control character U+0000 to U+001F. */
    JSON_DEFECT_CONTROL_CHARACTER,
    /** A `\` in a string does not start a correct escape sequence. */
    JSON_DEFECT_ESCAPE_INVALID,
    /** A string contains bytes that are not correct UTF-8. */
    JSON_DEFECT_UTF8_INVALID,
    /** An array or an object is at a level deeper than `JSON_NESTING_MAX`. */
    JSON_DEFECT_NESTING_TOO_DEEP
} json_defect;

/**
 * One value of a text. The children of an array are its items. The children of an object are
 * its names and its values, in pairs: a name, then its value. Each name is a string.
 */
typedef struct json_value {
    /** The position of the first byte of the value in the text. */
    u32 start;
    /** The number of bytes from the first byte of the value to its last byte. */
    u32 size;
    /** The index of the next child of the same parent, or `JSON_VALUE_NONE`. */
    u32 next;
    /** The number of items of an array, or the number of members of an object. Zero for each other kind. */
    u32 count;
    /** The kind, a `json_kind`. */
    u8 kind;
} json_value;

/**
 * The collections of values. The functions are `json_value_list_make`, `json_value_array_make`,
 * and `json_value_list_from_array`.
 */
COLLECTION_TYPEDEF(json_value, json_value);

/** The result of a parse. The document refers to the bytes of the text: keep the text while you use it. */
typedef struct json_document {
    /** The text. */
    string text;
    /**
     * The values in the sequence of their start positions. The first value is the root. The first
     * child of a value follows it directly. A text that has a defect has no values. On failure,
     * the data is `NULL`.
     */
    json_value_list values;
    /** The defect, or `JSON_DEFECT_NONE`. */
    json_defect defect;
    /** The position of the first byte of the defect. The size of the text if the text ends too early. */
    usize defect_position;
} json_document;

/**
 * Gives the size of the destination that `json_parse` needs.
 *
 * @param text The text. It can be `NULL` only if its size is zero.
 * @return The number of bytes, or `JSON_SIZE_INVALID` on failure. The failures are the failures
 *         of `json_parse` that do not depend on the destination. A text that has a defect needs
 *         zero bytes.
 */
SHMO_API usize json_parse_size(string text);

/**
 * Parses a text, and writes its values into a destination.
 *
 * The function examines the text two times with the same code. The first time, it finds the
 * defect and counts the values. The second time, it writes the values.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`. It
 * also shows that the text has bytes and `NULL` data.
 * The code `ERROR_CODE_INPUT_TOO_LARGE` shows that the text has more bytes than `JSON_TEXT_SIZE_MAX`.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the size of the result is too large for a `usize`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an address
 * that a `json_value` permits.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the text.
 *
 * @param destination The block that receives the values.
 * @param text The text. It can be `NULL` only if its size is zero.
 * @return The document. On failure, the data of its values is `NULL`.
 */
SHMO_API json_document json_parse(span destination, string text);

/**
 * Parses a text, and takes the memory for its values from an arena.
 *
 * The function examines the text one time: the list of the values grows in the arena. A text that has a defect takes
 * no memory.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`, or that the text has bytes and `NULL` data.
 * The code `ERROR_CODE_INPUT_TOO_LARGE` shows that the text has more bytes than `JSON_TEXT_SIZE_MAX`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes for the values.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the text is in the free bytes of the arena.
 *
 * @param memory The arena that gives the memory for the values.
 * @param text The text. It can be `NULL` only if its size is zero.
 * @return The document. On failure, the data of its values is `NULL`.
 */
SHMO_API json_document json_parse_in_arena(arena* memory, string text);

/**
 * Gives the kind of a value.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document, or `JSON_VALUE_NONE`.
 * @return The kind, or `JSON_KIND_NONE` for `JSON_VALUE_NONE`.
 */
SHMO_API json_kind json_get_kind(json_document document, u32 value);

/**
 * Gives the first child of an array or of an object.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document, or `JSON_VALUE_NONE`.
 * @return The index of the first child, or `JSON_VALUE_NONE` if the value has no child.
 */
SHMO_API u32 json_child_first(json_document document, u32 value);

/**
 * Gives the next child of the parent of a value.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document, or `JSON_VALUE_NONE`.
 * @return The index of the next child, or `JSON_VALUE_NONE` if the value is the last child.
 */
SHMO_API u32 json_child_next(json_document document, u32 value);

/**
 * Finds the value of a member of an object. If the object has two members with the name, the
 * function gives the value of the first member.
 *
 * @param document A document that `json_parse` gave.
 * @param object The index of a value of the document, or `JSON_VALUE_NONE`.
 * @param name The name of the member, in UTF-8 with no escape sequences.
 * @return The index of the value of the member, or `JSON_VALUE_NONE`. A value that is not an
 *         object has no members.
 */
SHMO_API u32 json_find_member(json_document document, u32 object, string name);

/**
 * Gives the text of a value, as the document contains it. A string includes its quotation marks
 * and its escape sequences.
 *
 * The function fails with `ERROR_CODE_ARGUMENT_INVALID` if the value is `JSON_VALUE_NONE`.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document.
 * @return The bytes of the value in the text, or a `string` that has `NULL` data on failure.
 */
SHMO_API string json_get_text(json_document document, u32 value);

/**
 * Compares the characters of a string value with a text.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document, or `JSON_VALUE_NONE`.
 * @param expected The text in UTF-8.
 * @return `TRUE` if the value is a string, and its characters are the bytes of the text.
 */
SHMO_API bool32 json_string_match(json_document document, u32 value, string expected);

/**
 * Gives the size of the destination that `json_string_decode` needs.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document.
 * @return The number of bytes, or `JSON_SIZE_INVALID` on failure.
 */
SHMO_API usize json_string_decode_size(json_document document, u32 value);

/**
 * Writes the characters of a string value in UTF-8. The function replaces each escape sequence
 * with its character. A surrogate that has no partner gives the character U+FFFD.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is not a string, or that the data
 * of the destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the text of the value.
 *
 * @param destination The block that receives the characters.
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document.
 * @return The characters in the destination, or a `string` that has `NULL` data on failure.
 */
SHMO_API string json_string_decode(span destination, json_document document, u32 value);

/**
 * Writes the characters of a string value in UTF-8 into memory from an arena, as `json_string_decode` does.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`, or that the value is not a string.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes for the characters.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the text of the value is in the free bytes of the arena.
 *
 * @param memory The arena that gives the memory for the characters.
 * @param document A document that `json_parse` or `json_parse_in_arena` gave.
 * @param value The index of a value of the document.
 * @return The characters, or a `string` that has `NULL` data on failure.
 */
SHMO_API string json_string_decode_in_arena(arena* memory, json_document document, u32 value);

/**
 * Gives the value of a number as an `i64`.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is not a number, or that the
 * result pointer is `NULL`.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is not an integer, or that it
 * is smaller than `I64_MIN` or larger than `I64_MAX`.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document.
 * @param result The object that receives the integer. The function changes it only on success.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 json_number_to_i64(json_document document, u32 value, i64* result);

/**
 * Gives the value of a number as a `u64`.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is not a number, or that the
 * result pointer is `NULL`.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is not an integer, or that it
 * is negative or larger than `U64_MAX`.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document.
 * @param result The object that receives the integer. The function changes it only on success.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 json_number_to_u64(json_document document, u32 value, u64* result);

/**
 * Gives the value of a number as an `f64`.
 *
 * The result is the `f64` that is nearest to the number. An integer above 2^53 can thus get a
 * different value.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the value is not a number, or that the
 * result pointer is `NULL`.
 * The code `ERROR_CODE_NUMBER_OUT_OF_RANGE` shows that the number is too large for an `f64`.
 *
 * @param document A document that `json_parse` gave.
 * @param value The index of a value of the document.
 * @param result The object that receives the number. The function changes it only on success.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
SHMO_API bool32 json_number_to_f64(json_document document, u32 value, f64* result);

/**
 * A writer that makes a JSON text in an arena. The writer adds the bytes of the text at the end
 * of the arena, one part after the other. Thus the text is one block. Do not take memory from the
 * arena between `json_writer_start` and `json_writer_end`.
 *
 * The first failure stops the writer. It sets the error code, and it gives back the memory of the
 * text. The writer then ignores each subsequent write. `json_writer_end` gives the failure again.
 */
typedef struct json_writer {
    /** The arena that receives the text. */
    arena* arena;
    /** The first byte of the text, or `NULL` before the first byte. */
    u8* data;
    /** The number of bytes of the text. */
    usize size;
    /** The mark of the arena at the start of the writer. */
    usize mark;
    /** The number of open arrays and objects. */
    u32 depth;
    /** The first failure, or `ERROR_CODE_NONE`. */
    error_code failure;
    /** At depth zero: the root value is complete. In an object: a name waits for its value. */
    bool32 pending;
    /** One bit for each level: the level has a child. Thus the next child needs a comma. */
    u8 children[(JSON_NESTING_MAX / 8) + 1];
    /** One bit for each level: the level is an object. */
    u8 objects[(JSON_NESTING_MAX / 8) + 1];
} json_writer;

/**
 * Starts a writer. The writer takes no memory before its first write.
 *
 * If the arena is `NULL`, the writer fails with `ERROR_CODE_ARGUMENT_INVALID`.
 *
 * @param arena The arena that receives the text.
 * @return The writer.
 */
SHMO_API json_writer json_writer_start(arena* memory);

/**
 * Starts an object. The members follow, each a name and a value. `json_write_object_end` ends it.
 *
 * The writer fails with `ERROR_CODE_ARGUMENT_INVALID` if the position does not permit a value.
 * An object that waits for a name and a complete root value are examples. A level deeper than
 * `JSON_NESTING_MAX` also gives this code. The code `ERROR_CODE_ARENA_FULL` shows that the arena
 * has too few free bytes.
 *
 * @param writer The writer.
 */
SHMO_API void json_write_object_start(json_writer* writer);

/**
 * Ends the object that the last `json_write_object_start` started.
 *
 * The writer fails with `ERROR_CODE_ARGUMENT_INVALID` if the innermost open level is not an
 * object, or if a name waits for its value. The code `ERROR_CODE_ARENA_FULL` shows that the arena
 * has too few free bytes.
 *
 * @param writer The writer.
 */
SHMO_API void json_write_object_end(json_writer* writer);

/**
 * Starts an array. The items follow. `json_write_array_end` ends it.
 *
 * The failures are the failures of `json_write_object_start`.
 *
 * @param writer The writer.
 */
SHMO_API void json_write_array_start(json_writer* writer);

/**
 * Ends the array that the last `json_write_array_start` started.
 *
 * The writer fails with `ERROR_CODE_ARGUMENT_INVALID` if the innermost open level is not an
 * array. The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param writer The writer.
 */
SHMO_API void json_write_array_end(json_writer* writer);

/**
 * Writes the name of a member of an object. The value of the member must come next.
 *
 * The writer fails with `ERROR_CODE_ARGUMENT_INVALID` if the innermost open level is not an
 * object. A name that waits for its value and a name with bytes and `NULL` data also give this
 * code. The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param writer The writer.
 * @param name The name in UTF-8. Bytes that are not correct UTF-8 give the character U+FFFD.
 */
SHMO_API void json_write_name(json_writer* writer, string name);

/**
 * Writes a string value. The writer writes an escape sequence for each quotation mark, each
 * backslash, and each control character U+0000 to U+001F.
 *
 * The failures are the failures of `json_write_object_start`. A text that has bytes and `NULL`
 * data also gives `ERROR_CODE_ARGUMENT_INVALID`.
 *
 * @param writer The writer.
 * @param text The text in UTF-8. Bytes that are not correct UTF-8 give the character U+FFFD.
 */
SHMO_API void json_write_string(json_writer* writer, string text);

/**
 * Writes a number value from an `i64`.
 *
 * The failures are the failures of `json_write_object_start`.
 *
 * @param writer The writer.
 * @param value The integer.
 */
SHMO_API void json_write_i64(json_writer* writer, i64 value);

/**
 * Writes a number value from a `u64`.
 *
 * The failures are the failures of `json_write_object_start`.
 *
 * @param writer The writer.
 * @param value The integer.
 */
SHMO_API void json_write_u64(json_writer* writer, u64 value);

/**
 * Writes a number value from an `f64`.
 *
 * The text is the shortest decimal text that gives the number again. It has a fraction or an
 * exponent.
 *
 * JSON has no text for an infinity or a NaN. For such a number, the writer fails with
 * `ERROR_CODE_NUMBER_OUT_OF_RANGE`. The other failures are the failures of
 * `json_write_object_start`.
 *
 * @param writer The writer.
 * @param value The number.
 */
SHMO_API void json_write_f64(json_writer* writer, f64 value);

/**
 * Writes the value `true` or `false`.
 *
 * The failures are the failures of `json_write_object_start`.
 *
 * @param writer The writer.
 * @param value The truth value. Each value other than zero writes `true`.
 */
SHMO_API void json_write_bool(json_writer* writer, bool32 value);

/**
 * Writes the value `null`.
 *
 * The failures are the failures of `json_write_object_start`.
 *
 * @param writer The writer.
 */
SHMO_API void json_write_null(json_writer* writer);

/**
 * Writes a value that is already JSON text, with no change. The value of a document that
 * `json_get_text` gives is an example.
 *
 * The failures are the failures of `json_write_object_start`. A text that is not exactly one
 * correct JSON value also gives `ERROR_CODE_ARGUMENT_INVALID`. White space before and after the
 * value is correct. The levels of the value come after the open levels of the writer: a value
 * that goes deeper than `JSON_NESTING_MAX` gives `ERROR_CODE_ARGUMENT_INVALID`.
 *
 * @param writer The writer.
 * @param value The JSON text of one value.
 */
SHMO_API void json_write_raw(json_writer* writer, string value);

/**
 * Ends a writer, and gives its text.
 *
 * The function fails with the first failure of the writer. It also fails with
 * `ERROR_CODE_ARGUMENT_INVALID` if the writer is `NULL`, if an array or an object is open, or if
 * the text has no value. On failure, the arena has the mark of the start of the writer.
 *
 * @param writer The writer.
 * @return The text in the arena, or a `string` that has `NULL` data on failure.
 */
SHMO_API string json_writer_end(json_writer* writer);

#endif
