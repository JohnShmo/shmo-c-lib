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
 */

#include "arena_check.h"
#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_EXIT_STATUS 42
#define TEST_CHILD_PASSES 7
#define TEST_CHILD_FAILS 9

/* The arguments that the child examines. They need the quotation rules of Windows. */
static const string TEST_CHILD_ARGUMENTS[] = {
    {"--child", 7}, {"a b", 3},      {"", 0},          {"q\"x", 3}, {"back\\\\", 6},
    {"\\\"", 2},    {"\xC3\xA9", 2}, {"tab\there", 8}, {"-o", 2},   {"\xF0\x9F\x98\x80", 4},
};

/* A destination that starts at an address that a pointer permits. */
typedef union test_block {
    void* pointers[1024];
    char bytes[1024 * sizeof(void*)];
} test_block;

static test_block test_memory;

/* The path of this program. `main` sets it. */
static char test_path_bytes[PLATFORM_PATH_SIZE_MAX];
static string test_path;

/* Starts this program with the arguments, and gives the exit status, or -1 on failure. */
static i32 test_child_run(string_list arguments) {
    platform_child child;
    i32 status = -1;
    usize size = platform_child_start_size(test_path, arguments);

    if ((size == PLATFORM_SIZE_INVALID) || (size > sizeof(test_memory))) {
        return -1;
    }
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), test_path, arguments);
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
    platform_child child = platform_child_start_in_arena(memory, test_path, arguments);
    i32 status = -1;

    return ((child.handle != NULL) && platform_child_wait(child, &status)) ? status : -1;
}

static bool32 test_child_start_fails(arena* memory, string path, string_list arguments, error_code code) {
    usize used = (memory != NULL) ? memory->used : 0;

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_in_arena(memory, path, arguments).handle == NULL);
    CHECK(error_code_get() == code);
    return (memory == NULL) || (memory->used == used);
}

static bool32 test_child_arena_check(void) {
    static const usize STARTS[] = {0, 1, 24};
    static const string ZERO[] = {{"a\0b", 3}};
    string_list arguments = string_list_make(TEST_CHILD_ARGUMENTS, ARRAY_COUNT(TEST_CHILD_ARGUMENTS));
    string_list none = string_list_make(NULL, 0);
    usize size = platform_child_start_size(test_path, arguments);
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
                child = platform_child_start(destination, path, arguments);
                CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_OVERLAP));
            } else {
                child = platform_child_start_in_arena(&memory, path, arguments);
                CHECK((child.handle != NULL) && platform_child_wait(child, &status) && (status == TEST_EXIT_STATUS));
                child = platform_child_start(destination, path, arguments);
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
    usize size = platform_child_start_size(test_path, none);
    platform_child child;
    i32 status = 0;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= sizeof(test_memory)));

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_size(test_path, string_list_make(ZERO, 1)) == PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_size(test_path, string_list_make(NULL, 1)) == PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(NULL, size), test_path, none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(test_memory.bytes, size - 1), test_path, none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_make_span(test_memory.bytes + 1, size), test_path, none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_MISALIGNED));

    /* A file that does not exist, and a directory. */
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), STRING_LITERAL("missing/directory/tool"), none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), STRING_LITERAL("."), none);
    CHECK((child.handle == NULL) && (error_code_get() != ERROR_CODE_NONE));

    error_code_set(ERROR_CODE_NONE);
    child.handle = NULL;
    CHECK(!platform_child_wait(child, &status) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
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
        CHECK(platform_child_start_size(path, none) == PLATFORM_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_SYSTEM_FAILED);
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(test_memory.bytes), path, none);
        CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SYSTEM_FAILED));
    }
    for (usize index = 0; index < ARRAY_COUNT(OTHER); index += 1) {
        CHECK(platform_child_start_size(string_from_terminated(OTHER[index]), none) != PLATFORM_SIZE_INVALID);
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
    test_find_path_check,    test_find_search_check,    test_child_arguments_check,
    test_child_status_check, test_child_failures_check, test_arguments_make_check,
    test_find_arena_check,   test_child_arena_check,    test_child_overlap_check,
#if PLATFORM_OS_WINDOWS
    test_child_batch_check,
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

i32 main(string_list args) {
    static const string PRINT[] = {{"--print", 7}};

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
    if ((args.size > 1) && string_match(args.data[1], STRING_LITERAL("--print-child"))) {
        return test_child_run(string_list_make(PRINT, 1));
    }
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
