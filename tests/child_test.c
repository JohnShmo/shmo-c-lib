/**
 * @file
 * Tests of the functions that find and start other programs.
 *
 * This file defines the function `main` of the test program. With no arguments, the program
 * runs the tests. The exit status is zero if all tests pass. If a test fails, the exit status
 * is the position of that test in `TESTS`. The first test has the position 1.
 *
 * The tests start the same program as a child. The first argument of a child selects its work.
 * The argument `--child` examines the other arguments. The argument `--exit` gives the exit
 * status 42. The argument `--print` writes a line to the standard output stream. With `--print-child`, the program
 * starts a child with `--print` and gives its exit status. Thus a test can find the line.
 *
 * The argument `--variables` examines the environment: a name and its value follow, or a name and `--absent`. The
 * argument `--directory` examines the working directory: its complete path follows, and then a name and a value as for
 * `--variables`. With `--directory-relative`, the program starts a child with its own name and with the directory `..`.
 * The argument `--streams` writes one line to each of the two output streams. With `--streams-exchanged`, the program
 * starts a child with `--streams` whose output streams are the ones of the program in the other sequence. The argument
 * `--fill` writes more bytes than a pipe holds. The argument `--wait` reads the standard input stream to its end, and
 * `--copy` also writes the bytes of each read to the standard output stream.
 *
 * With `--closed`, the program closes its standard streams, and it starts children with pipes and with a path that no
 * file has.
 *
 * The argument `--interrupt` sends the interruptions of a terminal to the program itself. With `--ignore` before it,
 * the program ignores them. With `--ignore-parent`, only the parent of the program that interrupts itself ignores them.
 */

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"
#include "test.h"

#if PLATFORM_OS_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define TEST_EXIT_STATUS 42
#define TEST_CHILD_PASSES 7
#define TEST_CHILD_FAILS 9

/* The maximum time for the answer of a child, and for the stop of a program. */
#define TEST_ANSWER_MILLISECONDS 30000

/* The time in which an interruption would stop a program that ignores it. */
#define TEST_IGNORED_MILLISECONDS 500

/* The exit status of a program that an interruption stops. */
#if PLATFORM_OS_WINDOWS
#define TEST_INTERRUPTED_STATUS ((i32)0xC000013A)
#else
#define TEST_INTERRUPTED_STATUS (PLATFORM_CHILD_EXIT_SIGNAL_BASE + 2)
#endif

/* The number of bytes that `--fill` writes. */
#define TEST_FILL_SIZE KILOBYTES(200)

/* The arguments that the child examines. They need the quotation rules of Windows. */
static const string TEST_CHILD_ARGUMENTS[] = {
    {"--child", 7}, {"a b", 3},      {"", 0},          {"q\"x", 3}, {"back\\\\", 6},
    {"\\\"", 2},    {"\xC3\xA9", 2}, {"tab\there", 8}, {"-o", 2},   {"\xF0\x9F\x98\x80", 4},
};

/* The number of pointers in the destination of a child. The environment of a process can have many bytes. */
#define TEST_BLOCK_POINTERS 65536

/* A destination that starts at an address that a pointer permits. */
typedef union test_block {
    void* pointers[TEST_BLOCK_POINTERS];
    char bytes[TEST_BLOCK_POINTERS * sizeof(void*)];
} test_block;

static test_block test_memory;

/* The path of this program. `main` sets it. */
static char test_path_bytes[PLATFORM_PATH_SIZE_MAX];
static string test_path;

/* Starts this program with the arguments, and gives the exit status, or -1 on failure. */
static i32 test_child_run(string_list arguments) {
    platform_child child;
    i32 status = -1;
    usize size = platform_child_start_size(test_path, arguments, platform_child_options_make());

    if ((size == PLATFORM_SIZE_INVALID) || (size > sizeof(test_memory))) {
        return -1;
    }
    child =
        platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, arguments, platform_child_options_make());
    if (child.handle == NULL) {
        return -1;
    }
    if (!platform_child_wait(child, &status)) {
        return -1;
    }
    return status;
}

/* ---------------------------------------------------------------------------------------------
 * Tests
 * ------------------------------------------------------------------------------------------ */

static bool32 test_find_path_check(void) {
    static char bytes[PLATFORM_PATH_SIZE_MAX];
    string found;

    CHECK(platform_find_program_size(test_path) == test_path.size);
    found = platform_find_program(SPAN_FROM_ARRAY(bytes), test_path);
    CHECK(string_match(found, test_path));

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_find_program_size(STRING_LITERAL("missing/directory/tool")) == PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_FILE_NOT_FOUND);
    error_code_set(ERROR_CODE_NONE);
    found = platform_find_program(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("missing/directory/tool"));
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));

    error_code_set(ERROR_CODE_NONE);
    found = platform_find_program(memory_make_span(NULL, sizeof(bytes)), test_path);
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    found = platform_find_program(memory_make_span(bytes, test_path.size - 1), test_path);
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    found = platform_find_program(SPAN_FROM_ARRAY(bytes), STRING_LITERAL(""));
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_PATH_INVALID));
    return TRUE;
}

/* A program that each system has in a directory of PATH. */
static bool32 test_find_search_check(void) {
    static char bytes[PLATFORM_PATH_SIZE_MAX];
    string found;

#if PLATFORM_OS_WINDOWS
    found = platform_find_program(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("cmd"));
    CHECK(found.data != NULL);
    CHECK(string_ends_with(found, STRING_LITERAL("/cmd.exe")) || string_ends_with(found, STRING_LITERAL("/CMD.EXE")));
#else
    found = platform_find_program(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("sh"));
    CHECK(found.data != NULL);
    CHECK(string_ends_with(found, STRING_LITERAL("/sh")));
#endif

    error_code_set(ERROR_CODE_NONE);
    found = platform_find_program(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("shmo-no-such-program"));
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));
    return TRUE;
}

static bool32 test_find_call(arena* memory, const void* input, span* result) {
    static char bytes[PLATFORM_PATH_SIZE_MAX];
    const string* name = (const string*)input;
    string found = platform_find_program_in_arena(memory, *name);

    *result = memory_make_span((void*)found.data, found.size);
    return (found.data == NULL) || string_match(found, platform_find_program(SPAN_FROM_ARRAY(bytes), *name));
}

