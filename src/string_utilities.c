/**
 * @file
 * The string functions.
 *
 * A function that writes into a destination examines all its arguments before it writes.
 * Thus, a function that fails does not change the destination.
 */

#include "shmo/string_utilities.h"

#include "shmo/error_code.h"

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
static bool32 string_size_add(usize* total, usize size) {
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
static usize string_search_suffix_find(string pattern, bool32 back, bool32 opposite, usize* period) {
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
    usize left = string_search_suffix_find(pattern, back, FALSE, &period);
    usize other = string_search_suffix_find(pattern, back, TRUE, &other_period);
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

static char string_byte_shift(char byte, char first, char last, i32 change) {
    return ((byte >= first) && (byte <= last)) ? (char)(byte + change) : byte;
}

/* Adds `change` to each byte that is in the range from `first` to `last`. */
static string string_case_change(span destination, string text, char first, char last, i32 change) {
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
    return string_case_change(destination, text, 'a', 'z', 'A' - 'a');
}

usize string_to_lower_size(string text) { return text.size; }

string string_to_lower(span destination, string text) {
    return string_case_change(destination, text, 'A', 'Z', 'a' - 'A');
}

usize string_to_terminated_size(string text) {
    usize total = 1;

    if (!string_size_add(&total, text.size)) {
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
        if (!string_size_add(&total, parts[index].size) || ((index > 0) && !string_size_add(&total, separator.size))) {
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
        offset = 0;
        for (usize index = 0; index < count; index += 1) {
            if (index > 0) {
                string_bytes_move(output + offset, separator.data, separator.size);
                offset += separator.size;
            }
            string_bytes_move(output + offset, parts[index].data, parts[index].size);
            offset += parts[index].size;
        }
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

/* ---------------------------------------------------------------------------------------------
 * Numbers as text
 * ------------------------------------------------------------------------------------------ */

/* Writes the digits of a number at the end of `digits`, which has `STRING_NUMBER_SIZE_MAX`
 * bytes. A negative number gets a minus sign. Gives the position of the first byte. */
static usize string_number_write(char* digits, u64 magnitude, bool32 negative) {
    usize start = STRING_NUMBER_SIZE_MAX;

    do {
        start -= 1;
        digits[start] = (char)('0' + (magnitude % 10u));
        magnitude /= 10u;
    } while (magnitude > 0);
    if (negative) {
        start -= 1;
        digits[start] = '-';
    }
    return start;
}

/* Gives the magnitude of a number: its value without the sign. */
static u64 string_i64_magnitude(i64 value) { return (value < 0) ? (0u - (u64)value) : (u64)value; }

static string string_number_copy(span destination, u64 magnitude, bool32 negative) {
    char digits[STRING_NUMBER_SIZE_MAX];
    usize start = string_number_write(digits, magnitude, negative);
    usize size = STRING_NUMBER_SIZE_MAX - start;

    if (!string_destination_check(destination, size)) {
        return string_make(NULL, 0);
    }
    memory_copy(destination.data, digits + start, size);
    return string_make((const char*)destination.data, size);
}

usize string_from_u64_size(u64 value) {
    char digits[STRING_NUMBER_SIZE_MAX];

    return STRING_NUMBER_SIZE_MAX - string_number_write(digits, value, FALSE);
}

string string_from_u64(span destination, u64 value) { return string_number_copy(destination, value, FALSE); }

usize string_from_i64_size(i64 value) {
    char digits[STRING_NUMBER_SIZE_MAX];

    return STRING_NUMBER_SIZE_MAX - string_number_write(digits, string_i64_magnitude(value), value < 0);
}

string string_from_i64(span destination, i64 value) {
    return string_number_copy(destination, string_i64_magnitude(value), value < 0);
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

string_list string_list_from_terminated(span destination, const char* const* texts, usize count) {
    usize total = string_list_from_terminated_size(texts, count);
    string* output;

    if ((total == STRING_SIZE_INVALID) || !string_destination_check(destination, total)) {
        return string_list_make(NULL, 0);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(string)) != 0) {
        return string_list_fail(ERROR_CODE_SPAN_MISALIGNED);
    }
    if (memory_overlap(texts, count * sizeof(texts[0]), destination.data, total)) {
        return string_list_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    for (usize index = 0; index < count; index += 1) {
        string text = string_from_terminated(texts[index]);

        /* The zero byte after the string is a byte of the C string. */
        if ((text.data != NULL) && memory_overlap(text.data, text.size + 1, destination.data, total)) {
            return string_list_fail(ERROR_CODE_SPAN_OVERLAP);
        }
    }

    output = (string*)destination.data;
    for (usize index = 0; index < count; index += 1) {
        output[index] = string_from_terminated(texts[index]);
    }
    return string_list_make(output, count);
}
