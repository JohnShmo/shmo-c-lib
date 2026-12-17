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
        string part = io_read(memory_span_make(bytes + total, destination.size - total), file);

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

bool32 io_print(string text) {
    io_file output = io_stream_get(IO_STREAM_OUTPUT);

    if (output.handle == NULL) {
        return FALSE;
    }
    return io_write(output, text);
}

string io_scan(span destination) {
    io_file input = io_stream_get(IO_STREAM_INPUT);

    if (input.handle == NULL) {
        return string_make(NULL, 0);
    }
    return io_read(destination, input);
}