static bool32 test_find_arena_check(void) {
    static const struct {
        string name;
        error_code code;
    } FAILURES[] = {
        {STRING_INITIALIZER("missing/directory/tool"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER("shmo-no-such-program"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER(""), ERROR_CODE_PATH_INVALID},
        {{NULL, 1}, ERROR_CODE_ARGUMENT_INVALID},
    };
#if PLATFORM_OS_WINDOWS
    string name = STRING_LITERAL("cmd");
#else
    string name = STRING_LITERAL("sh");
#endif

    CHECK(test_arena_check(test_find_call, &test_path, test_path.size, 1));
    CHECK(test_arena_check(test_find_call, &name, platform_find_program_size(name), 1));
    for (usize index = 0; index < ARRAY_COUNT(FAILURES); index += 1) {
        arena memory = test_arena_make(1, 1, FALSE);

        CHECK(test_arena_failure_is(test_find_call, &FAILURES[index].name, &memory, FAILURES[index].code));
    }
    return TRUE;
}

/* Starts this program with an arena, and gives the exit status, or -1 on failure. */
static i32 test_child_run_in_arena(arena* memory, string_list arguments) {
    platform_child child = platform_child_start_in_arena(memory, test_path, arguments, platform_child_options_make());
    i32 status = -1;

    return ((child.handle != NULL) && platform_child_wait(child, &status)) ? status : -1;
}

static bool32 test_child_start_fails(arena* memory, string path, string_list arguments, error_code code) {
    usize used = (memory != NULL) ? memory->used : 0;

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_in_arena(memory, path, arguments, platform_child_options_make()).handle == NULL);
    CHECK(error_code_get() == code);
    return (memory == NULL) || (memory->used == used);
}

static bool32 test_child_arena_check(void) {
    static const usize STARTS[] = {0, 1, 24};
    static const string ZERO[] = {{"a\0b", 3}};
    string_list arguments = string_list_make(TEST_CHILD_ARGUMENTS, ARRAY_COUNT(TEST_CHILD_ARGUMENTS));
    string_list none = string_list_make(NULL, 0);
    usize size = platform_child_start_size(test_path, arguments, platform_child_options_make());
#if PLATFORM_OS_WINDOWS
    usize alignment = COMPILER_ALIGN_OF(u16);
#else
    usize alignment = COMPILER_ALIGN_OF(char*);
#endif
    arena memory;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= TEST_ARENA_RESULT_MAX));
    for (usize index = 0; index < ARRAY_COUNT(STARTS); index += 1) {
        usize total = ALIGN_UP(STARTS[index], alignment) + size;

        /* The arena gets its bytes back when the child runs, thus the same arena can start the next child. */
        memory = test_arena_make(STARTS[index], total, (index % 2) != 0);
        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        CHECK(test_child_run_in_arena(&memory, arguments) == TEST_CHILD_PASSES);
        CHECK(memory.used == STARTS[index]);
        CHECK(test_child_run_in_arena(&memory, arguments) == TEST_CHILD_PASSES);
        CHECK((memory.used == STARTS[index]) && (error_code_get() == ERROR_CODE_STREAM_UNAVAILABLE));
        CHECK(test_arena_is_guard(&memory, 0, STARTS[index]));
        CHECK(test_arena_is_guard(&memory, total, total + TEST_ARENA_REST));

        memory = test_arena_make(STARTS[index], total - 1, (index % 2) != 0);
        CHECK(test_child_start_fails(&memory, test_path, arguments, ERROR_CODE_ARENA_FULL));
    }

    memory = test_arena_make(8, TEST_ARENA_RESULT_MAX, FALSE);
    CHECK(test_child_start_fails(NULL, test_path, none, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_child_start_fails(&memory, test_path, string_list_make(ZERO, 1), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_child_start_fails(&memory, test_path, string_list_make(NULL, 1), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_child_start_fails(&memory, STRING_LITERAL("missing/directory/tool"), none, ERROR_CODE_FILE_NOT_FOUND));
#if PLATFORM_OS_WINDOWS
    CHECK(test_child_start_fails(&memory, STRING_LITERAL("tool.bat"), none, ERROR_CODE_SYSTEM_FAILED));
#endif
    return TRUE;
}

/* The path, the list, and an argument must not be in the bytes that the function writes. */
static bool32 test_child_overlap_check(void) {
    static union {
        string strings[512];
        char bytes[512 * sizeof(string)];
    } block;
    static const string EXIT_ARGUMENTS[] = {{"--exit", 6}};

    for (usize part = 0; part < 3; part += 1) {
        for (usize place = 0; place < 2; place += 1) {
            /* The first place is in the bytes of the call, and the second place is after them. */
            usize first = (place == 0) ? 0 : (sizeof(block.bytes) / 2);
            span destination = memory_make_span(block.bytes, sizeof(block.bytes) / 2);
            arena memory = arena_make(destination);
            string path = test_path;
            string_list arguments = string_list_make(EXIT_ARGUMENTS, 1);
            string moved[1];
            platform_child child;
            i32 status = 0;

            CHECK(path.size <= (sizeof(block.bytes) / 2));
            if (part == 0) {
                memory_copy(block.bytes + first, test_path.data, test_path.size);
                path.data = block.bytes + first;
            } else if (part == 1) {
                block.strings[first / sizeof(string)] = EXIT_ARGUMENTS[0];
                arguments.data = block.strings + (first / sizeof(string));
            } else {
                memory_copy(block.bytes + first, "--exit", 6);
                moved[0] = string_make(block.bytes + first, 6);
                arguments.data = moved;
            }
            if (place == 0) {
                CHECK(test_child_start_fails(&memory, path, arguments, ERROR_CODE_SPAN_OVERLAP));
                error_code_set(ERROR_CODE_NONE);
                child = platform_child_start(destination, path, arguments, platform_child_options_make());
                CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_OVERLAP));
            } else {
                child = platform_child_start_in_arena(&memory, path, arguments, platform_child_options_make());
                CHECK((child.handle != NULL) && platform_child_wait(child, &status) && (status == TEST_EXIT_STATUS));
                child = platform_child_start(destination, path, arguments, platform_child_options_make());
                CHECK((child.handle != NULL) && platform_child_wait(child, &status) && (status == TEST_EXIT_STATUS));
            }
        }
    }
    return TRUE;
}

static bool32 test_child_arguments_check(void) {
    CHECK(test_child_run(string_list_make(TEST_CHILD_ARGUMENTS, ARRAY_COUNT(TEST_CHILD_ARGUMENTS))) ==
          TEST_CHILD_PASSES);
    return TRUE;
}

static bool32 test_child_status_check(void) {
    static const string EXIT_ARGUMENTS[] = {{"--exit", 6}};

    CHECK(test_child_run(string_list_make(EXIT_ARGUMENTS, 1)) == TEST_EXIT_STATUS);
    return TRUE;
}

