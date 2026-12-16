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

#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_EXIT_STATUS 42
#define TEST_CHILD_PASSES 7
#define TEST_CHILD_FAILS 9

/* The arguments that the child examines. They need the quotation rules of Windows. */
static const String TEST_CHILD_ARGUMENTS[] = {
    {"--child", 7}, {"a b", 3},      {"", 0},          {"q\"x", 3}, {"back\\\\", 6},
    {"\\\"", 2},    {"\xC3\xA9", 2}, {"tab\there", 8}, {"-o", 2},   {"\xF0\x9F\x98\x80", 4},
};

/* A destination that starts at an address that a pointer permits. */
typedef union TestBlock {
    void* pointers[1024];
    char bytes[1024 * sizeof(void*)];
} TestBlock;

static TestBlock testBlock;

/* The path of this program. `main` sets it. */
static char testPathBytes[PLATFORM_PATH_SIZE_MAX];
static String testPath;

/* Starts this program with the arguments, and gives the exit status, or -1 on failure. */
static i32 test_child_run(StringList arguments) {
    PlatformChild child;
    i32 status = -1;
    usize size = platform_child_start_size(testPath, arguments);

    if ((size == PLATFORM_SIZE_INVALID) || (size > sizeof(testBlock))) {
        return -1;
    }
    child = platform_child_start(SPAN_FROM_ARRAY(testBlock.bytes), testPath, arguments);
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
    String found;

    CHECK(platform_program_find_size(testPath) == testPath.size);
    found = platform_program_find(SPAN_FROM_ARRAY(bytes), testPath);
    CHECK(string_match(found, testPath));

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_program_find_size(STRING_LITERAL("missing/directory/tool")) == PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_FILE_NOT_FOUND);
    error_code_set(ERROR_CODE_NONE);
    found = platform_program_find(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("missing/directory/tool"));
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));

    error_code_set(ERROR_CODE_NONE);
    found = platform_program_find(memory_span_make(NULL, sizeof(bytes)), testPath);
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    found = platform_program_find(memory_span_make(bytes, testPath.size - 1), testPath);
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    found = platform_program_find(SPAN_FROM_ARRAY(bytes), STRING_LITERAL(""));
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_PATH_INVALID));
    return TRUE;
}

/* A program that each system has in a directory of PATH. */
static bool32 test_find_search_check(void) {
    static char bytes[PLATFORM_PATH_SIZE_MAX];
    String found;

#if PLATFORM_OS_WINDOWS
    found = platform_program_find(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("cmd"));
    CHECK(found.data != NULL);
    CHECK(string_ends_with(found, STRING_LITERAL("/cmd.exe")) || string_ends_with(found, STRING_LITERAL("/CMD.EXE")));
#else
    found = platform_program_find(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("sh"));
    CHECK(found.data != NULL);
    CHECK(string_ends_with(found, STRING_LITERAL("/sh")));
#endif

    error_code_set(ERROR_CODE_NONE);
    found = platform_program_find(SPAN_FROM_ARRAY(bytes), STRING_LITERAL("shmo-no-such-program"));
    CHECK((found.data == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));
    return TRUE;
}

static bool32 test_child_arguments_check(void) {
    CHECK(test_child_run(string_list_make(TEST_CHILD_ARGUMENTS, ARRAY_COUNT(TEST_CHILD_ARGUMENTS))) ==
          TEST_CHILD_PASSES);
    return TRUE;
}

static bool32 test_child_status_check(void) {
    static const String exitArguments[] = {{"--exit", 6}};

    CHECK(test_child_run(string_list_make(exitArguments, 1)) == TEST_EXIT_STATUS);
    return TRUE;
}

