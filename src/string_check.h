#ifndef SHMO_STRING_CHECK_H
#define SHMO_STRING_CHECK_H

/**
 * @file
 * The examination of the arguments of a function that gets a string.
 *
 * Only the source files of the library include this header. A function that gives `FALSE` sets the error code of the
 * thread, but `string_is_valid` does not.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** Tells if a string has data for its bytes. */
static inline bool32 string_is_valid(string text) { return (text.data != NULL) || (text.size == 0); }

/** Makes sure that a text has data for its bytes, and that a `u32` can hold each position in it. */
static inline bool32 string_positions_check(string text) {
    if (!string_is_valid(text)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
#if PLATFORM_POINTER_BITS > 32
    if (text.size > U32_MAX) {
        error_code_set(ERROR_CODE_INPUT_TOO_LARGE);
        return FALSE;
    }
#endif
    return TRUE;
}

/** Makes sure that a destination has data and room for a result. */
static inline bool32 string_destination_check(span destination, usize size) {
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

/** Makes sure that a destination can receive a result that comes from a text, and that the text is not in the result.
 */
static inline bool32 string_result_check(span destination, usize size, usize alignment, string text) {
    if (!string_destination_check(destination, size)) {
        return FALSE;
    }
    if (((uptr)destination.data % alignment) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return FALSE;
    }
    if (memory_overlap(text.data, text.size, destination.data, size)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return FALSE;
    }
    return TRUE;
}

/** Makes sure that a string is not in the free bytes of an arena. A result can change such a string before its read. */
static inline bool32 string_arena_check(const arena* memory, string text) {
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

#endif