static bool32 test_child_failures_check(void) {
    static const string ZERO[] = {{"a\0b", 3}};
    string_list none = string_list_make(NULL, 0);
    usize size = platform_child_start_size(test_path, none, platform_child_options_make());
    platform_child child;
    i32 status = 0;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= sizeof(test_memory)));

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_size(test_path, string_list_make(ZERO, 1), platform_child_options_make()) ==
          PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_size(test_path, string_list_make(NULL, 1), platform_child_options_make()) ==
          PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(NULL, size), test_path, none, platform_child_options_make());
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(test_memory.bytes, size - 1), test_path, none,
                                 platform_child_options_make());
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(test_memory.bytes + 1, size), test_path, none,
                                 platform_child_options_make());
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_MISALIGNED));

    /* A file that does not exist, and a directory. */
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), STRING_LITERAL("missing/directory/tool"), none,
                                 platform_child_options_make());
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), STRING_LITERAL("."), none,
                                 platform_child_options_make());
    CHECK((child.handle == NULL) && (error_code_get() != ERROR_CODE_NONE));

    error_code_set(ERROR_CODE_NONE);
    child.handle = NULL;
    CHECK(!platform_child_wait(child, &status) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

/* Starts this program with the arguments and the options, and gives the exit status, or -1 on failure. */
static i32 test_child_run_with(string_list arguments, platform_child_options options) {
    static test_block block;
    usize size = platform_child_start_size(test_path, arguments, options);
    platform_child child;
    i32 status = -1;

    if ((size == PLATFORM_SIZE_INVALID) || (size > sizeof(block))) {
        return -1;
    }
    child = platform_child_start(memory_make_span(block.bytes, size), test_path, arguments, options);
    return ((child.handle != NULL) && platform_child_wait(child, &status)) ? status : -1;
}

/* The variables of a child, and what the child must find. The last text is `--absent` for no variable. */
static bool32 test_child_variables_check(void) {
#define TEST_NAME "SHMO_CHILD_TEST"
    static const struct {
        string variables[3];
        usize count;
        string name;
        string value;
    } CASES[] = {
        {{STRING_INITIALIZER(TEST_NAME "=one")}, 1, STRING_INITIALIZER(TEST_NAME), STRING_INITIALIZER("one")},
        {{STRING_INITIALIZER(TEST_NAME "=")}, 1, STRING_INITIALIZER(TEST_NAME), STRING_INITIALIZER("")},
        {{STRING_INITIALIZER(TEST_NAME "=a=b c\"")}, 1, STRING_INITIALIZER(TEST_NAME), STRING_INITIALIZER("a=b c\"")},
        {{STRING_INITIALIZER(TEST_NAME "=\xF0\x9F\x98\x80")},
         1,
         STRING_INITIALIZER(TEST_NAME),
         STRING_INITIALIZER("\xF0\x9F\x98\x80")},
        {{STRING_INITIALIZER("\xC3\xA9=x")}, 1, STRING_INITIALIZER("\xC3\xA9"), STRING_INITIALIZER("x")},
        /* A name two times: the last text counts, in each sequence of the other names. */
        {{STRING_INITIALIZER(TEST_NAME "=1"), STRING_INITIALIZER("A=2"), STRING_INITIALIZER(TEST_NAME "=3")},
         3,
         STRING_INITIALIZER(TEST_NAME),
         STRING_INITIALIZER("3")},
        {{STRING_INITIALIZER("~LAST=1"), STRING_INITIALIZER("A=2"), STRING_INITIALIZER("M=3")},
         3,
         STRING_INITIALIZER("A"),
         STRING_INITIALIZER("2")},
        {{STRING_INITIALIZER("~LAST=1"), STRING_INITIALIZER("A=2"), STRING_INITIALIZER("M=3")},
         3,
         STRING_INITIALIZER("~LAST"),
         STRING_INITIALIZER("1")},
        /* The name of a different variable starts with the name. */
        {{STRING_INITIALIZER(TEST_NAME "_2=1")}, 1, STRING_INITIALIZER(TEST_NAME), STRING_INITIALIZER("--absent")},
        /* A variable of the process gets a new value. */
        {{STRING_INITIALIZER("PATH=/new")}, 1, STRING_INITIALIZER("PATH"), STRING_INITIALIZER("/new")},
        {{{NULL, 0}}, 0, STRING_INITIALIZER(TEST_NAME), STRING_INITIALIZER("--absent")},
#if PLATFORM_OS_WINDOWS
        {{STRING_INITIALIZER("path=/new")}, 1, STRING_INITIALIZER("PATH"), STRING_INITIALIZER("/new")},
        {{STRING_INITIALIZER("\xC3\xA9=x"), STRING_INITIALIZER("\xC3\x89=y")},
         2,
         STRING_INITIALIZER("\xC3\xA9"),
         STRING_INITIALIZER("y")},
#else
        {{STRING_INITIALIZER("shmo_child_test=x")}, 1, STRING_INITIALIZER(TEST_NAME), STRING_INITIALIZER("--absent")},
#endif
    };
    static char bytes[KILOBYTES(4)];
    string name = STRING_LITERAL("PATH");
    platform_child_options options = platform_child_options_make();
    string arguments[3];

    arguments[0] = STRING_LITERAL("--variables");
    for (usize index = 0; index < ARRAY_COUNT(CASES); index += 1) {
        arguments[1] = CASES[index].name;
        arguments[2] = CASES[index].value;
        options.variables = string_list_make(CASES[index].variables, CASES[index].count);
        CHECK(test_child_run_with(string_list_make(arguments, 3), options) == TEST_CHILD_PASSES);
    }

    /* The other variables of the process stay. */
    if (platform_get_environment_size(name) <= sizeof(bytes)) {
        arguments[1] = name;
        arguments[2] = platform_get_environment(SPAN_FROM_ARRAY(bytes), name);
        options.variables = string_list_make(CASES[0].variables, 1);
        CHECK(test_child_run_with(string_list_make(arguments, 3), options) == TEST_CHILD_PASSES);
    }
    return TRUE;
#undef TEST_NAME
}

/* The child lists its variables. The names have the letters that this program gives. */
static bool32 test_list_environment_check(void) {
    static const string VARIABLES[] = {STRING_INITIALIZER("Shmo_Case=a=b"), STRING_INITIALIZER("SHMO_EMPTY="),
                                       STRING_INITIALIZER("\xC3\xA9=\xF0\x9F\x98\x80")};
    string arguments[ARRAY_COUNT(VARIABLES) + 1u];
    platform_child_options options = platform_child_options_make();

    arguments[0] = STRING_LITERAL("--list");
    memory_copy(arguments + 1, VARIABLES, sizeof(VARIABLES));
    options.variables = string_list_make(VARIABLES, ARRAY_COUNT(VARIABLES));
    return test_child_run_with(string_list_make(arguments, ARRAY_COUNT(arguments)), options) == TEST_CHILD_PASSES;
}

/* The size of the list, and the destinations that the functions refuse. */
static bool32 test_list_destinations_check(void) {
    usize size = platform_list_environment_size();
    struct {
        span destination;
        error_code code;
    } rows[3];
    arena memory;
    string_list list;

    CHECK((size > 0) && (size < sizeof(test_memory)));
    list = platform_list_environment(memory_make_span(test_memory.bytes, size));
    CHECK(((const char*)list.data == test_memory.bytes) && (list.size > 0));
    rows[0].destination = memory_make_span(NULL, size);
    rows[0].code = ERROR_CODE_ARGUMENT_INVALID;
    rows[1].destination = memory_make_span(test_memory.bytes, size - 1u);
    rows[1].code = ERROR_CODE_SPAN_TOO_SMALL;
    rows[2].destination = memory_make_span(test_memory.bytes + 1, size);
    rows[2].code = ERROR_CODE_SPAN_MISALIGNED;
    for (usize row = 0; row < ARRAY_COUNT(rows); row += 1) {
        error_code_set(ERROR_CODE_NONE);
        CHECK((platform_list_environment(rows[row].destination).data == NULL) && (error_code_get() == rows[row].code));
    }
    memory = arena_make(memory_make_span(test_memory.bytes, size));
    CHECK((platform_list_environment_in_arena(&memory).size == list.size) && (memory.used == size));
    memory = arena_make(memory_make_span(test_memory.bytes, size - 1u));
    error_code_set(ERROR_CODE_NONE);
    CHECK((platform_list_environment_in_arena(&memory).data == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL));
    error_code_set(ERROR_CODE_NONE);
    CHECK((platform_list_environment_in_arena(NULL).data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

/* The directories of PATH that count. The child starts in the directory of this program, and it looks for it. */
static bool32 test_find_directories_check(void) {
    static char bytes[KILOBYTES(64)];
    string place = string_slice(test_path, 0, string_find_last(test_path, STRING_LITERAL("/")));
    string name = string_slice(test_path, place.size + 1u, test_path.size);
    string last = string_slice(place, string_find_last(place, STRING_LITERAL("/")) + 1u, place.size);
#if PLATFORM_OS_WINDOWS
    string divider = STRING_LITERAL(";");
#else
    string divider = STRING_LITERAL(":");
#endif
    /* `<` is the directory of the program, and `>` is its last name. `|` divides the directories. */
    static const struct {
        const char* value;
        bool32 is_found;
    } ROWS[] = {
        {"<", TRUE},     {".|</../>", TRUE}, {"", FALSE},       {".", FALSE}, {"|/shmo-absent|", FALSE},
        {"./", FALSE},   {"../>", FALSE},    {">|../>", FALSE},
#if PLATFORM_OS_WINDOWS
        {"\"<\"", TRUE}, {"\".\"", FALSE},   {"\"\"", FALSE},
#endif
    };

    for (usize row = 0; row < ARRAY_COUNT(ROWS); row += 1) {
        arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
        platform_child_options options = platform_child_options_make();
        string arguments[3];
        string variable =
            string_concatenate_in_arena(&memory, STRING_LITERAL("PATH="), string_from_terminated(ROWS[row].value));

        variable = string_replace_in_arena(&memory, variable, STRING_LITERAL("<"), place);
        variable = string_replace_in_arena(&memory, variable, STRING_LITERAL(">"), last);
        variable = string_replace_in_arena(&memory, variable, STRING_LITERAL("|"), divider);
        CHECK(variable.data != NULL);
        arguments[0] = STRING_LITERAL("--find");
        arguments[1] = name;
        arguments[2] = ROWS[row].is_found ? STRING_LITERAL("found") : STRING_LITERAL("--absent");
        options.variables = string_list_make(&variable, 1);
        options.directory = place;
        CHECK(test_child_run_with(string_list_make(arguments, ARRAY_COUNT(arguments)), options) == TEST_CHILD_PASSES);
    }
    return TRUE;
}

static bool32 test_child_options_fail_check(void) {
    static const string REFUSED[] = {
        STRING_INITIALIZER("name"),      STRING_INITIALIZER("=value"), STRING_INITIALIZER(""), {NULL, 0}, {NULL, 3},
        STRING_INITIALIZER("name=\0"),
#if PLATFORM_OS_WINDOWS
        STRING_INITIALIZER("name=\xFF"),
#endif
    };
    static const string GOOD[] = {STRING_INITIALIZER("name=value")};
    string_list none = string_list_make(NULL, 0);
    platform_child_options options = platform_child_options_make();
    platform_child child;
    arena memory;
    usize size;

    for (usize index = 0; index < (ARRAY_COUNT(REFUSED) + 1); index += 1) {
        options.variables =
            (index < ARRAY_COUNT(REFUSED)) ? string_list_make(&REFUSED[index], 1) : string_list_make(NULL, 1);
        error_code_set(ERROR_CODE_NONE);
        CHECK(platform_child_start_size(test_path, none, options) == PLATFORM_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, none, options);
        CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    }

    /* A destination that is one byte too small, and a variable in the free bytes of the arena. */
    options.variables = string_list_make(GOOD, 1);
    size = platform_child_start_size(test_path, none, options);
    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= sizeof(test_memory)));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(test_memory.bytes, size - 1), test_path, none, options);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    memory = arena_make(memory_make_span(test_memory.bytes, size - 1));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start_in_arena(&memory, test_path, none, options);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_ARENA_FULL) && (memory.used == 0));
    memory_copy(test_memory.bytes + size - 10, "name=value", 10);
    {
        string moved = string_make(test_memory.bytes + size - 10, 10);

        options.variables = string_list_make(&moved, 1);
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, none, options);
        CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_OVERLAP));
    }

    /* A stream that is not an open file */
    for (usize index = 0; index < 3; index += 1) {
        void* handle = (void*)(uptr)0x7FFF0;

        options = platform_child_options_make();
        options.output = (index == 0) ? handle : NULL;
        options.error = (index == 1) ? handle : NULL;
        options.input = (index == 2) ? handle : NULL;
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, none, options);
        CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    }
    return TRUE;
}