static bool32 test_child_failures_check(void) {
    static const String zero[] = {{"a\0b", 3}};
    StringList none = string_list_make(NULL, 0);
    usize size = platform_child_start_size(testPath, none);
    PlatformChild child;
    i32 status = 0;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= sizeof(testBlock)));

    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_size(testPath, string_list_make(zero, 1)) == PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);
    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_child_start_size(testPath, string_list_make(NULL, 1)) == PLATFORM_SIZE_INVALID);
    CHECK(error_code_get() == ERROR_CODE_ARGUMENT_INVALID);

    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_span_make(NULL, size), testPath, none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_span_make(testBlock.bytes, size - 1), testPath, none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_TOO_SMALL));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(memory_span_make(testBlock.bytes + 1, size), testPath, none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SPAN_MISALIGNED));

    /* A file that does not exist, and a directory. */
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(testBlock.bytes), STRING_LITERAL("missing/directory/tool"), none);
    CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));
    error_code_set(ERROR_CODE_NONE);
    child = platform_child_start(SPAN_FROM_ARRAY(testBlock.bytes), STRING_LITERAL("."), none);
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
    StringList none = string_list_make(NULL, 0);

    for (usize index = 0; index < ARRAY_COUNT(BATCH); index += 1) {
        String path = string_from_terminated(BATCH[index]);
        PlatformChild child;

        error_code_set(ERROR_CODE_NONE);
        CHECK(platform_child_start_size(path, none) == PLATFORM_SIZE_INVALID);
        CHECK(error_code_get() == ERROR_CODE_SYSTEM_FAILED);
        error_code_set(ERROR_CODE_NONE);
        child = platform_child_start(SPAN_FROM_ARRAY(testBlock.bytes), path, none);
        CHECK((child.handle == NULL) && (error_code_get() == ERROR_CODE_SYSTEM_FAILED));
    }
    for (usize index = 0; index < ARRAY_COUNT(OTHER); index += 1) {
        CHECK(platform_child_start_size(string_from_terminated(OTHER[index]), none) != PLATFORM_SIZE_INVALID);
    }
    return TRUE;
}
#endif

static StringList testArguments;

static bool32 test_arguments_make_check(void) {
    StringList made;

    CHECK(testArguments.size >= 1);
    error_code_set(ERROR_CODE_NONE);
    made = platform_process_arguments_make(-1, NULL);
    CHECK((made.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
#if PLATFORM_OS_WINDOWS
    /* Windows divides the command line of the process. */
    made = platform_process_arguments_make(0, NULL);
    CHECK(made.size == testArguments.size);
    for (usize index = 0; index < made.size; index += 1) {
        CHECK(string_match(made.data[index], testArguments.data[index]));
    }
#else
    {
        static const char* const texts[] = {"tool", "a b", "", "\xC3\xA9"};

        made = platform_process_arguments_make(ARRAY_COUNT(texts), texts);
        CHECK(made.size == ARRAY_COUNT(texts));
        for (usize index = 0; index < made.size; index += 1) {
            CHECK(string_match(made.data[index], string_from_terminated(texts[index])));
        }
        error_code_set(ERROR_CODE_NONE);
        made = platform_process_arguments_make(1, NULL);
        CHECK((made.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENT_INVALID));
        error_code_set(ERROR_CODE_NONE);
        made = platform_process_arguments_make(PLATFORM_ARGUMENT_COUNT_MAX + 1, texts);
        CHECK((made.data == NULL) && (error_code_get() == ERROR_CODE_ARGUMENTS_TOO_MANY));
    }
#endif
    return TRUE;
}

static TestFunction* const TESTS[] = {
    test_find_path_check,    test_find_search_check,    test_child_arguments_check,
    test_child_status_check, test_child_failures_check, test_arguments_make_check,
#if PLATFORM_OS_WINDOWS
    test_child_batch_check,
#endif
};

/* ---------------------------------------------------------------------------------------------
 * Work of a child
 * ------------------------------------------------------------------------------------------ */

static i32 test_child_examine(StringList args) {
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

i32 main(StringList args) {
    static const String print[] = {{"--print", 7}};

    if (args.data == NULL) {
        return PLATFORM_EXIT_ARGUMENTS_REFUSED;
    }
    testArguments = args;
    if (args.size > 1) {
        String work = args.data[1];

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
    testPath = platform_process_path_get(SPAN_FROM_ARRAY(testPathBytes));
    if (testPath.data == NULL) {
        return (i32)ARRAY_COUNT(TESTS) + 1;
    }
    if ((args.size > 1) && string_match(args.data[1], STRING_LITERAL("--print-child"))) {
        return test_child_run(string_list_make(print, 1));
    }
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
