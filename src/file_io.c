/**
 * @file
 * The functions of file_io.h that are the same on each system. The platform layer of each
 * system defines the other functions.
 */

#include "shmo/file_io.h"

#include "shmo/error_code.h"

string io_read_full(span destination, io_file file) {
    u8* bytes = (u8*)destination.data;
    usize total = 0;

    if ((file.handle == NULL) || (destination.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    while (total < destination.size) {
        string part = io_read(memory_make_span(bytes + total, destination.size - total), file);

        if (part.data == NULL) {
            return part;
        }
        if (part.size == 0) {
            break;
        }
        total += part.size;
    }
    return string_make((const char*)destination.data, total);
}

/* The number of bytes that one read asks for when the size of the file is not known. */
#define IO_READ_UNIT KILOBYTES(64)

string io_read_full_in_arena(arena* memory, io_file file) {
    error_code code = error_code_get();
    usize expected = 0;
    usize total = 0;
    usize mark;
    const char* data;

    if ((memory == NULL) || (file.handle == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    expected = io_read_size(file);
    if (expected == PLATFORM_SIZE_INVALID) {
        if (error_code_get() != ERROR_CODE_FILE_SIZE_UNKNOWN) {
            return string_make(NULL, 0);
        }
        expected = 0;
    }
    mark = arena_get_mark(memory);
    data = (const char*)arena_allocate_uninitialized(memory, 0, 1);
    if (data == NULL) {
        return string_make(NULL, 0);
    }
    if (expected > arena_get_free(memory).size) {
        error_code_set(ERROR_CODE_ARENA_FULL);
        return string_make(NULL, 0);
    }
    /* The size of the file can change. Thus only an empty read shows its end. */
    for (;;) {
        usize size = MIN((total < expected) ? (expected - total) : IO_READ_UNIT, arena_get_free(memory).size);
        void* block = (size > 0) ? arena_allocate_uninitialized(memory, size, 1) : NULL;
        u8 byte;
        string part = io_read((block != NULL) ? memory_make_span(block, size) : memory_make_span(&byte, 1), file);

        if ((part.data == NULL) || ((block == NULL) && (part.size > 0))) {
            if (part.data != NULL) {
                error_code_set(ERROR_CODE_ARENA_FULL);
            }
            arena_reset(memory, mark);
            return string_make(NULL, 0);
        }
        total += part.size;
        arena_reset(memory, mark + total);
        if (part.size == 0) {
            break;
        }
    }
    error_code_set(code);
    return string_make(data, total);
}

bool32 io_print(string text) {
    io_file output = io_get_stream(IO_STREAM_OUTPUT);

    if (output.handle == NULL) {
        return FALSE;
    }
    return io_write(output, text);
}

string io_scan(span destination) {
    io_file input = io_get_stream(IO_STREAM_INPUT);

    if (input.handle == NULL) {
        return string_make(NULL, 0);
    }
    return io_read(destination, input);
}