/* The directory for the children, below the working directory. The library cannot remove a directory. */
#define TEST_DIRECTORY "child_test_directory"

/* Makes a directory that an earlier run of the program can have left there. */
static bool32 test_directory_make(string path) {
    return platform_make_directory(path) || (error_code_get() == ERROR_CODE_PATH_EXISTS);
}

/* Starts a program with a directory and a variable. The child must find itself in the directory with the complete path
 * `expected`. Gives its exit status, or -1 on failure. */
static i32 test_child_run_in(string path, string directory, string expected, bool32 has_variable) {
    static const string VARIABLES[] = {STRING_INITIALIZER("SHMO_CHILD_TEST=one")};
    platform_child_options options = platform_child_options_make();
    arena memory = arena_make(SPAN_FROM_ARRAY(test_memory.bytes));
    string arguments[4];
    platform_child child;
    i32 status = -1;

    arguments[0] = STRING_LITERAL("--directory");
    arguments[1] = expected;
    arguments[2] = STRING_LITERAL("SHMO_CHILD_TEST");
    arguments[3] = has_variable ? STRING_LITERAL("one") : STRING_LITERAL("--absent");
    options.directory = directory;
    options.variables = string_list_make(VARIABLES, has_variable ? 1 : 0);
    child = platform_child_start_in_arena(&memory, path, string_list_make(arguments, ARRAY_COUNT(arguments)), options);
    return ((child.handle != NULL) && platform_child_wait(child, &status)) ? status : -1;
}

static bool32 test_child_directory_check(void) {
    static const string BY_NAME[] = {STRING_INITIALIZER("--directory-relative")};
    /* The directory of the options, and the end of the path that the child finds. */
    static const struct {
        string directory;
        string expected;
    } ROWS[] = {
        {{NULL, 0}, {NULL, 0}},
        {STRING_INITIALIZER("."), {NULL, 0}},
        {STRING_INITIALIZER(TEST_DIRECTORY), STRING_INITIALIZER("/" TEST_DIRECTORY)},
        {STRING_INITIALIZER(TEST_DIRECTORY "/"), STRING_INITIALIZER("/" TEST_DIRECTORY)},
        {STRING_INITIALIZER("./" TEST_DIRECTORY "/a b/.."), STRING_INITIALIZER("/" TEST_DIRECTORY)},
        {STRING_INITIALIZER(TEST_DIRECTORY "/a b"), STRING_INITIALIZER("/" TEST_DIRECTORY "/a b")},
        {STRING_INITIALIZER(TEST_DIRECTORY "/\xC3\xA9\xF0\x9F\x98\x80"),
         STRING_INITIALIZER("/" TEST_DIRECTORY "/\xC3\xA9\xF0\x9F\x98\x80")},
#if PLATFORM_OS_WINDOWS
        {STRING_INITIALIZER(TEST_DIRECTORY "\\a b"), STRING_INITIALIZER("/" TEST_DIRECTORY "/a b")},
#endif
    };
    static u8 bytes[KILOBYTES(64)];
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    string root = platform_get_working_directory_in_arena(&memory);
    platform_child_options options = platform_child_options_make();

    CHECK(root.data != NULL);
    CHECK(test_directory_make(STRING_LITERAL(TEST_DIRECTORY)));
    CHECK(test_directory_make(STRING_LITERAL(TEST_DIRECTORY "/a b")));
    CHECK(test_directory_make(STRING_LITERAL(TEST_DIRECTORY "/\xC3\xA9\xF0\x9F\x98\x80")));
    for (usize index = 0; index < ARRAY_COUNT(ROWS); index += 1) {
        usize mark = arena_get_mark(&memory);
        string expected = string_concatenate_in_arena(&memory, root, ROWS[index].expected);

        CHECK(test_child_run_in(test_path, ROWS[index].directory, expected, (index % 2) != 0) == TEST_CHILD_PASSES);
        /* The complete path of the directory */
        CHECK(test_child_run_in(test_path, expected, expected, (index % 2) == 0) == TEST_CHILD_PASSES);
        arena_reset(&memory, mark);
    }

    /* The child is in the directory of the program, thus the name of the file is a relative path. */
    options.directory = string_slice(test_path, 0, string_find_last(test_path, STRING_LITERAL("/")));
    CHECK(test_child_run_with(string_list_make(BY_NAME, 1), options) == TEST_CHILD_PASSES);
    return TRUE;
}

