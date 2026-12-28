/**
 * @file
 * A shared library that has a copy of shmo of its own, from the static libraries.
 *
 * The library does not use the C runtime library, and it has no entry point. Two kinds of programs use it: a program
 * without the C runtime library, and a program with it. The second program links the library, or it loads the library
 * while it runs. Refer to image_test.c.
 */

#include "image_library.h"

#include "shmo/arena.h"
#include "shmo/error_code.h"
#include "shmo/memory_utilities.h"
#include "shmo/platform.h"
#include "shmo/string_builder.h"
#include "shmo/string_utilities.h"

#define IMAGE_FRAME_SIZE 40000

void image_error_set(int code) { error_code_set((error_code)code); }

int image_error_get(void) { return (int)error_code_get(); }

int image_variable_get(const char* name, char* buffer, int size) {
    string value = platform_get_environment(memory_make_span(buffer, (usize)(size - 1)), string_from_terminated(name));

    if (value.data == NULL) {
        return -1;
    }
    buffer[value.size] = '\0';
    return (int)value.size;
}

long long image_integers_divide(long long dividend, long long divisor) {
    long long quotient = dividend / divisor;

    return (quotient << 32) | (long long)(u32)(dividend % divisor);
}

int image_frame_sum(int value) {
    volatile unsigned char bytes[IMAGE_FRAME_SIZE];
    int sum = 0;

    for (int index = 0; index < IMAGE_FRAME_SIZE; index += 1) {
        bytes[index] = (unsigned char)value;
    }
    for (int index = 0; index < IMAGE_FRAME_SIZE; index += 1) {
        sum += bytes[index];
    }
    return sum;
}

int image_number_size(double number) {
    span block = platform_allocate_memory(65536);
    arena memory = arena_make(block);
    string_builder builder = string_builder_start(&memory);
    string text;
    int size;

    string_builder_add_f64(&builder, number);
    text = string_builder_end(&builder);
    size = (int)text.size;
    (void)platform_memory_release(block);
    return size;
}
