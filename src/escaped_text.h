#ifndef SHMO_ESCAPED_TEXT_H
#define SHMO_ESCAPED_TEXT_H

/**
 * @file
 * The characters of a string that a document writes with escape sequences.
 *
 * Only the source files of the library include this header. A format, such as JSON, gives the function that reads its
 * next character. The other functions of this header do the same work for each format. They are inline: thus the
 * compiler can put the function of the format into them.
 */

#include "digit.h"
#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"
#include "string_check.h"

/** The largest number of bytes that an `escaped_text_next` function writes. */
#define ESCAPED_TEXT_CHARACTER_SIZE_MAX 4

/**
 * A function that reads the next character of a text.
 *
 * A byte that is not part of an escape sequence is one character: the bytes of a character in UTF-8 come one by one.
 * An escape sequence never has fewer bytes than its characters. The text is correct: a parse examined it.
 *
 * @param bytes The bytes of the text.
 * @param size The number of bytes. It is larger than the position.
 * @param position The position of the character. Receives the position after it.
 * @param character Receives the bytes of the character in UTF-8.
 * @return The number of bytes of the character. Zero for an escape sequence that gives no character.
 */
typedef usize escaped_text_next(const u8* bytes, usize size, usize* position, u8* character);

/** A text and the function that reads its characters. */
typedef struct escaped_text {
    /** The bytes between the quotation marks. The data is `NULL` if there is no text. */
    string content;
    /** The function that reads a character. */
    escaped_text_next* next;
} escaped_text;

/** Reads the next character of a text that has no escape sequences. */
static inline usize escaped_text_next_plain(const u8* bytes, usize size, usize* position, u8* character) {
    (void)size;
    character[0] = bytes[*position];
    *position += 1;
    return 1;
}

/** Gives the character of an escape sequence of one letter that each format has, or zero for another letter. */
static inline u8 escaped_text_get_letter(u8 letter) {
    switch (letter) {
        case 'b':
            return '\b';
        case 'f':
            return '\f';
        case 'n':
            return '\n';
        case 'r':
            return '\r';
        case 't':
            return '\t';
        case '"':
        case '\\':
            return letter;
        default:
            return 0;
    }
}

/** Gives the number of hexadecimal digits at a position, up to `limit`. */
static inline usize escaped_text_count_digits(const u8* bytes, usize size, usize position, usize limit) {
    usize count = 0;

    while ((count < limit) && ((position + count) < size) && (digit_get_value(bytes[position + count]) < 16u)) {
        count += 1;
    }
    return count;
}

/** Gives the value of `count` hexadecimal digits. */
static inline u32 escaped_text_get_code_point(const u8* digits, usize count) {
    u32 value = 0;

    for (usize index = 0; index < count; index += 1) {
        value = (value << 4) | digit_get_value(digits[index]);
    }
    return value;
}

/** Writes the characters of a text if `output` is not `NULL`. Gives the number of bytes. */
static inline usize escaped_text_write(escaped_text text, u8* output) {
    const u8* bytes = (const u8*)text.content.data;
    usize position = 0;
    usize total = 0;

    while (position < text.content.size) {
        u8 character[ESCAPED_TEXT_CHARACTER_SIZE_MAX];
        usize size = text.next(bytes, text.content.size, &position, character);

        if (output != NULL) {
            memory_copy(output + total, character, size);
        }
        total += size;
    }
    return total;
}

/** Compares the characters of two texts. */
static inline bool32 escaped_text_match(escaped_text left, escaped_text right) {
    u8 left_bytes[ESCAPED_TEXT_CHARACTER_SIZE_MAX];
    u8 right_bytes[ESCAPED_TEXT_CHARACTER_SIZE_MAX];
    usize left_position = 0;
    usize right_position = 0;
    usize left_size = 0;
    usize right_size = 0;
    usize left_used = 0;
    usize right_used = 0;

    for (;;) {
        while ((left_used == left_size) && (left_position < left.content.size)) {
            left_size = left.next((const u8*)left.content.data, left.content.size, &left_position, left_bytes);
            left_used = 0;
        }
        while ((right_used == right_size) && (right_position < right.content.size)) {
            right_size = right.next((const u8*)right.content.data, right.content.size, &right_position, right_bytes);
            right_used = 0;
        }
        if ((left_used == left_size) || (right_used == right_size)) {
            return (left_used == left_size) && (right_used == right_size);
        }
        if (left_bytes[left_used] != right_bytes[right_used]) {
            return FALSE;
        }
        left_used += 1;
        right_used += 1;
    }
}

/** Gives the number of bytes of the characters of a text, or `STRING_SIZE_INVALID` if there is no text. */
static inline usize escaped_text_decode_size(escaped_text text) {
    if (text.content.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return STRING_SIZE_INVALID;
    }
    return escaped_text_write(text, NULL);
}

/** Writes the characters of a text into a destination. Gives a `string` that has `NULL` data on failure. */
static inline string escaped_text_decode(span destination, escaped_text text) {
    usize size = escaped_text_decode_size(text);

    if ((size == STRING_SIZE_INVALID) || !string_result_check(destination, size, 1, text.content)) {
        return string_make(NULL, 0);
    }
    escaped_text_write(text, (u8*)destination.data);
    return string_make((const char*)destination.data, size);
}

/** Writes the characters of a text into memory from an arena. Gives a `string` that has `NULL` data on failure. */
static inline string escaped_text_decode_in_arena(arena* memory, escaped_text text) {
    error_code code = error_code_get();
    usize size = text.content.size;
    usize mark;
    u8* output;

    if ((memory == NULL) || (text.content.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (!string_arena_check(memory, text.content)) {
        return string_make(NULL, 0);
    }
    mark = arena_get_mark(memory);
    /* The bytes of the text are sufficient for its characters, and the arena gets back the bytes that stay. The
     * function counts the characters only for an arena with fewer free bytes. */
    output = (u8*)arena_allocate_uninitialized(memory, size, 1);
    if (output == NULL) {
        output = (u8*)arena_allocate_uninitialized(memory, escaped_text_write(text, NULL), 1);
        if (output == NULL) {
            return string_make(NULL, 0);
        }
        error_code_set(code);
    }
    size = escaped_text_write(text, output);
    arena_reset(memory, mark + size);
    return string_make((const char*)output, size);
}

#endif