/* The start fails if the directory is not correct, and no child runs. */
static bool32 test_child_directory_fail_check(void) {
    static const string EXIT[] = {STRING_INITIALIZER("--exit")};
    static char long_path[PLATFORM_PATH_SIZE_MAX + 1];
    const struct {
        string directory;
        error_code code;
        /* The size function examines the text, and not the disk. */
        bool32 has_size;
    } ROWS[] = {
        {STRING_LITERAL(TEST_DIRECTORY "/absent"), ERROR_CODE_FILE_NOT_FOUND, TRUE},
        {STRING_LITERAL("child_test_file.txt"), ERROR_CODE_FILE_NOT_FOUND, TRUE},
        {string_make(NULL, 3), ERROR_CODE_ARGUMENT_INVALID, FALSE},
        {string_make("a\0b", 3), ERROR_CODE_PATH_INVALID, FALSE},
        {string_make(long_path, sizeof(long_path)), ERROR_CODE_PATH_TOO_LONG, FALSE},
#if PLATFORM_OS_WINDOWS
        {STRING_LITERAL("a\xFF"), ERROR_CODE_PATH_INVALID, FALSE},
#endif
    };
    string_list none = string_list_make(NULL, 0);
    platform_child_options options = platform_child_options_make();
    io_file writer = io_open(STRING_LITERAL("child_test_file.txt"), IO_FILE_MODE_WRITE);
    platform_child child;
    arena memory;
    usize size;
    i32 status = -1;

    CHECK(io_write(writer, STRING_LITERAL("a")) && io_close(writer));
    memory_fill(long_path, 'a', sizeof(long_path));
    for (usize index = 0; index < ARRAY_COUNT(ROWS); index += 1) {
        options.directory = ROWS[index].directory;
        CHECK((platform_child_start_size(test_path, none, options) != PLATFORM_SIZE_INVALID) == ROWS[index].has_size);
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, none, options);
        CHECK((child.handle == NULL) && (error_code_get() == ROWS[index].code));
        memory = arena_make(SPAN_FROM_ARRAY(test_memory.bytes));
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start_in_arena(&memory, test_path, none, options);
        CHECK((child.handle == NULL) && (error_code_get() == ROWS[index].code) && (memory.used == 0));
    }

    /* The directory after the bytes that the start writes, and then in them */
    size = platform_child_start_size(test_path, string_list_make(EXIT, 1), platform_child_options_make());
    CHECK((size != PLATFORM_SIZE_INVALID) && (size < sizeof(test_memory)));
    test_memory.bytes[size] = '.';
    options.directory = string_make(test_memory.bytes + size, 1);
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, string_list_make(EXIT, 1), options);
    CHECK((child.handle != NULL) && platform_child_wait(child, &status) && (status == TEST_EXIT_STATUS));
    test_memory.bytes[size - 1u] = '.';
    options.directory = string_make(test_memory.bytes + size - 1u, 1);
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, string_list_make(EXIT, 1), options);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_OVERLAP));
    return TRUE;
}

/* Starts a child whose streams are pipes, and gives the bytes that the child writes. With one pipe, the two streams of
 * the child go into `output`. Gives `NULL` data on failure. */
static string test_child_read(arena* memory, string argument, string* error) {
    platform_child_options options = platform_child_options_make();
    io_file output_reader;
    io_file output_writer;
    io_file error_reader = {NULL};
    io_file error_writer = {NULL};
    platform_child child;
    string text;
    i32 status = -1;

    if (!io_open_pipe(&output_reader, &output_writer) ||
        ((error != NULL) && !io_open_pipe(&error_reader, &error_writer))) {
        return string_make(NULL, 0);
    }
    options.output = output_writer.handle;
    options.error = (error != NULL) ? error_writer.handle : output_writer.handle;
    child = platform_child_start_in_arena(memory, test_path, string_list_make(&argument, 1), options);
    io_close(output_writer);
    text = io_read_full_in_arena(memory, output_reader);
    io_close(output_reader);
    if (error != NULL) {
        /* The child writes one line to this stream, thus the pipe holds it during the first read. */
        io_close(error_writer);
        *error = io_read_full_in_arena(memory, error_reader);
        io_close(error_reader);
    }
    return ((child.handle != NULL) && platform_child_wait(child, &status) && (status == TEST_CHILD_PASSES))
               ? text
               : string_make(NULL, 0);
}

static bool32 test_child_streams_check(void) {
    static char bytes[TEST_FILL_SIZE + KILOBYTES(64)];
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    string text;
    string error = string_make(NULL, 0);

    text = test_child_read(&memory, STRING_LITERAL("--streams"), NULL);
    CHECK(string_match(text, STRING_LITERAL("output\nerror\n")));
    text = test_child_read(&memory, STRING_LITERAL("--streams"), &error);
    CHECK(string_match(text, STRING_LITERAL("output\n")) && string_match(error, STRING_LITERAL("error\n")));
    text = test_child_read(&memory, STRING_LITERAL("--streams-exchanged"), &error);
    CHECK(string_match(text, STRING_LITERAL("error\n")) && string_match(error, STRING_LITERAL("output\n")));

    memory.used = 0;
    text = test_child_read(&memory, STRING_LITERAL("--fill"), NULL);
    CHECK(text.size == TEST_FILL_SIZE);
    return TRUE;
}

/* Writes to a child and reads its answer while the child runs, two times. The end of the input stops the child. */
static bool32 test_child_input_check(void) {
    static const string COPY[] = {STRING_INITIALIZER("--copy")};
    static const string TEXTS[] = {STRING_INITIALIZER("first\n"), STRING_INITIALIZER("second")};
    static char bytes[KILOBYTES(64)];
    platform_child_options options = platform_child_options_make();
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    io_file input_reader;
    io_file input_writer;
    io_file output_reader;
    io_file output_writer;
    platform_child child;
    i32 status = -1;

    CHECK(io_open_pipe(&input_reader, &input_writer) && io_open_pipe(&output_reader, &output_writer));
    options.input = input_reader.handle;
    options.output = output_writer.handle;
    child = platform_child_start_in_arena(&memory, test_path, string_list_make(COPY, 1), options);
    CHECK(io_close(input_reader) && io_close(output_writer) && (child.handle != NULL));
    for (usize index = 0; index < ARRAY_COUNT(TEXTS); index += 1) {
        u8 answer[16];

        CHECK(TEXTS[index].size <= sizeof(answer));
        CHECK(!io_is_ready(output_reader) && !io_wait_ready(output_reader, 20));
        CHECK(io_write(input_writer, TEXTS[index]) && io_wait_ready(output_reader, TEST_ANSWER_MILLISECONDS));
        CHECK(string_match(io_read_full(memory_make_span(answer, TEXTS[index].size), output_reader), TEXTS[index]));
    }
    CHECK(io_close(input_writer) && platform_child_wait(child, &status) && (status == TEST_CHILD_PASSES));
    CHECK(io_is_ready(output_reader) && (io_read(SPAN_FROM_ARRAY(bytes), output_reader).size == 0));
    return io_close(output_reader);
}

