/**
 * @file
 * The string builder.
 *
 * While the text has the last bytes of the arena, each part goes directly after it. When other
 * memory of the arena comes after the text, the next part moves the text into a new block. That
 * block has room for more parts, thus the number of moves is a logarithm of the size.
 */

#include "shmo/string_builder.h"

#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/utf8.h"

/* Tells if the bytes of the builder are the last bytes that the arena gave. */
static bool32 string_builder_is_last(const string_builder* self) {
    return (self->data != NULL) &&
           ((const u8*)(self->data + self->capacity) == (self->memory->data + self->memory->used));
}

/* Gives back the bytes of the builder after the first `size` bytes, if they are the last bytes of the arena. */
static void string_builder_trim(string_builder* self, usize size) {
    if (string_builder_is_last(self)) {
        arena_reset(self->memory, self->memory->used - (self->capacity - size));
        self->capacity = size;
    }
}

/* Records the first failure, sets the error code, and gives back the memory of the text if it is possible. */
static void string_builder_fail(string_builder* self, error_code code) {
    if (self->failure != ERROR_CODE_NONE) {
        return;
    }
    string_builder_trim(self, 0);
    self->failure = code;
    self->data = NULL;
    self->size = 0;
    self->capacity = 0;
    error_code_set(code);
}

/* Makes the text larger by a number of bytes. Gives the first of these bytes, or NULL after a failure. */
static char* string_builder_take(string_builder* self, usize size) {
    usize room = self->capacity - self->size;
    usize start = self->size;

    if (size > room) {
        if ((self->data == NULL) || string_builder_is_last(self)) {
            char* block = (char*)arena_allocate_uninitialized(self->memory, size - room, 1);

            if (block == NULL) {
                string_builder_fail(self, error_code_get());
                return NULL;
            }
            if (self->data == NULL) {
                self->data = block;
            }
            self->capacity += size - room;
        } else {
            usize total;
            usize capacity;
            char* block;

            if (size > (USIZE_MAX - self->size)) {
                string_builder_fail(self, ERROR_CODE_SIZE_OVERFLOW);
                return NULL;
            }
            total = self->size + size;
            /* An arena that has no room for the larger block can have room for the text. */
            capacity = (total <= (arena_get_free(self->memory).size / 2)) ? (2 * total) : total;
            block = (char*)arena_allocate_uninitialized(self->memory, capacity, 1);
            if (block == NULL) {
                string_builder_fail(self, error_code_get());
                return NULL;
            }
            memory_copy(block, self->data, self->size);
            self->data = block;
            self->capacity = capacity;
        }
    }
    self->size += size;
    return self->data + start;
}

