/**
 * @file
 * The decoding and the encoding of code points in UTF-8.
 */

#include "shmo/utf8.h"

#include "shmo/error_code.h"
#include "utf8_sequence.h"

/*
 * Gives the size of the longest start of a correct sequence, for bytes that do not start a correct
 * sequence. It has one byte or more.
 */
static usize utf8_incorrect_size(const u8* bytes, usize remaining) {
    utf8_lead lead = utf8_lead_examine(bytes[0]);
    usize size = 2;

    if ((lead.size == 0) || (remaining < 2) || (bytes[1] < lead.low) || (bytes[1] > lead.high)) {
        return 1;
    }
    while ((size < remaining) && utf8_byte_continues(bytes[size])) {
        size += 1;
    }
    return size;
}

usize utf8_decode_code_point(string text, usize position, u32* code_point) {
    /* The bits of the first byte that are part of the code point, for each size. */
    static const u8 MASKS[UTF8_CODE_POINT_SIZE_MAX + 1] = {0x00u, 0x7Fu, 0x1Fu, 0x0Fu, 0x07u};
    const u8* bytes = (const u8*)text.data;
    usize size;
    u32 value;

    if ((code_point == NULL) || ((text.data == NULL) && (text.size > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return UTF8_SIZE_INVALID;
    }
    if (position >= text.size) {
        error_code_set(ERROR_CODE_RANGE_INVALID);
        return UTF8_SIZE_INVALID;
    }
    bytes += position;
    size = utf8_sequence_size(bytes, text.size - position);
    if (size == 0) {
        *code_point = UTF8_CODE_POINT_INVALID;
        return utf8_incorrect_size(bytes, text.size - position);
    }
    value = bytes[0] & MASKS[size];
    for (usize index = 1; index < size; index += 1) {
        value = (value << 6) | (bytes[index] & 0x3Fu);
    }
    *code_point = value;
    return size;
}

usize utf8_code_point_encode_size(u32 code_point) {
    if (code_point < 0x80u) {
        return 1;
    }
    if (code_point < 0x800u) {
        return 2;
    }
    if ((code_point >= 0xD800u) && (code_point <= 0xDFFFu)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return UTF8_SIZE_INVALID;
    }
    if (code_point < 0x10000u) {
        return 3;
    }
    if (code_point <= UTF8_CODE_POINT_MAX) {
        return 4;
    }
    error_code_set(ERROR_CODE_ARGUMENT_INVALID);
    return UTF8_SIZE_INVALID;
}

/* Writes the bytes of a code point. The size is the size that the code point needs. */
static string utf8_code_point_write(u8* bytes, u32 code_point, usize size) {
    static const u8 MARKS[UTF8_CODE_POINT_SIZE_MAX + 1] = {0x00u, 0x00u, 0xC0u, 0xE0u, 0xF0u};
    u32 value = code_point;

    for (usize index = size - 1; index > 0; index -= 1) {
        bytes[index] = (u8)(0x80u | (value & 0x3Fu));
        value >>= 6;
    }
    bytes[0] = (u8)(MARKS[size] | value);
    return string_make((const char*)bytes, size);
}

string utf8_code_point_encode(span destination, u32 code_point) {
    usize size = utf8_code_point_encode_size(code_point);

    if (size == UTF8_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return string_make(NULL, 0);
    }
    return utf8_code_point_write((u8*)destination.data, code_point, size);
}

string utf8_code_point_encode_in_arena(arena* memory, u32 code_point) {
    usize size = utf8_code_point_encode_size(code_point);
    u8* bytes;

    if (size == UTF8_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    bytes = (u8*)arena_allocate_uninitialized(memory, size, 1);
    if (bytes == NULL) {
        return string_make(NULL, 0);
    }
    return utf8_code_point_write(bytes, code_point, size);
}

usize utf8_find_invalid(string text) {
    const u8* bytes = (const u8*)text.data;
    usize position = 0;

    ASSERT((text.data != NULL) || (text.size == 0));
    while (position < text.size) {
        usize size = utf8_sequence_size(bytes + position, text.size - position);

        if (size == 0) {
            return position;
        }
        position += size;
    }
    return UTF8_INDEX_NONE;
}

utf8_code_points utf8_code_points_start(string text) {
    utf8_code_points self;

    ASSERT((text.data != NULL) || (text.size == 0));
    self.text = text;
    self.position = 0;
    return self;
}

bool32 utf8_code_points_next(utf8_code_points* self, u32* code_point) {
    ASSERT((self != NULL) && (code_point != NULL));
    if (self->position >= self->text.size) {
        return FALSE;
    }
    self->position += utf8_decode_code_point(self->text, self->position, code_point);
    return TRUE;
}
