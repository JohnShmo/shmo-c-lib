/**
 * @file
 * The string functions.
 *
 * A function that writes into a destination examines all its arguments before it writes.
 * Thus, a function that fails does not change the destination.
 */

#include "shmo/string_utilities.h"

#include "shmo/error_code.h"
#include "shmo/float_text.h"

STATIC_ASSERT(STRING_FLOAT_SIZE_MAX == FLOAT_TEXT_SIZE_MAX, float_texts_have_one_largest_size);

/* ---------------------------------------------------------------------------------------------
 * Common operations
 * ------------------------------------------------------------------------------------------ */

static string string_fail(error_code code) {
    error_code_set(code);
    return string_make(NULL, 0);
}

static bool32 string_is_valid(string text) { return (text.data != NULL) || (text.size == 0); }

/* C does not define the sum of a null pointer and zero, and an empty string can have null data. */
static const char* string_position(const char* data, usize offset) { return (offset == 0) ? data : (data + offset); }

static bool32 string_byte_is_space(char byte) { return (byte == ' ') || ((byte >= '\t') && (byte <= '\r')); }

/* Adds to a size. Gives FALSE if the sum is not smaller than STRING_SIZE_INVALID. */
static bool32 string_add_size(usize* total, usize size) {
    if (size >= (STRING_SIZE_INVALID - *total)) {
        return FALSE;
    }
    *total += size;
    return TRUE;
}

static bool32 string_destination_check(span destination, usize size) {
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return FALSE;
    }
    return TRUE;
}

static void string_bytes_move(char* destination, const char* source, usize size) {
    if (size > 0) {
        memory_move(destination, source, size);
    }
}