/* Makes sure that a part is correct, and that the arena cannot give its bytes to the text. */
static bool32 string_builder_check(string_builder* self, string part) {
    span rest;

    if (self->failure != ERROR_CODE_NONE) {
        return FALSE;
    }
    if ((part.data == NULL) && (part.size > 0)) {
        string_builder_fail(self, ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    rest = arena_get_free(self->memory);
    if (memory_overlap(part.data, part.size, rest.data, rest.size)) {
        string_builder_fail(self, ERROR_CODE_SPAN_OVERLAP);
        return FALSE;
    }
    return TRUE;
}

string_builder string_builder_start(arena* memory) {
    string_builder self;

    self.memory = memory;
    self.data = NULL;
    self.size = 0;
    self.capacity = 0;
    self.failure = ERROR_CODE_NONE;
    if (memory == NULL) {
        string_builder_fail(&self, ERROR_CODE_ARGUMENT_INVALID);
    }
    return self;
}

void string_builder_add(string_builder* self, string part) {
    char* output;

    if (!string_builder_check(self, part) || (part.size == 0)) {
        return;
    }
    output = string_builder_take(self, part.size);
    if (output != NULL) {
        memory_copy(output, part.data, part.size);
    }
}

void string_builder_add_repeat(string_builder* self, string part, usize count) {
    char* output;

    if (!string_builder_check(self, part) || (part.size == 0) || (count == 0)) {
        return;
    }
    if (count > (USIZE_MAX / part.size)) {
        string_builder_fail(self, ERROR_CODE_SIZE_OVERFLOW);
        return;
    }
    output = string_builder_take(self, part.size * count);
    if (output == NULL) {
        return;
    }
    if (part.size == 1) {
        memory_fill(output, (u8)part.data[0], count);
        return;
    }
    for (usize index = 0; index < count; index += 1) {
        memory_copy(output + (index * part.size), part.data, part.size);
    }
}

void string_builder_add_aligned(string_builder* self, string part, usize width, string_alignment alignment, u32 fill) {
    char fill_bytes[UTF8_CODE_POINT_SIZE_MAX];
    utf8_code_points points;
    string fill_text;
    u32 code_point;
    usize before = 0;
    usize after = width;

    if (!string_builder_check(self, part)) {
        return;
    }
    if ((alignment != STRING_ALIGNMENT_LEFT) && (alignment != STRING_ALIGNMENT_RIGHT) &&
        (alignment != STRING_ALIGNMENT_CENTER)) {
        string_builder_fail(self, ERROR_CODE_ARGUMENT_INVALID);
        return;
    }
    fill_text = utf8_code_point_encode(SPAN_FROM_ARRAY(fill_bytes), fill);
    if (fill_text.data == NULL) {
        string_builder_fail(self, error_code_get());
        return;
    }
    points = utf8_code_points_start(part);
    while ((after > 0) && utf8_code_points_next(&points, &code_point)) {
        after -= 1;
    }
    if (alignment != STRING_ALIGNMENT_LEFT) {
        before = (alignment == STRING_ALIGNMENT_RIGHT) ? after : (after / 2);
        after -= before;
    }
    string_builder_add_repeat(self, fill_text, before);
    string_builder_add(self, part);
    string_builder_add_repeat(self, fill_text, after);
}

/* Adds a text that a function made in a block on the stack. A `NULL` result is a failure of that function. */
static void string_builder_add_made(string_builder* self, string text) {
    if (text.data == NULL) {
        string_builder_fail(self, error_code_get());
        return;
    }
    string_builder_add(self, text);
}

void string_builder_add_code_point(string_builder* self, u32 code_point) {
    char bytes[UTF8_CODE_POINT_SIZE_MAX];

    if (self->failure == ERROR_CODE_NONE) {
        string_builder_add_made(self, utf8_code_point_encode(SPAN_FROM_ARRAY(bytes), code_point));
    }
}

void string_builder_add_u64(string_builder* self, u64 value, u32 base) {
    char digits[STRING_NUMBER_SIZE_MAX];

    if (self->failure == ERROR_CODE_NONE) {
        string_builder_add_made(self, string_from_u64(SPAN_FROM_ARRAY(digits), value, base));
    }
}

void string_builder_add_i64(string_builder* self, i64 value, u32 base) {
    char digits[STRING_NUMBER_SIZE_MAX];

    if (self->failure == ERROR_CODE_NONE) {
        string_builder_add_made(self, string_from_i64(SPAN_FROM_ARRAY(digits), value, base));
    }
}

void string_builder_add_f64(string_builder* self, f64 value) {
    char digits[STRING_FLOAT_SIZE_MAX];

    if (self->failure == ERROR_CODE_NONE) {
        string_builder_add_made(self, string_from_f64(SPAN_FROM_ARRAY(digits), value));
    }
}

void string_builder_add_f32(string_builder* self, f32 value) {
    char digits[STRING_FLOAT_SIZE_MAX];

    if (self->failure == ERROR_CODE_NONE) {
        string_builder_add_made(self, string_from_f32(SPAN_FROM_ARRAY(digits), value));
    }
}

string string_builder_end(string_builder* self) {
    error_code failure;
    string text;

    if ((self->failure == ERROR_CODE_NONE) && (self->data == NULL)) {
        self->data = (char*)arena_allocate_uninitialized(self->memory, 0, 1);
        if (self->data == NULL) {
            string_builder_fail(self, error_code_get());
        }
    }
    failure = self->failure;
    if (failure == ERROR_CODE_NONE) {
        string_builder_trim(self, self->size);
        text = string_make(self->data, self->size);
    } else {
        text = string_make(NULL, 0);
    }
    *self = string_builder_start(self->memory);
    if (failure != ERROR_CODE_NONE) {
        error_code_set(failure);
    }
    return text;
}