static bool32 test_child_closed_check(void) {
    static const string CLOSED[] = {STRING_INITIALIZER("--closed")};

    return test_child_run(string_list_make(CLOSED, 1)) == TEST_CHILD_PASSES;
}

#if PLATFORM_OS_WINDOWS
/* A program that runs gets a new path. A different program can then use the old path, and it cannot remove the first
 * one. */
static bool32 test_child_rename_check(void) {
    static const string WAIT[] = {STRING_INITIALIZER("--wait")};
    static u8 bytes[MEGABYTES(4)];
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    string file = string_concatenate_in_arena(&memory, test_path, STRING_LITERAL(".copy.exe"));
    string moved = string_concatenate_in_arena(&memory, test_path, STRING_LITERAL(".moved"));
    io_file reader = io_open(test_path, IO_FILE_MODE_READ);
    string program = io_read_full_in_arena(&memory, reader);
    platform_child child;
    platform_child_options options = platform_child_options_make();
    io_file wait_reader;
    io_file wait_writer;
    io_file writer;
    i32 status = -1;

    CHECK(io_close(reader) && (program.size > 0));
    writer = io_open(file, IO_FILE_MODE_WRITE);
    CHECK(io_write(writer, program) && io_close(writer));

    /* The child runs until its input ends. */
    CHECK(io_open_pipe(&wait_reader, &wait_writer));
    options.input = wait_reader.handle;
    child = platform_child_start_in_arena(&memory, file, string_list_make(WAIT, 1), options);
    CHECK(io_close(wait_reader) && (child.handle != NULL));

    CHECK(io_open(file, IO_FILE_MODE_WRITE).handle == NULL);
    CHECK(io_rename(file, moved));
    writer = io_open(file, IO_FILE_MODE_WRITE);
    CHECK(io_write(writer, program) && io_close(writer));
    error_code_set(ERROR_CODE_NONE);
    CHECK(!io_rename(file, moved) && (error_code_get() == ERROR_CODE_FILE_ACCESS_DENIED));
    CHECK(platform_get_path_kind(file) == PLATFORM_PATH_KIND_FILE);
    CHECK(!io_remove(moved));

    CHECK(io_close(wait_writer) && platform_child_wait(child, &status) && (status == TEST_CHILD_PASSES));
    CHECK(io_rename(file, moved) && io_remove(moved));
    return TRUE;
}
#endif

/* Starts this program in a terminal of its own, because an interruption goes to each program of a terminal. Gives the
 * exit status, or -1 on failure. */
static i32 test_interrupt_run(const char* line, string_list arguments) {
#if PLATFORM_OS_WINDOWS
    static WCHAR units[256];
    WCHAR path[PLATFORM_PATH_SIZE_MAX + 1];
    STARTUPINFOW startup;
    PROCESS_INFORMATION information;
    DWORD status = (DWORD)-1;

    UNUSED(arguments);
    memory_zero(&startup, sizeof(startup));
    startup.cb = sizeof(startup);
    if ((GetModuleFileNameW(NULL, path, ARRAY_COUNT(path)) == 0) ||
        (MultiByteToWideChar(CP_UTF8, 0, line, -1, units, ARRAY_COUNT(units)) == 0) ||
        !CreateProcessW(path, units, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &information)) {
        return -1;
    }
    WaitForSingleObject(information.hProcess, INFINITE);
    GetExitCodeProcess(information.hProcess, &status);
    CloseHandle(information.hThread);
    CloseHandle(information.hProcess);
    return (i32)status;
#else
    UNUSED(line);
    return test_child_run(arguments);
#endif
}

static bool32 test_interrupts_check(void) {
    static const string PLAIN[] = {STRING_INITIALIZER("--interrupt")};
    static const string IGNORED[] = {STRING_INITIALIZER("--ignore"), STRING_INITIALIZER("--interrupt")};
    static const string PARENT[] = {STRING_INITIALIZER("--ignore-parent")};

    CHECK(test_interrupt_run("child --interrupt", string_list_make(PLAIN, 1)) == TEST_INTERRUPTED_STATUS);
    CHECK(test_interrupt_run("child --ignore --interrupt", string_list_make(IGNORED, 2)) == TEST_CHILD_PASSES);
    CHECK(test_interrupt_run("child --ignore-parent", string_list_make(PARENT, 1)) == TEST_INTERRUPTED_STATUS);
    return TRUE;
}

#if PLATFORM_OS_WINDOWS
/*
 * Windows starts a batch file with its command interpreter, which reads the arguments with different rules. Thus a
 * batch file is not a program for the layer. Windows ignores spaces and periods at the end of a file name.
 */
static bool32 test_child_batch_check(void) {
    static const char* const BATCH[] = {"tool.bat", "TOOL.CMD", "dir/tool.Bat", "tool.cmd.", "tool.bat .. "};
    static const char* const OTHER[] = {"tool.bat.exe", "bat", "tool.bats", "cmd"};
    string_list none = string_list_make(NULL, 0);

    for (usize index = 0; index < ARRAY_COUNT(BATCH); index += 1) {
        string path = string_from_terminated(BATCH[index]);
        platform_child child;

        error_code_set(ERROR_CODE_NONE);
        CHECK(platform_child_start_size(path, none, platform_child_options_make()) == PLATFORM_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_SYSTEM_FAILED);
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), path, none, platform_child_options_make());
        CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SYSTEM_FAILED));
    }
    for (usize index = 0; index < ARRAY_COUNT(OTHER); index += 1) {
        CHECK(platform_child_start_size(string_from_terminated(OTHER[index]), none, platform_child_options_make()) !=
              PLATFORM_SIZE_INVALID);
    }
    return TRUE;
}
#endif

static string_list test_child_arguments;