/* Makes sure that a string is not in the free bytes of an arena. A result can change such a string before its read. */
static bool32 string_arena_check(const arena* memory, string text) {
    span rest = arena_get_free(memory);

    if (!string_is_valid(text)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (memory_overlap(text.data, text.size, rest.data, rest.size)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return FALSE;
    }
    return TRUE;
}

static char* string_arena_take(arena* memory, usize size) {
    return (char*)arena_allocate_uninitialized(memory, size, 1);
}

/* Takes the bytes for a result that comes from one string. Gives a `span` that has `NULL` data on failure. */
static span string_arena_take_result(arena* memory, string text, usize size) {
    char* output = string_arena_check(memory, text) ? string_arena_take(memory, size) : NULL;

    return memory_make_span(output, (output != NULL) ? size : 0);
}

/* ---------------------------------------------------------------------------------------------
 * Strings that use the bytes of their inputs
 * ------------------------------------------------------------------------------------------ */

string string_from_terminated(const char* text) {
    usize size = 0;

    if (text == NULL) {
        return string_make(NULL, 0);
    }
    while (text[size] != '\0') {
        size += 1;
    }
    return string_make(text, size);
}

bool32 string_match(string left, string right) {
    ASSERT(string_is_valid(left) && string_is_valid(right));
    if (left.size != right.size) {
        return FALSE;
    }
    return (left.size == 0) || memory_match(left.data, right.data, left.size);
}

i32 string_compare(string left, string right) {
    usize common = MIN(left.size, right.size);
    i32 order = 0;

    ASSERT(string_is_valid(left) && string_is_valid(right));
    if (common > 0) {
        order = memory_compare(left.data, right.data, common);
    }
    if (order != 0) {
        return order;
    }
    if (left.size == right.size) {
        return 0;
    }
    return (left.size < right.size) ? -1 : 1;
}

bool32 string_starts_with(string text, string prefix) {
    ASSERT(string_is_valid(text) && string_is_valid(prefix));
    if (prefix.size > text.size) {
        return FALSE;
    }
    return (prefix.size == 0) || memory_match(text.data, prefix.data, prefix.size);
}

bool32 string_ends_with(string text, string suffix) {
    ASSERT(string_is_valid(text) && string_is_valid(suffix));
    if (suffix.size > text.size) {
        return FALSE;
    }
    return (suffix.size == 0) || memory_match(text.data + (text.size - suffix.size), suffix.data, suffix.size);
}

/* A pattern of this size or smaller gets a comparison at each position: a position costs this size at most. */
#define STRING_SEARCH_PLAIN_SIZE 4

/* Gives a byte of a text for a search: a position from its start, or from its end for a search that goes back. */
static inline u8 string_search_byte(string text, usize position, bool32 back) {
    return (u8)(back ? text.data[text.size - 1u - position] : text.data[position]);
}

/*
 * Gives the start of the largest suffix of a pattern, and the period of that suffix. The order of the bytes is
 * their usual order, or the opposite order.
 */
static usize string_find_search_suffix(string pattern, bool32 back, bool32 opposite, usize* period) {
    usize suffix = 0;
    usize position = 0;
    usize size = 1;
    usize step = 1;

    while ((position + size) < pattern.size) {
        u8 next = string_search_byte(pattern, position + size, back);
        u8 base = string_search_byte(pattern, suffix + size - 1u, back);

        if (opposite ? (next > base) : (next < base)) {
            position += size;
            size = 1;
            step = position + 1u - suffix;
        } else if (next == base) {
            if (size != step) {
                size += 1;
            } else {
                position += step;
                size = 1;
            }
        } else {
            suffix = position + 1u;
            position = suffix;
            size = 1;
            step = 1;
        }
    }
    *period = step;
    return suffix;
}

/*
 * Finds the first occurrence of a pattern in a text that is not smaller than the pattern. This is the Two-Way
 * algorithm of Crochemore and Perrin. The pattern has two parts, at a position where each local period is a period
 * of the pattern. At each position of the text, the search compares the right part to the right, then the left
 * part to the left. A byte that is different moves the search past each position that cannot hold an occurrence.
 * Thus the work does not grow faster than the sum of the two sizes, and the search needs no memory.
 *
 * With `back`, the search reads the text and the pattern from their ends, and finds the last occurrence.
 * Gives the number of bytes of the text before the occurrence in the direction of the search, or
 * `STRING_INDEX_NONE`.
 */
static usize string_search(string text, string pattern, bool32 back) {
    usize last = text.size - pattern.size;
    usize position = 0;
    usize period;
    usize other_period;
    usize left = string_find_search_suffix(pattern, back, FALSE, &period);
    usize other = string_find_search_suffix(pattern, back, TRUE, &other_period);
    bool32 periodic = TRUE;
    usize index;

    /* The later start of the two suffixes is the position between the parts. */
    if (other >= left) {
        left = other;
        period = other_period;
    }
    for (index = 0; (index < left) && periodic; index += 1) {
        periodic = string_search_byte(pattern, index, back) == string_search_byte(pattern, index + period, back);
    }
    if (periodic) {
        /* The pattern has the period of its right part. After an occurrence of the right part, the search knows the
         * first bytes of the pattern at the next position. */
        usize known = 0;

        while (position <= last) {
            index = MAX(left, known);
            while ((index < pattern.size) &&
                   (string_search_byte(pattern, index, back) == string_search_byte(text, position + index, back))) {
                index += 1;
            }
            if (index < pattern.size) {
                position += (index - left) + 1u;
                known = 0;
                continue;
            }
            index = left;
            while ((index > known) && (string_search_byte(pattern, index - 1u, back) ==
                                       string_search_byte(text, position + index - 1u, back))) {
                index -= 1;
            }
            if (index <= known) {
                return position;
            }
            position += period;
            known = pattern.size - period;
        }
        return STRING_INDEX_NONE;
    }
    /* The two parts have no period together: a right part that occurs moves the search by more than the larger part. */
    period = MAX(left, pattern.size - left) + 1u;
    while (position <= last) {
        index = left;
        while ((index < pattern.size) &&
               (string_search_byte(pattern, index, back) == string_search_byte(text, position + index, back))) {
            index += 1;
        }
        if (index < pattern.size) {
            position += (index - left) + 1u;
            continue;
        }
        index = left;
        while ((index > 0) && (string_search_byte(pattern, index - 1u, back) ==
                               string_search_byte(text, position + index - 1u, back))) {
            index -= 1;
        }
        if (index == 0) {
            return position;
        }
        position += period;
    }
    return STRING_INDEX_NONE;
}

usize string_find(string text, string pattern) {
    ASSERT(string_is_valid(text) && string_is_valid(pattern));
    if (pattern.size > text.size) {
        return STRING_INDEX_NONE;
    }
    if (pattern.size == 0) {
        return 0;
    }
    if (pattern.size > STRING_SEARCH_PLAIN_SIZE) {
        return string_search(text, pattern, FALSE);
    }
    for (usize index = 0; index <= (text.size - pattern.size); index += 1) {
        if ((text.data[index] == pattern.data[0]) && memory_match(text.data + index, pattern.data, pattern.size)) {
            return index;
        }
    }
    return STRING_INDEX_NONE;
}

usize string_find_last(string text, string pattern) {
    ASSERT(string_is_valid(text) && string_is_valid(pattern));
    if (pattern.size > text.size) {
        return STRING_INDEX_NONE;
    }
    if (pattern.size == 0) {
        return text.size;
    }
    if (pattern.size > STRING_SEARCH_PLAIN_SIZE) {
        usize found = string_search(text, pattern, TRUE);

        return (found == STRING_INDEX_NONE) ? STRING_INDEX_NONE : (text.size - pattern.size - found);
    }
    for (usize index = text.size - pattern.size + 1; index > 0; index -= 1) {
        if ((text.data[index - 1] == pattern.data[0]) &&
            memory_match(text.data + (index - 1), pattern.data, pattern.size)) {
            return index - 1;
        }
    }
    return STRING_INDEX_NONE;
}

string string_slice(string text, usize start, usize end) {
    ASSERT(string_is_valid(text));
    if ((start > end) || (end > text.size)) {
        return string_fail(ERROR_CODE_RANGE_INVALID);
    }
    return string_make(string_position(text.data, start), end - start);
}

string string_trim(string text) { return string_trim_start(string_trim_end(text)); }

string string_trim_start(string text) {
    usize start = 0;

    ASSERT(string_is_valid(text));
    while ((start < text.size) && string_byte_is_space(text.data[start])) {
        start += 1;
    }
    return string_make(string_position(text.data, start), text.size - start);
}

string string_trim_end(string text) {
    usize end = text.size;

    ASSERT(string_is_valid(text));
    while ((end > 0) && string_byte_is_space(text.data[end - 1])) {
        end -= 1;
    }
    return string_make(text.data, end);
}

bool32 string_cut(string text, string separator, string* before, string* after) {
    usize index = STRING_INDEX_NONE;
    usize rest;

    ASSERT((before != NULL) && (after != NULL));
    if (separator.size > 0) {
        index = string_find(text, separator);
    }
    if (index == STRING_INDEX_NONE) {
        *before = text;
        *after = string_make(string_position(text.data, text.size), 0);
        return FALSE;
    }
    rest = index + separator.size;
    *before = string_make(text.data, index);
    *after = string_make(text.data + rest, text.size - rest);
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Steps through a text
 * ------------------------------------------------------------------------------------------ */

string_parts string_parts_start(string text, string separator) {
    string_parts self;

    self.rest = text;
    self.separator = separator;
    self.finished = FALSE;
    return self;
}

bool32 string_parts_next(string_parts* self, string* part) {
    ASSERT((self != NULL) && (part != NULL));
    if (self->finished) {
        return FALSE;
    }
    self->finished = !string_cut(self->rest, self->separator, part, &self->rest);
    return TRUE;
}

string_lines string_lines_start(string text) {
    string_lines self;

    self.rest = text;
    return self;
}

bool32 string_lines_next(string_lines* self, string* line) {
    string found;

    ASSERT((self != NULL) && (line != NULL));
    if (self->rest.size == 0) {
        return FALSE;
    }
    if (string_cut(self->rest, STRING_LITERAL("\n"), &found, &self->rest) && (found.size > 0) &&
        (found.data[found.size - 1] == '\r')) {
        found.size -= 1;
    }
    *line = found;
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Copy and case
 * ------------------------------------------------------------------------------------------ */

usize string_copy_size(string text) { return text.size; }

string string_copy(span destination, string text) {
    char* output = (char*)destination.data;

    if (!string_is_valid(text)) {
        return string_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_destination_check(destination, text.size)) {
        return string_make(NULL, 0);
    }
    string_bytes_move(output, text.data, text.size);
    return string_make(output, text.size);
}

string string_copy_in_arena(arena* memory, string text) {
    span part = string_arena_take_result(memory, text, text.size);

    return (part.data != NULL) ? string_copy(part, text) : string_make(NULL, 0);
}

static char string_byte_shift(char byte, char first, char last, i32 change) {
    return ((byte >= first) && (byte <= last)) ? (char)(byte + change) : byte;
}

/* Adds `change` to each byte that is in the range from `first` to `last`. */
static string string_change_case(span destination, string text, char first, char last, i32 change) {
    char* output = (char*)destination.data;

    if (!string_is_valid(text)) {
        return string_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_destination_check(destination, text.size)) {
        return string_make(NULL, 0);
    }
    /* The direction keeps each byte of an input that overlaps the destination until its read. */
    if ((uptr)output <= (uptr)text.data) {
        for (usize index = 0; index < text.size; index += 1) {
            output[index] = string_byte_shift(text.data[index], first, last, change);
        }
    } else {
        for (usize index = text.size; index > 0; index -= 1) {
            output[index - 1] = string_byte_shift(text.data[index - 1], first, last, change);
        }
    }
    return string_make(output, text.size);
}

usize string_to_upper_size(string text) { return text.size; }

string string_to_upper(span destination, string text) {
    return string_change_case(destination, text, 'a', 'z', 'A' - 'a');
}

string string_to_upper_in_arena(arena* memory, string text) {
    span part = string_arena_take_result(memory, text, text.size);

    return (part.data != NULL) ? string_to_upper(part, text) : string_make(NULL, 0);
}

usize string_to_lower_size(string text) { return text.size; }

string string_to_lower(span destination, string text) {
    return string_change_case(destination, text, 'A', 'Z', 'a' - 'A');
}

string string_to_lower_in_arena(arena* memory, string text) {
    span part = string_arena_take_result(memory, text, text.size);

    return (part.data != NULL) ? string_to_lower(part, text) : string_make(NULL, 0);
}

usize string_to_terminated_size(string text) {
    usize total = 1;

    if (!string_add_size(&total, text.size)) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return STRING_SIZE_INVALID;
    }
    return total;
}

char* string_to_terminated(span destination, string text) {
    char* output = (char*)destination.data;
    usize total;

    if (!string_is_valid(text)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return NULL;
    }
    total = string_to_terminated_size(text);
    if ((total == STRING_SIZE_INVALID) || !string_destination_check(destination, total)) {
        return NULL;
    }
    string_bytes_move(output, text.data, text.size);
    output[text.size] = '\0';
    return output;
}

char* string_to_terminated_in_arena(arena* memory, string text) {
    usize total = string_to_terminated_size(text);
    span part;

    if (total == STRING_SIZE_INVALID) {
        return NULL;
    }
    part = string_arena_take_result(memory, text, total);
    return (part.data != NULL) ? string_to_terminated(part, text) : NULL;
}

/* ---------------------------------------------------------------------------------------------
 * Join
 *
 * The result is a sequence of pieces. Each piece is one input string or the separator.
 * To write a piece changes the bytes at its position in the destination. A piece that is
 * not yet in the result must not have bytes there.
 *
 * The function can write the pieces from the first to the last. A piece is then safe if it
 * has no bytes in the result before its position. The function can also write the pieces from
 * the last to the first. A piece is then safe if it has no bytes in the result after its end.
 * ------------------------------------------------------------------------------------------ */

usize string_join_size(const string* parts, usize count, string separator) {
    usize total = 0;

    if (((parts == NULL) && (count > 0)) || !string_is_valid(separator)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return STRING_SIZE_INVALID;
    }
    for (usize index = 0; index < count; index += 1) {
        if (!string_is_valid(parts[index])) {
            error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            return STRING_SIZE_INVALID;
        }
        if (!string_add_size(&total, parts[index].size) || ((index > 0) && !string_add_size(&total, separator.size))) {
            error_code_set(ERROR_CODE_SIZE_OVERFLOW);
            return STRING_SIZE_INVALID;
        }
    }
    return total;
}

static void string_piece_examine(const char* output, usize total, usize offset, string piece, bool32* forward,
                                 bool32* backward) {
    usize end = offset + piece.size;

    if (memory_overlap(piece.data, piece.size, output, offset)) {
        *forward = FALSE;
    }
    if (memory_overlap(piece.data, piece.size, output + end, total - end)) {
        *backward = FALSE;
    }
}

/* Writes the pieces from the first to the last. */
static void string_pieces_write(char* output, const string* parts, usize count, string separator) {
    usize offset = 0;

    for (usize index = 0; index < count; index += 1) {
        if (index > 0) {
            string_bytes_move(output + offset, separator.data, separator.size);
            offset += separator.size;
        }
        string_bytes_move(output + offset, parts[index].data, parts[index].size);
        offset += parts[index].size;
    }
}

string string_join(span destination, const string* parts, usize count, string separator) {
    char* output = (char*)destination.data;
    usize total = string_join_size(parts, count, separator);
    bool32 forward = TRUE;
    bool32 backward = TRUE;
    usize offset = 0;

    if ((total == STRING_SIZE_INVALID) || !string_destination_check(destination, total)) {
        return string_make(NULL, 0);
    }
    if (memory_overlap(parts, count * sizeof(string), output, total)) {
        return string_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    for (usize index = 0; index < count; index += 1) {
        if (index > 0) {
            string_piece_examine(output, total, offset, separator, &forward, &backward);
            offset += separator.size;
        }
        string_piece_examine(output, total, offset, parts[index], &forward, &backward);
        offset += parts[index].size;
    }

    if (forward) {
        string_pieces_write(output, parts, count, separator);
    } else if (backward) {
        offset = total;
        for (usize index = count; index > 0; index -= 1) {
            offset -= parts[index - 1].size;
            string_bytes_move(output + offset, parts[index - 1].data, parts[index - 1].size);
            if (index > 1) {
                offset -= separator.size;
                string_bytes_move(output + offset, separator.data, separator.size);
            }
        }
    } else {
        return string_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    return string_make(output, total);
}

string string_join_in_arena(arena* memory, const string* parts, usize count, string separator) {
    usize total = string_join_size(parts, count, separator);
    span rest = arena_get_free(memory);
    char* output;

    if (total == STRING_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    if (memory_overlap(parts, count * sizeof(string), rest.data, rest.size)) {
        return string_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    if (!string_arena_check(memory, separator)) {
        return string_make(NULL, 0);
    }
    for (usize index = 0; index < count; index += 1) {
        if (!string_arena_check(memory, parts[index])) {
            return string_make(NULL, 0);
        }
    }
    output = string_arena_take(memory, total);
    if (output == NULL) {
        return string_make(NULL, 0);
    }
    string_pieces_write(output, parts, count, separator);
    return string_make(output, total);
}

usize string_concatenate_size(string left, string right) {
    string parts[2];

    parts[0] = left;
    parts[1] = right;
    return string_join_size(parts, ARRAY_COUNT(parts), string_make(NULL, 0));
}

string string_concatenate(span destination, string left, string right) {
    string parts[2];

    parts[0] = left;
    parts[1] = right;
    return string_join(destination, parts, ARRAY_COUNT(parts), string_make(NULL, 0));
}

string string_concatenate_in_arena(arena* memory, string left, string right) {
    string parts[2];

    parts[0] = left;
    parts[1] = right;
    return string_join_in_arena(memory, parts, ARRAY_COUNT(parts), string_make(NULL, 0));
}

/* ---------------------------------------------------------------------------------------------
 * Repeat
 * ------------------------------------------------------------------------------------------ */

usize string_repeat_size(string text, usize count) {
    if ((count > 0) && (text.size > ((STRING_SIZE_INVALID - 1) / count))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return STRING_SIZE_INVALID;
    }
    return text.size * count;
}

string string_repeat(span destination, string text, usize count) {
    char* output = (char*)destination.data;
    usize total;
    usize filled;

    if (!string_is_valid(text)) {
        return string_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    total = string_repeat_size(text, count);
    if ((total == STRING_SIZE_INVALID) || !string_destination_check(destination, total)) {
        return string_make(NULL, 0);
    }
    if (total == 0) {
        return string_make(output, 0);
    }
    /* After the first copy, the function reads only the bytes of the result. */
    string_bytes_move(output, text.data, text.size);
    filled = text.size;
    while (filled < total) {
        usize size = MIN(filled, total - filled);

        memory_copy(output + filled, output, size);
        filled += size;
    }
    return string_make(output, total);
}

string string_repeat_in_arena(arena* memory, string text, usize count) {
    usize total = string_repeat_size(text, count);
    span part;

    if (total == STRING_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    part = string_arena_take_result(memory, text, total);
    return (part.data != NULL) ? string_repeat(part, text, count) : string_make(NULL, 0);
}

/* ---------------------------------------------------------------------------------------------
 * Replace
 *
 * The function reads the string and writes the result from the first byte to the last. This
 * is safe if the position that it reads is never before the position that it writes.
 *
 * A string that does not overlap the result is always safe. For a string that overlaps the
 * result, the sizes of the pattern and of the replacement give the safe position:
 *
 * - If the replacement is larger, the string must end where the result ends.
 * - If not, the string must not start before the result.
 *
 * The function moves a string that is not in a safe position before it reads the string.
 * ------------------------------------------------------------------------------------------ */

/* Gives the size of the result and the number of occurrences, or STRING_SIZE_INVALID. */
static usize string_replace_measure(string text, string pattern, string replacement, usize* count) {
    usize occurrences = 0;
    usize position = 0;
    usize total;

    if (!string_is_valid(text) || !string_is_valid(replacement) || (pattern.data == NULL) || (pattern.size == 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return STRING_SIZE_INVALID;
    }
    for (;;) {
        string rest = string_make(string_position(text.data, position), text.size - position);
        usize index = string_find(rest, pattern);

        if (index == STRING_INDEX_NONE) {
            break;
        }
        occurrences += 1;
        position += index + pattern.size;
    }
    total = text.size - (occurrences * pattern.size);
    if ((total == STRING_SIZE_INVALID) ||
        ((replacement.size > 0) && (occurrences > ((STRING_SIZE_INVALID - 1 - total) / replacement.size)))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return STRING_SIZE_INVALID;
    }
    *count = occurrences;
    return total + (occurrences * replacement.size);
}

usize string_replace_size(string text, string pattern, string replacement) {
    usize count = 0;

    return string_replace_measure(text, pattern, replacement, &count);
}

string string_replace(span destination, string text, string pattern, string replacement) {
    char* output = (char*)destination.data;
    char* moved = NULL;
    const char* source = text.data;
    usize count = 0;
    usize total = string_replace_measure(text, pattern, replacement, &count);
    usize touched = total;
    usize position = 0;
    usize written = 0;

    if ((total == STRING_SIZE_INVALID) || !string_destination_check(destination, total)) {
        return string_make(NULL, 0);
    }
    if (count > 0) {
        if (memory_overlap(text.data, text.size, output, total)) {
            if (replacement.size > pattern.size) {
                moved = output + (total - text.size);
            } else if ((uptr)text.data < (uptr)output) {
                if (destination.size < text.size) {
                    return string_fail(ERROR_CODE_SPAN_OVERLAP);
                }
                moved = output;
                touched = text.size;
            }
        }
        if (memory_overlap(pattern.data, pattern.size, output, touched) ||
            memory_overlap(replacement.data, replacement.size, output, touched)) {
            return string_fail(ERROR_CODE_SPAN_OVERLAP);
        }
        if (moved != NULL) {
            memory_move(moved, text.data, text.size);
            source = moved;
        }
    }

    while (position < text.size) {
        string rest = string_make(source + position, text.size - position);
        usize index = string_find(rest, pattern);
        usize kept = (index == STRING_INDEX_NONE) ? rest.size : index;

        string_bytes_move(output + written, rest.data, kept);
        written += kept;
        position += kept;
        if (index != STRING_INDEX_NONE) {
            if (replacement.size > 0) {
                memory_copy(output + written, replacement.data, replacement.size);
            }
            written += replacement.size;
            position += pattern.size;
        }
    }
    return string_make(output, total);
}

/* Adds bytes after the last part of an arena. The parts have the alignment 1, thus they are adjacent. */
static bool32 string_arena_append(arena* memory, const char* data, usize size) {
    char* output = string_arena_take(memory, size);

    if (output == NULL) {
        return FALSE;
    }
    if (size > 0) {
        memory_copy(output, data, size);
    }
    return TRUE;
}

/* The arena grows while the function finds the occurrences. Thus it looks for each occurrence one time only. */
string string_replace_in_arena(arena* memory, string text, string pattern, string replacement) {
    const char* output;
    usize mark;
    usize position = 0;

    if ((memory == NULL) || (pattern.data == NULL) || (pattern.size == 0)) {
        return string_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_arena_check(memory, text) || !string_arena_check(memory, pattern) ||
        !string_arena_check(memory, replacement)) {
        return string_make(NULL, 0);
    }
    mark = arena_get_mark(memory);
    output = string_arena_take(memory, 0);
    if (output == NULL) {
        return string_make(NULL, 0);
    }
    while (position < text.size) {
        string rest = string_make(text.data + position, text.size - position);
        usize index = string_find(rest, pattern);
        bool32 found = index != STRING_INDEX_NONE;
        usize kept = found ? index : rest.size;

        if (!string_arena_append(memory, rest.data, kept) ||
            (found && !string_arena_append(memory, replacement.data, replacement.size))) {
            arena_reset(memory, mark);
            return string_make(NULL, 0);
        }
        position += kept + (found ? pattern.size : 0u);
    }
    return string_make(output, arena_get_mark(memory) - mark);
}

/* ---------------------------------------------------------------------------------------------
 * Numbers as text
 * ------------------------------------------------------------------------------------------ */

/* Tells if a base is correct. A base that is not correct sets the error code. */
static bool32 string_base_check(u32 base) {
    if ((base < STRING_BASE_MIN) || (base > STRING_BASE_MAX)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    return TRUE;
}

/* Writes the digits of a number at the end of `digits`, which has `STRING_NUMBER_SIZE_MAX`
 * bytes. A negative number gets a minus sign. Gives the position of the first byte. */
static usize string_write_number(char* digits, u64 magnitude, bool32 negative, u32 base) {
    static const char DIGITS[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    usize start = STRING_NUMBER_SIZE_MAX;

    if (base == 10) {
        /* A division by a constant is a multiplication, thus the usual base has its own loop. */
        do {
            start -= 1;
            digits[start] = (char)('0' + (magnitude % 10u));
            magnitude /= 10u;
        } while (magnitude > 0);
    } else {
        do {
            start -= 1;
            digits[start] = DIGITS[magnitude % base];
            magnitude /= base;
        } while (magnitude > 0);
    }
    if (negative) {
        start -= 1;
        digits[start] = '-';
    }
    return start;
}

/* Gives the magnitude of a number: its value without the sign. */
static u64 string_i64_magnitude(i64 value) { return (value < 0) ? (0u - (u64)value) : (u64)value; }

static usize string_number_size(u64 magnitude, bool32 negative, u32 base) {
    char digits[STRING_NUMBER_SIZE_MAX];

    if (!string_base_check(base)) {
        return STRING_SIZE_INVALID;
    }
    return STRING_NUMBER_SIZE_MAX - string_write_number(digits, magnitude, negative, base);
}

static string string_number_copy(span destination, u64 magnitude, bool32 negative, u32 base) {
    char digits[STRING_NUMBER_SIZE_MAX];
    usize start;
    usize size;

    if (!string_base_check(base)) {
        return string_make(NULL, 0);
    }
    start = string_write_number(digits, magnitude, negative, base);
    size = STRING_NUMBER_SIZE_MAX - start;
    if (!string_destination_check(destination, size)) {
        return string_make(NULL, 0);
    }
    memory_copy(destination.data, digits + start, size);
    return string_make((const char*)destination.data, size);
}

static string string_number_in_arena(arena* memory, u64 magnitude, bool32 negative, u32 base) {
    char digits[STRING_NUMBER_SIZE_MAX];
    usize start;
    usize size;
    char* output;

    if (!string_base_check(base)) {
        return string_make(NULL, 0);
    }
    start = string_write_number(digits, magnitude, negative, base);
    size = STRING_NUMBER_SIZE_MAX - start;
    output = string_arena_take(memory, size);
    if (output == NULL) {
        return string_make(NULL, 0);
    }
    memory_copy(output, digits + start, size);
    return string_make(output, size);
}

usize string_from_u64_size(u64 value, u32 base) { return string_number_size(value, FALSE, base); }

string string_from_u64(span destination, u64 value, u32 base) {
    return string_number_copy(destination, value, FALSE, base);
}

string string_from_u64_in_arena(arena* memory, u64 value, u32 base) {
    return string_number_in_arena(memory, value, FALSE, base);
}

usize string_from_i64_size(i64 value, u32 base) {
    return string_number_size(string_i64_magnitude(value), value < 0, base);
}

string string_from_i64(span destination, i64 value, u32 base) {
    return string_number_copy(destination, string_i64_magnitude(value), value < 0, base);
}

string string_from_i64_in_arena(arena* memory, i64 value, u32 base) {
    return string_number_in_arena(memory, string_i64_magnitude(value), value < 0, base);
}

/* Gives the value of a digit, or a value that is not smaller than each base for another byte. */
static u32 string_digit_value(char byte) {
    if ((byte >= '0') && (byte <= '9')) {
        return (u32)(byte - '0');
    }
    if ((byte >= 'a') && (byte <= 'z')) {
        return (u32)(byte - 'a') + 10u;
    }
    if ((byte >= 'A') && (byte <= 'Z')) {
        return (u32)(byte - 'A') + 10u;
    }
    return STRING_BASE_MAX;
}

/* Reads the digits of a text from `start` to its end. Gives the error code of the text. A byte that is not a digit
 * decides before a value that is too large. */
static error_code string_read_digits(string text, usize start, u32 base, u64* value) {
    u64 limit = U64_MAX / base;
    u64 result = 0;
    bool32 too_large = FALSE;

    if (start >= text.size) {
        return ERROR_CODE_NUMBER_INVALID;
    }
    for (usize index = start; index < text.size; index += 1) {
        u32 digit = string_digit_value(text.data[index]);
        u64 next;

        if (digit >= base) {
            return ERROR_CODE_NUMBER_INVALID;
        }
        next = (result * base) + digit;
        too_large = too_large || (result > limit) || (next < digit);
        result = next;
    }
    *value = result;
    return too_large ? ERROR_CODE_NUMBER_OUT_OF_RANGE : ERROR_CODE_NONE;
}

static bool32 string_number_fail(error_code code) {
    error_code_set(code);
    return FALSE;
}

bool32 string_to_u64(string text, u32 base, u64* value) {
    u64 result = 0;
    error_code code;

    if ((value == NULL) || !string_is_valid(text)) {
        return string_number_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_base_check(base)) {
        return FALSE;
    }
    code = string_read_digits(text, 0, base, &result);
    if (code != ERROR_CODE_NONE) {
        return string_number_fail(code);
    }
    *value = result;
    return TRUE;
}

bool32 string_to_i64(string text, u32 base, i64* value) {
    bool32 negative = (text.data != NULL) && (text.size > 0) && (text.data[0] == '-');
    u64 limit = (u64)I64_MAX + (negative ? 1u : 0u);
    u64 magnitude = 0;
    error_code code;

    if ((value == NULL) || !string_is_valid(text)) {
        return string_number_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_base_check(base)) {
        return FALSE;
    }
    code = string_read_digits(text, negative ? 1 : 0, base, &magnitude);
    if (code != ERROR_CODE_NONE) {
        return string_number_fail(code);
    }
    if (magnitude > limit) {
        return string_number_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    if (!negative) {
        *value = (i64)magnitude;
    } else {
        /* The magnitude of I64_MIN is not a value of the type, thus the sum keeps each step in range. */
        *value = (magnitude == 0) ? 0 : (-(i64)(magnitude - 1u) - 1);
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Floating-point numbers as text
 * ------------------------------------------------------------------------------------------ */

/* Gives the bits of a value. */
static u64 string_f64_bits(f64 value) {
    u64 bits;

    memory_copy(&bits, &value, sizeof(bits));
    return bits;
}

usize string_from_f64_size(f64 value) { return float_text_encode_size(string_f64_bits(value), FLOAT_TEXT_FORMAT_F64); }

string string_from_f64(span destination, f64 value) {
    return float_text_encode(destination, string_f64_bits(value), FLOAT_TEXT_FORMAT_F64);
}

string string_from_f64_in_arena(arena* memory, f64 value) {
    return float_text_encode_in_arena(memory, string_f64_bits(value), FLOAT_TEXT_FORMAT_F64);
}

/* Gives the bits of a value. */
static u64 string_f32_bits(f32 value) {
    u32 bits;

    memory_copy(&bits, &value, sizeof(bits));
    return bits;
}

usize string_from_f32_size(f32 value) { return float_text_encode_size(string_f32_bits(value), FLOAT_TEXT_FORMAT_F32); }

string string_from_f32(span destination, f32 value) {
    return float_text_encode(destination, string_f32_bits(value), FLOAT_TEXT_FORMAT_F32);
}

string string_from_f32_in_arena(arena* memory, f32 value) {
    return float_text_encode_in_arena(memory, string_f32_bits(value), FLOAT_TEXT_FORMAT_F32);
}

/* Reads the bits of a number. A number that is too large is a failure. */
static bool32 string_read_float(string text, float_text_format format, u64* bits) {
    float_text_value result;

    if (!float_text_decode(text, format, &result)) {
        return FALSE;
    }
    if (result.too_large) {
        return string_number_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    *bits = result.bits;
    return TRUE;
}

bool32 string_to_f64(string text, f64* value) {
    u64 read;
    u64 bits;

    if (value == NULL) {
        return string_number_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_read_float(text, FLOAT_TEXT_FORMAT_F64, &read)) {
        return FALSE;
    }
    bits = read;
    memory_copy(value, &bits, sizeof(bits));
    return TRUE;
}

bool32 string_to_f32(string text, f32* value) {
    u64 read;
    u32 bits;

    if (value == NULL) {
        return string_number_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!string_read_float(text, FLOAT_TEXT_FORMAT_F32, &read)) {
        return FALSE;
    }
    bits = (u32)read;
    memory_copy(value, &bits, sizeof(bits));
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Lists of strings
 * ------------------------------------------------------------------------------------------ */

static string_list string_list_fail(error_code code) {
    error_code_set(code);
    return string_list_make(NULL, 0);
}

usize string_list_from_terminated_size(const char* const* texts, usize count) {
    if ((texts == NULL) && (count > 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return STRING_SIZE_INVALID;
    }
    if (count >= (STRING_SIZE_INVALID / sizeof(string))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return STRING_SIZE_INVALID;
    }
    return count * sizeof(string);
}

/* Tells if a block overlaps the array of the C strings or one of the C strings. */
static bool32 string_texts_overlap(const char* const* texts, usize count, const void* block, usize size) {
    if (memory_overlap(texts, count * sizeof(texts[0]), block, size)) {
        return TRUE;
    }
    for (usize index = 0; index < count; index += 1) {
        string text = string_from_terminated(texts[index]);

        /* The zero byte after the string is a byte of the C string. */
        if ((text.data != NULL) && memory_overlap(text.data, text.size + 1, block, size)) {
            return TRUE;
        }
    }
    return FALSE;
}

static string_list string_list_write(string* output, const char* const* texts, usize count) {
    for (usize index = 0; index < count; index += 1) {
        output[index] = string_from_terminated(texts[index]);
    }
    return string_list_make(output, count);
}

string_list string_list_from_terminated(span destination, const char* const* texts, usize count) {
    usize total = string_list_from_terminated_size(texts, count);

    if ((total == STRING_SIZE_INVALID) || !string_destination_check(destination, total)) {
        return string_list_make(NULL, 0);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(string)) != 0) {
        return string_list_fail(ERROR_CODE_SPAN_MISALIGNED);
    }
    if (string_texts_overlap(texts, count, destination.data, total)) {
        return string_list_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    return string_list_write((string*)destination.data, texts, count);
}

string_list string_list_from_terminated_in_arena(arena* memory, const char* const* texts, usize count) {
    usize total = string_list_from_terminated_size(texts, count);
    span rest = arena_get_free(memory);
    string* output;

    if (total == STRING_SIZE_INVALID) {
        return string_list_make(NULL, 0);
    }
    if (string_texts_overlap(texts, count, rest.data, rest.size)) {
        return string_list_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    output = (string*)arena_allocate_uninitialized(memory, total, COMPILER_ALIGN_OF(string));
    return (output != NULL) ? string_list_write(output, texts, count) : string_list_make(NULL, 0);
}
