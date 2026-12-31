/**
 * @file
 * A program with functions of its own that have the names of the functions of the library.
 *
 * The program links a set of libraries whose symbols have a prefix: the static libraries, or in a second program the
 * shared libraries. The build reads the headers of the library, and it
 * makes two files for this test. The file `symbol_names_own.c` defines one function for each function of the library.
 * That function has the same name and no prefix. The file `symbol_names_table.h` has a `SYMBOL_NAME` for each name.
 *
 * If a function of a static library has no prefix, the program has two functions with one name. The linker reports it.
 * If a function of a shared library has none, no tool reports it. The dynamic loader of Linux can then give the calls
 * of the library to the function of the program, and the results are wrong.
 */

#include "shmo/arena.h"
#include "shmo/array.h"
#include "shmo/command_line.h"
#include "shmo/float_text.h"
#include "shmo/hash.h"
#include "shmo/json.h"
#include "shmo/map.h"
#include "shmo/memory_utilities.h"
#include "shmo/platform.h"
#include "shmo/runtime.h"
#include "shmo/string_builder.h"
#include "shmo/string_utilities.h"
#include "shmo/toml.h"
#include "shmo/utf8.h"
#include "test.h"

/** Calls each function of `symbol_names_own.c`, and gives the number of the calls. */
int own_functions_call(void);

/** A function with a type that the table does not know. */
typedef void any_function(void);

#define SYMBOL_NAME(Name) (any_function*)Name,

static bool32 test_functions(void) {
    /* The address of each function puts each part of the static libraries into the program. The address of a function
     * of a shared library is no constant, thus the table is not static. */
    any_function* const volatile functions[] = {
#include "symbol_names_table.h"
    };

    for (usize index = 0; index < ARRAY_COUNT(functions); index += 1) {
        CHECK(functions[index] != NULL);
    }
    CHECK((usize)own_functions_call() == ARRAY_COUNT(functions));
    return TRUE;
}

/* The library calls its own functions, and not those of the program. */
static bool32 test_calls(void) {
    char bytes[64];
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    string text = string_from_i64(SPAN_FROM_ARRAY(bytes), -42, 10);
    f64 rest = runtime_f64_remainder(7.5, 2.0);

    CHECK(string_match(text, STRING_LITERAL("-42")));
    CHECK((rest > 1.25) && (rest < 1.75));
    CHECK(string_find(STRING_LITERAL("a prefix"), STRING_LITERAL("prefix")) == 2);
    CHECK(arena_allocate(&memory, 128, 1) == NULL);
    CHECK(error_code_get() == ERROR_CODE_ARENA_FULL);
    CHECK(io_write(io_get_stream(IO_STREAM_OUTPUT), STRING_LITERAL("the library writes this line\n")));
    return TRUE;
}

static test_function* const TESTS[] = {
    test_functions,
    test_calls,
};

i32 main(string_list args) {
    (void)args;
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