static bool32 test_arguments_make_check(void) {
    string_list made;

    CHECK(test_child_arguments.size >= 1);
    error_code_set(ERROR_CODE_NONE);
    made = platform_make_process_arguments(-1, NULL);
    CHECK((made.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
#if PLATFORM_OS_WINDOWS
    /* Windows divides the command line of the process. */
    made = platform_make_process_arguments(0, NULL);
    CHECK(made.size == test_child_arguments.size);
    for (usize index = 0; index < made.size; index += 1) {
        CHECK(string_match(made.data[index], test_child_arguments.data[index]));
    }
#else
    {
        static const char* const TEXTS[] = {"tool", "a b", "", "\xC3\xA9"};

        made = platform_make_process_arguments(ARRAY_COUNT(TEXTS), TEXTS);
        CHECK(made.size == ARRAY_COUNT(TEXTS));
        for (usize index = 0; index < made.size; index += 1) {
            CHECK(string_match(made.data[index], string_from_terminated(TEXTS[index])));
        }
        error_code_set(ERROR_CODE_NONE);
        made = platform_make_process_arguments(1, NULL);
        CHECK((made.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
        error_code_set(ERROR_CODE_NONE);
        made = platform_make_process_arguments(PLATFORM_ARGUMENT_COUNT_MAX + 1, TEXTS);
        CHECK((made.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENTS_TOO_MANY));
    }
#endif
    return TRUE;
}

static test_function* const TESTS[] = {
    test_find_path_check,         test_find_search_check,          test_child_arguments_check,
    test_child_status_check,      test_child_failures_check,       test_arguments_make_check,
    test_find_arena_check,        test_child_arena_check,          test_child_overlap_check,
    test_child_variables_check,   test_child_options_fail_check,   test_child_streams_check,
    test_child_closed_check,      test_child_input_check,          test_interrupts_check,
    test_child_directory_check,   test_child_directory_fail_check, test_list_environment_check,
    test_list_destinations_check, test_find_directories_check,
#if PLATFORM_OS_WINDOWS
    test_child_batch_check,       test_child_rename_check,
#endif
};

/* ---------------------------------------------------------------------------------------------
 * Work of a child
 * ------------------------------------------------------------------------------------------ */

static i32 test_child_examine(string_list args) {
    if (args.size != (ARRAY_COUNT(TEST_CHILD_ARGUMENTS) + 1)) {
        return TEST_CHILD_FAILS;
    }
    for (usize index = 0; index < ARRAY_COUNT(TEST_CHILD_ARGUMENTS); index += 1) {
        if (!string_match(args.data[index + 1], TEST_CHILD_ARGUMENTS[index])) {
            return TEST_CHILD_FAILS;
        }
    }
    return TEST_CHILD_PASSES;
}

/* Compares a variable of the environment with its value, or with `--absent`. */
static i32 test_child_variables_examine(string name, string expected) {
    static char bytes[KILOBYTES(4)];
    string value = platform_get_environment(SPAN_FROM_ARRAY(bytes), name);
    bool32 passes = string_match(expected, STRING_LITERAL("--absent"))
                        ? ((value.data == NULL) && (error_code_get() == ERROR_CODE_VARIABLE_NOT_FOUND))
                        : ((value.data != NULL) && string_match(value, expected));

    return passes ? TEST_CHILD_PASSES : TEST_CHILD_FAILS;
}

/* Compares the list of the environment with the variables that the parent gave. Each item must agree with the value
 * that `platform_get_environment` gives. */
static i32 test_child_list_examine(string_list expected) {
    static char value[KILOBYTES(64)];
    arena memory = arena_make(SPAN_FROM_ARRAY(test_memory.bytes));
    string_list list = platform_list_environment_in_arena(&memory);
    usize found = 0;

    for (usize index = 0; index < list.size; index += 1) {
        string name;
        string text;
        bool32 has_value = string_cut(list.data[index], STRING_LITERAL("="), &name, &text);

        for (usize other = 0; other < expected.size; other += 1) {
            found += string_match(list.data[index], expected.data[other]) ? 1u : 0u;
        }
        if (!has_value || !string_match(platform_get_environment(SPAN_FROM_ARRAY(value), name), text)) {
            return TEST_CHILD_FAILS;
        }
    }
    return (found == expected.size) ? TEST_CHILD_PASSES : TEST_CHILD_FAILS;
}

/* Looks for a program in the directories of PATH. */
static i32 test_child_find_examine(string name, string expected) {
    static char bytes[PLATFORM_PATH_SIZE_MAX];
    string found = platform_find_program(SPAN_FROM_ARRAY(bytes), name);

    return ((found.data != NULL) == string_match(expected, STRING_LITERAL("found"))) ? TEST_CHILD_PASSES
                                                                                     : TEST_CHILD_FAILS;
}

/* Starts this program again: its path is only its name, and its directory is the one above the working directory. */
static i32 test_child_directory_relative(void) {
    static char bytes[PLATFORM_PATH_SIZE_MAX];
    string directory = platform_get_working_directory(SPAN_FROM_ARRAY(bytes));
    usize name = string_find_last(test_path, STRING_LITERAL("/")) + 1;

    directory = string_slice(directory, 0, string_find_last(directory, STRING_LITERAL("/")));
    return test_child_run_in(string_slice(test_path, name, test_path.size), STRING_LITERAL(".."), directory, FALSE);
}

static i32 test_child_streams_write(void) {
    return (io_write(io_get_stream(IO_STREAM_OUTPUT), STRING_LITERAL("output\n")) &&
            io_write(io_get_stream(IO_STREAM_ERROR), STRING_LITERAL("error\n")))
               ? TEST_CHILD_PASSES
               : TEST_CHILD_FAILS;
}

/* Starts a child that writes to the streams of this program in the other sequence. */
static i32 test_child_streams_exchange(void) {
    static const string STREAMS[] = {STRING_INITIALIZER("--streams")};
    platform_child_options options = platform_child_options_make();

    options.output = io_get_stream(IO_STREAM_ERROR).handle;
    options.error = io_get_stream(IO_STREAM_OUTPUT).handle;
    return test_child_run_with(string_list_make(STREAMS, 1), options);
}

static i32 test_child_fill(void) {
    static char bytes[TEST_FILL_SIZE];

    return io_print(string_make(bytes, sizeof(bytes))) ? TEST_CHILD_PASSES : TEST_CHILD_FAILS;
}

/* Reads the input to its end. */
static i32 test_child_input_wait(void) {
    char bytes[16];
    string part;

    do {
        part = io_scan(SPAN_FROM_ARRAY(bytes));
    } while (part.size > 0);
    return TEST_CHILD_PASSES;
}

/* Writes the bytes of each read, to the end of the input. */
static i32 test_child_input_copy(void) {
    char bytes[16];
    string part;

    do {
        part = io_scan(SPAN_FROM_ARRAY(bytes));
        if (!io_print(part)) {
            return TEST_CHILD_FAILS;
        }
    } while (part.size > 0);
    return TEST_CHILD_PASSES;
}

/* Starts a child that writes, and compares its output. The input can be a file with a `NULL` handle. */
static bool32 test_child_output_is(string work, io_file input, string expected) {
    static char bytes[KILOBYTES(64)];
    platform_child_options options = platform_child_options_make();
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    io_file reader;
    io_file writer;
    platform_child child;
    string text;
    i32 status = -1;

    CHECK(io_open_pipe(&reader, &writer));
    options.input = input.handle;
    options.output = writer.handle;
    child = platform_child_start_in_arena(&memory, test_path, string_list_make(&work, 1), options);
    CHECK(io_close(writer) && (child.handle != NULL));
    text = io_read_full_in_arena(&memory, reader);
    CHECK(io_close(reader) && platform_child_wait(child, &status));
    return string_match(text, expected);
}

/* Tells if the start of a path that no file has gives its error code. The output can be a file with a `NULL` handle. */
static bool32 test_child_is_absent(io_file output) {
    static char bytes[KILOBYTES(64)];
    platform_child_options options = platform_child_options_make();
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    platform_child child;

    options.output = output.handle;
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start_in_arena(&memory, STRING_LITERAL("missing"), string_list_make(NULL, 0), options);
    return (child.handle == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND);
}

/*
 * Closes the standard streams one after the other, as a service can start with closed streams. On Linux, the next pipe
 * then has the number of a stream. Each start must have the result that it has with open streams.
 */
static bool32 test_child_streams_close(void) {
    const io_file none = {NULL};
    io_file early_reader;
    io_file early_writer;
    io_file reader;
    io_file writer;

    /* A pipe whose numbers are not those of a stream. */
    CHECK(io_open_pipe(&early_reader, &early_writer));
    for (u32 stream = 0; stream < 3; stream += 1) {
        CHECK(io_close(io_get_stream((io_stream)stream)));
        CHECK(test_child_is_absent(none) && test_child_is_absent(early_writer));
        CHECK(io_open_pipe(&reader, &writer) && test_child_is_absent(writer));
        CHECK(io_write(writer, STRING_LITERAL("closed")) && io_close(writer));
        CHECK(test_child_output_is(STRING_LITERAL("--copy"), reader, STRING_LITERAL("closed")) && io_close(reader));
        CHECK(test_child_output_is(STRING_LITERAL("--print"), none, STRING_LITERAL("the child writes this line\n")));
    }
    return io_close(early_reader) && io_close(early_writer);
}

#if PLATFORM_OS_WINDOWS
static HANDLE test_interrupt_event;

/* Tells that an interruption came, and lets the next function of the process use it. */
static BOOL WINAPI test_interrupt_note(DWORD event) {
    UNUSED(event);
    SetEvent(test_interrupt_event);
    return FALSE;
}
#endif

/*
 * Sends each interruption of a terminal to this program. With `ignored`, the program must go on after them. Else it
 * must stop here.
 */
static i32 test_child_interrupt(bool32 ignored) {
#if PLATFORM_OS_WINDOWS
    static const DWORD EVENTS[] = {CTRL_C_EVENT, CTRL_BREAK_EVENT};

    /* A process inherits the state in which Ctrl+C has no effect. Thus the test takes it away first. */
    SetConsoleCtrlHandler(NULL, FALSE);
    test_interrupt_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    SetConsoleCtrlHandler(test_interrupt_note, TRUE);
    for (usize index = 0; index < ARRAY_COUNT(EVENTS); index += 1) {
        if (!GenerateConsoleCtrlEvent(EVENTS[index], 0) ||
            (WaitForSingleObject(test_interrupt_event, 30000) != WAIT_OBJECT_0)) {
            return TEST_CHILD_FAILS;
        }
    }
    /* The function that stops a program runs after the one of this test. A system with much work can start it late. */
    Sleep(ignored ? TEST_IGNORED_MILLISECONDS : TEST_ANSWER_MILLISECONDS);
    return TEST_CHILD_PASSES;
#else
    static const string SCRIPT[] = {STRING_INITIALIZER("-c"), STRING_INITIALIZER("kill -INT $PPID; kill -QUIT $PPID")};
    static char bytes[KILOBYTES(64)];
    arena memory = arena_make(SPAN_FROM_ARRAY(bytes));
    string shell = platform_find_program_in_arena(&memory, STRING_LITERAL("sh"));
    platform_child child =
        platform_child_start_in_arena(&memory, shell, string_list_make(SCRIPT, 2), platform_child_options_make());
    i32 status = -1;

    UNUSED(ignored);
    return ((child.handle != NULL) && platform_child_wait(child, &status) && (status == 0)) ? TEST_CHILD_PASSES
                                                                                            : TEST_CHILD_FAILS;
#endif
}

/* Gives the exit status of a child that interrupts the terminal. Only this program ignores the interruptions. */
static i32 test_child_interrupt_parent(void) {
    static const string INTERRUPT[] = {STRING_INITIALIZER("--interrupt")};
    platform_child child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path,
                                                string_list_make(INTERRUPT, 1), platform_child_options_make());
    i32 status = -1;

    if ((child.handle == NULL) || !platform_process_ignore_interrupts() || !platform_child_wait(child, &status)) {
        return -1;
    }
    return status;
}

/* Does the work of a child that needs the path of the program. Gives `FALSE` if the argument names a different work. */
static bool32 test_child_work(string_list args, i32* status) {
    string work = args.data[1];

    if (string_match(work, STRING_LITERAL("--variables")) && (args.size == 4)) {
        *status = test_child_variables_examine(args.data[2], args.data[3]);
    } else if (string_match(work, STRING_LITERAL("--directory")) && (args.size == 5)) {
        static char bytes[PLATFORM_PATH_SIZE_MAX];
        string directory = platform_get_working_directory(SPAN_FROM_ARRAY(bytes));

        *status = string_match(directory, args.data[2]) ? test_child_variables_examine(args.data[3], args.data[4])
                                                        : TEST_CHILD_FAILS;
    } else if (string_match(work, STRING_LITERAL("--list"))) {
        *status = test_child_list_examine(string_list_make(args.data + 2, args.size - 2u));
    } else if (string_match(work, STRING_LITERAL("--find")) && (args.size == 4)) {
        *status = test_child_find_examine(args.data[2], args.data[3]);
    } else if (string_match(work, STRING_LITERAL("--directory-relative"))) {
        *status = test_child_directory_relative();
    } else if (string_match(work, STRING_LITERAL("--streams"))) {
        *status = test_child_streams_write();
    } else if (string_match(work, STRING_LITERAL("--streams-exchanged"))) {
        *status = test_child_streams_exchange();
    } else if (string_match(work, STRING_LITERAL("--fill"))) {
        *status = test_child_fill();
    } else if (string_match(work, STRING_LITERAL("--wait"))) {
        *status = test_child_input_wait();
    } else if (string_match(work, STRING_LITERAL("--copy"))) {
        *status = test_child_input_copy();
    } else if (string_match(work, STRING_LITERAL("--closed"))) {
        *status = test_child_streams_close() ? TEST_CHILD_PASSES : TEST_CHILD_FAILS;
    } else if (string_match(work, STRING_LITERAL("--interrupt"))) {
        *status = test_child_interrupt(FALSE);
    } else if (string_match(work, STRING_LITERAL("--ignore"))) {
        *status = platform_process_ignore_interrupts() ? test_child_interrupt(TRUE) : TEST_CHILD_FAILS;
    } else if (string_match(work, STRING_LITERAL("--ignore-parent"))) {
        *status = test_child_interrupt_parent();
    } else {
        return FALSE;
    }
    return TRUE;
}

i32 main(string_list args) {
    static const string PRINT[] = {{"--print", 7}};
    i32 status = 0;

    if (args.data == NULL) {
        return PLATFORM_EXIT_ARGUMENTS_REFUSED;
    }
    test_child_arguments = args;
    if (args.size > 1) {
        string work = args.data[1];

        if (string_match(work, STRING_LITERAL("--child"))) {
            return test_child_examine(args);
        }
        if (string_match(work, STRING_LITERAL("--exit"))) {
            return TEST_EXIT_STATUS;
        }
        if (string_match(work, STRING_LITERAL("--print"))) {
            return io_print(STRING_LITERAL("the child writes this line\n")) ? 0 : 1;
        }
    }
    test_path = platform_get_process_path(SPAN_FROM_ARRAY(test_path_bytes));
    if (test_path.data == NULL) {
        return (i32)ARRAY_COUNT(TESTS) + 1;
    }
    if ((args.size > 1) && test_child_work(args, &status)) {
        return status;
    }
    if ((args.size > 1) && string_match(args.data[1], STRING_LITERAL("--print-child"))) {
        return test_child_run(string_list_make(PRINT, 1));
    }
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
