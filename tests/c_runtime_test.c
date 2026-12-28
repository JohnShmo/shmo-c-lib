/**
 * @file
 * A program that uses the C runtime library and its start code, and also the library.
 *
 * The program includes headers of the C standard library next to the headers of the library.
 * Its function `main` is the function of the C runtime library. It does not link the start
 * library or the runtime library of shmo. The test starts it with the arguments `a b` and the
 * letter U+00E9. It gets them in UTF-8 through `platform_make_process_arguments`.
 */

#include <string.h>

#include "shmo/arena.h"
#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/memory_utilities.h"
#include "shmo/platform.h"
#include "shmo/runtime.h"
#include "shmo/string_utilities.h"

int main(int argc, char** argv) {
    char digits[STRING_NUMBER_SIZE_MAX];
    char block[64];
    const char* text = "c runtime\n";
    string number = string_from_i64(SPAN_FROM_ARRAY(digits), -42, 10);
    arena memory = arena_make(SPAN_FROM_ARRAY(block));
    char* part = ARENA_ALLOCATE_ARRAY(&memory, char, 8);
    usize size;
    string_list args = platform_make_process_arguments(argc, (const char* const*)argv);

    if (!string_match(number, STRING_LITERAL("-42")) || (strlen(text) != 10) || (part == NULL)) {
        return 1;
    }
    memcpy(part, "copy", 5);
    if (strcmp(part, "copy") != 0) {
        return 2;
    }

    /* The environment of the C runtime library holds the variables of the process. */
    size = platform_get_environment_size(STRING_LITERAL("PATH"));
    if ((size == PLATFORM_SIZE_INVALID) || (size == 0)) {
        return 3;
    }
    if ((platform_get_environment_size(STRING_LITERAL("SHMO_NO_SUCH_VARIABLE")) != PLATFORM_SIZE_INVALID) ||
        (error_code_get() != ERROR_CODE_VARIABLE_NOT_FOUND)) {
        return 4;
    }
    if ((args.size != 3) || ((int)args.size != argc) || !string_match(args.data[1], STRING_LITERAL("a b")) ||
        !string_match(args.data[2], STRING_LITERAL("\xC3\xA9"))) {
        return 6;
    }
    /* An object that does not know the C runtime library calls these functions, and the program links only shmo. */
    if ((runtime_f64_remainder(-725.5, 360.0) != -5.5) || (runtime_f32_remainder(725.5f, 360.0f) != 5.5f)) {
        return 7;
    }
    return io_print(string_make(text, strlen(text))) ? 0 : 5;
}
