/**
 * @file
 * Tests of the files, streams, memory, directories, and process functions of the platform layer,
 * and of the functions of file_io.h.
 *
 * The script platform_run.cmake starts this program in a new working directory. Each path of a
 * test is relative to that directory. Thus the same tests run on Windows and, through WSL, on
 * Linux. The first argument selects the tests.
 *
 * With no argument, the program does the tests of the functions. The script first makes the
 * directory `fixture` for them.
 *
 * With `--streams`, the program writes known bytes to the standard output and error streams.
 *
 * With `--input`, the program reads the standard input stream in small parts with `io_scan`.
 * Then it writes the number of bytes, a colon, and the bytes with `io_print`.
 *
 * With `--pipe`, the script gives the standard input stream through a pipe. The program reads it to its end with
 * `io_read_full_in_arena`, and writes the bytes to the standard output stream.
 *
 * With `--names`, the program reads a file that the script made. Then it writes a file that
 * the script reads.
 *
 * With `--environment`, the program compares the value of a variable that the script set.
 *
 * The exit status is zero if all tests pass. If a test of the functions fails, the exit status
 * is the position of that test in `TESTS`. The first test has the position 1.
 */

#include "shmo/platform.h"

#include "arena_check.h"
#include "shmo/arena.h"
#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"
#include "test.h"

#define TEST_LARGE_SIZE MEGABYTES(1)
#define TEST_GUARD 0x5A
#define TEST_NAME_COUNT 6
#define TEST_MEMORY_CYCLES 1000

/* The size of a large reserved block. A 32-bit process has too few free addresses for the
 * 64-bit size. */
#if PLATFORM_POINTER_BITS == 64
#define TEST_RESERVED_SIZE GIGABYTES(16)
#else
#define TEST_RESERVED_SIZE MEGABYTES(256)
#endif

/* The exit status of a mode that is not the test of the functions and that fails. */
#define TEST_MODE_FAILED 100

/* The time of the mode `--wait`. It is longer than one second, because the script counts seconds. */
#define TEST_WAIT_MILLISECONDS 1200

/* The bytes of the file that the tests write and read. */
static u8 test_source[TEST_LARGE_SIZE + 1];

/* The destination of each read. */
static u8 test_destination_bytes[TEST_LARGE_SIZE + 16];

/* The name of a file in the test of the names. The characters have 2, 3, and 4 bytes in UTF-8. */
#define TEST_NAME_CHARACTERS "\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80"

/* ---------------------------------------------------------------------------------------------
 * Common operations
 * ------------------------------------------------------------------------------------------ */

static span test_destination(usize size) { return memory_make_span(test_destination_bytes, size); }

static void test_destination_guard(void) {
    memory_fill(test_destination_bytes, TEST_GUARD, sizeof(test_destination_bytes));
}

static bool32 test_destination_is_guard(void) {
    for (usize index = 0; index < sizeof(test_destination_bytes); index += 1) {
        if (test_destination_bytes[index] != TEST_GUARD) {
            return FALSE;
        }
    }
    return TRUE;
}

static void test_source_fill(usize size) {
    u32 state = 0x2545F491u;

    for (usize index = 0; index < size; index += 1) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        test_source[index] = (u8)state;
    }
}

static bool32 test_file_write(string path, string bytes) {
    io_file file = io_open(path, IO_FILE_MODE_WRITE);

    if (file.handle == NULL) {
        return FALSE;
    }
    if (!io_write(file, bytes)) {
        io_close(file);
        return FALSE;
    }
    return io_close(file);
}

/* Reads a full file into the destination of the tests. Gives a `string` that has `NULL` data on failure. */
static string test_file_read(string path) {
    io_file file = io_open(path, IO_FILE_MODE_READ);
    string bytes;

    if (file.handle == NULL) {
        return string_make(NULL, 0);
    }
    bytes = io_read(test_destination(sizeof(test_destination_bytes)), file);
    io_close(file);
    return bytes;
}

static bool32 test_failure_is(bool32 failed, error_code code) {
    bool32 result = failed && (error_code_get() == code);

    error_code_set(ERROR_CODE_NONE);
    return result;
}

static bool32 test_open_fails(string path, io_file_mode mode, error_code code) {
    io_file file = io_open(path, mode);

    return test_failure_is(file.handle == NULL, code);
}

/* ---------------------------------------------------------------------------------------------
 * Files
 * ------------------------------------------------------------------------------------------ */

/* Writes and reads files of different sizes. */
static bool32 test_files_sizes(void) {
    static const usize SIZES[] = {0, 1, 4095, 4096, 4097, TEST_LARGE_SIZE};
    string path = STRING_LITERAL("data.bin");

    for (usize index = 0; index < ARRAY_COUNT(SIZES); index += 1) {
        usize size = SIZES[index];
        io_file file;
        string bytes;

        test_source_fill(size);
        CHECK(test_file_write(path, string_make((const char*)test_source, size)));

        file = io_open(path, IO_FILE_MODE_READ);
        CHECK(file.handle != NULL);
        CHECK(io_read_size(file) == size);
        bytes = io_read(test_destination(size + 1), file);
        CHECK((bytes.data == (const char*)test_destination_bytes) && (bytes.size == size));
        CHECK(memory_match(bytes.data, test_source, size));
        CHECK(io_read_size(file) == 0);

        /* At the end, the result is empty and has the data of the destination. */
        bytes = io_read(test_destination(16), file);
        CHECK((bytes.data == (const char*)test_destination_bytes) && (bytes.size == 0));
        CHECK(io_close(file));
    }
    CHECK(io_remove(path));
    return TRUE;
}

/* Reads a whole file with one call. */
static bool32 test_files_full(void) {
    string path = STRING_LITERAL("full.bin");
    usize size = 70000;
    io_file file;
    string bytes;

    test_source_fill(size);
    CHECK(test_file_write(path, string_make((const char*)test_source, size)));
    file = io_open(path, IO_FILE_MODE_READ);
    CHECK(file.handle != NULL);
    bytes = io_read_full(test_destination(size - 10), file);
    CHECK((bytes.data == (const char*)test_destination_bytes) && (bytes.size == size - 10));
    bytes = io_read_full(test_destination(100), file);
    CHECK((bytes.data == (const char*)test_destination_bytes) && (bytes.size == 10));
    CHECK(memory_match(bytes.data, test_source + size - 10, 10));
    bytes = io_read_full(test_destination(100), file);
    CHECK((bytes.data == (const char*)test_destination_bytes) && (bytes.size == 0));
    CHECK(test_failure_is(io_read_full(memory_make_span(NULL, 4), file).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(io_close(file));
    CHECK(io_remove(path));
    return TRUE;
}

/* A file, and the bytes from a position to its end. */
typedef struct test_file_part {
    string path;
    usize position;
    usize size;
} test_file_part;

/* Opens the file, goes to the position, and reads the other bytes into the arena. */
static bool32 test_read_full_call(arena* memory, const void* input, span* result) {
    const test_file_part* part = (const test_file_part*)input;
    io_file file = io_open(part->path, IO_FILE_MODE_READ);
    string bytes;

    CHECK(file.handle != NULL);
    CHECK((part->position == 0) || (io_read_full(test_destination(part->position), file).size == part->position));
    bytes = io_read_full_in_arena(memory, file);
    *result = memory_make_span((void*)bytes.data, bytes.size);
    if (bytes.data != NULL) {
        CHECK(bytes.size == part->size);
        CHECK((bytes.size == 0) || memory_match(bytes.data, test_source + part->position, bytes.size));
        /* The file is at its end. */
        CHECK(io_read_size(file) == 0);
    }
    return io_close(file);
}

static bool32 test_files_full_arena(void) {
    static const usize SIZES[] = {0, 1, 4096, TEST_ARENA_RESULT_MAX};
    string path = STRING_LITERAL("arena.bin");
    test_file_part part;
    io_file file;
    arena memory;

    test_source_fill(TEST_LARGE_SIZE);
    part.path = path;
    for (usize index = 0; index < ARRAY_COUNT(SIZES); index += 1) {
        CHECK(test_file_write(path, string_make((const char*)test_source, SIZES[index])));
        for (usize position = 0; position <= SIZES[index]; position += (SIZES[index] / 2) + 1) {
            part.position = position;
            part.size = SIZES[index] - position;
            CHECK(test_arena_check(test_read_full_call, &part, part.size, 1));
        }
    }

    /* A file that is larger than one read, in an arena with exactly its size. */
    CHECK(test_file_write(path, string_make((const char*)test_source, TEST_LARGE_SIZE)));
    memory = arena_make(memory_make_span(test_destination_bytes, TEST_LARGE_SIZE));
    file = io_open(path, IO_FILE_MODE_READ);
    CHECK(file.handle != NULL);
    CHECK(io_read_full_in_arena(&memory, file).size == TEST_LARGE_SIZE);
    CHECK(memory_match(test_destination_bytes, test_source, TEST_LARGE_SIZE));
    CHECK(io_close(file));

    /* A handle that is not correct, and a file that is open for writes only. */
    file.handle = NULL;
    memory = arena_make(memory_make_span(test_destination_bytes, 64));
    CHECK(test_failure_is(io_read_full_in_arena(&memory, file).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    file = io_open(path, IO_FILE_MODE_WRITE);
    CHECK(file.handle != NULL);
    CHECK(io_read_full_in_arena(&memory, file).data == NULL);
    CHECK((error_code_get() != ERROR_CODE_NONE) && (memory.used == 0));
    error_code_set(ERROR_CODE_NONE);
    CHECK(io_close(file));
    CHECK(io_remove(path));

#if PLATFORM_OS_LINUX
    /* The system makes the text of this file during the read, and it does not give the size of the text. */
    file = io_open(STRING_LITERAL("/proc/self/maps"), IO_FILE_MODE_READ);
    if (file.handle != NULL) {
        string bytes;

        memory = arena_make(SPAN_FROM_ARRAY(test_destination_bytes));
        bytes = io_read_full_in_arena(&memory, file);
        CHECK((bytes.size > 0) && (memory.used == bytes.size));
        CHECK(string_find(bytes, STRING_LITERAL("shmo_platform_test")) != STRING_INDEX_NONE);
        CHECK(io_close(file));
    }
    error_code_set(ERROR_CODE_NONE);
#endif
    return TRUE;
}

/* Reads a file in parts with a small destination. */
static bool32 test_files_parts(void) {
    string path = STRING_LITERAL("parts.bin");
    usize size = 10000;
    usize total = 0;
    io_file file;
    string bytes;

    test_source_fill(size);
    CHECK(test_file_write(path, string_make((const char*)test_source, size)));
    file = io_open(path, IO_FILE_MODE_READ);
    CHECK(file.handle != NULL);

    bytes = io_read(test_destination(100), file);
    CHECK(bytes.size == 100);
    total = 100;
    CHECK(io_read_size(file) == size - total);

    while (TRUE) {
        bytes = io_read(memory_make_span(test_destination_bytes + total, 3000), file);
        CHECK(bytes.data == (const char*)test_destination_bytes + total);
        total += bytes.size;
        if (bytes.size < 3000) {
            break;
        }
    }
    CHECK(total == size);
    CHECK(memory_match(test_destination_bytes, test_source, size));
    CHECK(io_close(file));
    CHECK(io_remove(path));
    return TRUE;
}

/* A second write removes the bytes of the first. A write of no bytes succeeds. */
static bool32 test_files_rewrite(void) {
    string path = STRING_LITERAL("rewrite.txt");
    io_file file;
    string bytes;

    CHECK(test_file_write(path, STRING_LITERAL("the first text has more bytes")));
    CHECK(test_file_write(path, STRING_LITERAL("two")));
    bytes = test_file_read(path);
    CHECK(string_match(bytes, STRING_LITERAL("two")));

    file = io_open(path, IO_FILE_MODE_WRITE);
    CHECK(file.handle != NULL);
    CHECK(io_write(file, string_make(NULL, 0)));
    CHECK(io_write(file, STRING_LITERAL("a")));
    CHECK(io_write(file, STRING_LITERAL("bc")));
    CHECK(io_close(file));
    CHECK(string_match(test_file_read(path), STRING_LITERAL("abc")));

    CHECK(io_remove(path));
    CHECK(test_open_fails(path, IO_FILE_MODE_READ, ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_failure_is(!io_remove(path), ERROR_CODE_FILE_NOT_FOUND));
    return TRUE;
}

/* Reads files that CMake made, also with names that are not ASCII. */
/* Tells if the file has the bytes. */
static bool32 test_file_is(string path, string bytes) {
    string found = test_file_read(path);

    return (found.data != NULL) && string_match(found, bytes);
}

static bool32 test_files_rename(void) {
    static const struct {
        string path;
        string new_path;
        error_code code;
    } FAILURES[] = {
        {STRING_INITIALIZER("missing.txt"), STRING_INITIALIZER("other.txt"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER("second.txt"), STRING_INITIALIZER("missing/other.txt"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER("second.txt"), STRING_INITIALIZER("fixture"), ERROR_CODE_FILE_IS_DIRECTORY},
        {STRING_INITIALIZER("fixture"), STRING_INITIALIZER("other"), ERROR_CODE_FILE_IS_DIRECTORY},
        {STRING_INITIALIZER("second.txt/"), STRING_INITIALIZER("other.txt"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER(""), STRING_INITIALIZER("other.txt"), ERROR_CODE_PATH_INVALID},
        {STRING_INITIALIZER("second.txt"), STRING_INITIALIZER(""), ERROR_CODE_PATH_INVALID},
        {STRING_INITIALIZER("second.txt"), STRING_INITIALIZER("zero\0byte"), ERROR_CODE_PATH_INVALID},
        {STRING_INITIALIZER("second.txt"), {NULL, 3}, ERROR_CODE_ARGUMENT_INVALID},
    };
    string first = STRING_LITERAL("first.txt");
    string second = STRING_LITERAL("second.txt");
    string named = STRING_LITERAL("fixture/" TEST_NAME_CHARACTERS ".txt");

    CHECK(test_file_write(first, STRING_LITERAL("one")));
    CHECK(io_rename(first, named));
    CHECK(platform_get_path_kind(first) == PLATFORM_PATH_KIND_NONE);
    CHECK(test_file_is(named, STRING_LITERAL("one")));

    /* The new path has a file already. */
    CHECK(test_file_write(second, STRING_LITERAL("a different text")));
    CHECK(io_rename(named, second));
    CHECK(platform_get_path_kind(named) == PLATFORM_PATH_KIND_NONE);
    CHECK(test_file_is(second, STRING_LITERAL("one")));

    CHECK(io_rename(second, second));
    CHECK(test_file_is(second, STRING_LITERAL("one")));

    /* A failure changes nothing. */
    for (usize index = 0; index < ARRAY_COUNT(FAILURES); index += 1) {
        CHECK(test_failure_is(!io_rename(FAILURES[index].path, FAILURES[index].new_path), FAILURES[index].code));
        CHECK(test_file_is(second, STRING_LITERAL("one")));
    }
    CHECK(io_remove(second));
    return TRUE;
}

static bool32 test_pipe_ready(void) {
    io_file reader;
    io_file writer;
    io_file file;
    u8 bytes[4];

    error_code_set(ERROR_CODE_NONE);
    CHECK(io_open_pipe(&reader, &writer));
    /* A pipe with no bytes: a read waits. This is not a failure. */
    CHECK(!io_is_ready(reader) && !io_is_ready(reader) && (error_code_get() == ERROR_CODE_NONE));
    CHECK(!io_wait_ready(reader, 0) && !io_wait_ready(reader, 20) && (error_code_get() == ERROR_CODE_NONE));
    /* The function reads nothing, and one byte is sufficient. */
    CHECK(io_write(writer, STRING_LITERAL("ab")));
    CHECK(io_is_ready(reader) && io_is_ready(reader));
    /* A file that is ready ends the wait at once: the test does not wait for 49 days. */
    CHECK(io_wait_ready(reader, 0) && io_wait_ready(reader, U32_MAX));
    CHECK(string_match(io_read(memory_make_span(bytes, 1), reader), STRING_LITERAL("a")) && io_is_ready(reader));
    CHECK(string_match(io_read(SPAN_FROM_ARRAY(bytes), reader), STRING_LITERAL("b")) && !io_is_ready(reader));
    /* A closed writer: first the bytes, and then the end. */
    CHECK(io_write(writer, STRING_LITERAL("c")) && io_close(writer));
    CHECK(io_is_ready(reader) && string_match(io_read(SPAN_FROM_ARRAY(bytes), reader), STRING_LITERAL("c")));
    CHECK(io_is_ready(reader) && io_is_ready(reader) && (io_read(SPAN_FROM_ARRAY(bytes), reader).size == 0));
    CHECK(io_close(reader) && (error_code_get() == ERROR_CODE_NONE));

    /* A pipe that never had bytes, with a closed writer. */
    CHECK(io_open_pipe(&reader, &writer) && !io_is_ready(reader) && io_close(writer) && io_is_ready(reader));
    CHECK(io_wait_ready(reader, U32_MAX));
    CHECK(io_close(reader));

    /* A disk file, at its start and at its end. */
    file = io_open(STRING_LITERAL("fixture/alpha.txt"), IO_FILE_MODE_READ);
    CHECK((file.handle != NULL) && io_is_ready(file));
    while (io_read(SPAN_FROM_ARRAY(bytes), file).size > 0) {
    }
    CHECK(io_wait_ready(file, U32_MAX));
    CHECK(io_is_ready(file) && io_close(file) && (error_code_get() == ERROR_CODE_NONE));

    file.handle = NULL;
    CHECK(test_failure_is(!io_is_ready(file), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(!io_wait_ready(file, U32_MAX), ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

static bool32 test_pipe_open(void) {
    io_file reader;
    io_file writer;

    CHECK(io_open_pipe(&reader, &writer));
    CHECK((reader.handle != NULL) && (writer.handle != NULL));
    CHECK(test_failure_is(io_read_size(reader) == PLATFORM_SIZE_INVALID, ERROR_CODE_FILE_SIZE_UNKNOWN));
    CHECK(io_write(writer, STRING_LITERAL("one ")));
    CHECK(io_write(writer, STRING_LITERAL("two")));
    /* The bytes stay in the pipe after the writer closes. */
    CHECK(io_close(writer));
    CHECK(string_match(io_read_full(test_destination(100), reader), STRING_LITERAL("one two")));
    CHECK(io_read(test_destination(100), reader).size == 0);
    CHECK(io_close(reader));

    reader.handle = &reader;
    CHECK(test_failure_is(!io_open_pipe(&reader, NULL), ERROR_CODE_ARGUMENT_INVALID) && (reader.handle == NULL));
    writer.handle = &writer;
    CHECK(test_failure_is(!io_open_pipe(NULL, &writer), ERROR_CODE_ARGUMENT_INVALID) && (writer.handle == NULL));
    return TRUE;
}

static bool32 test_files_fixture(void) {
    CHECK(string_match(test_file_read(STRING_LITERAL("fixture/alpha.txt")), STRING_LITERAL("alpha")));
    CHECK(string_match(test_file_read(STRING_LITERAL("fixture/MixedCase.TXT")), STRING_LITERAL("")));
    CHECK(string_match(test_file_read(STRING_LITERAL("fixture/\xc3\xa9t\xc3\xa9.txt")), STRING_LITERAL("accent")));
    CHECK(string_match(test_file_read(STRING_LITERAL("fixture/\xe4\xb8\xad.txt")), STRING_LITERAL("middle")));
    CHECK(string_match(test_file_read(STRING_LITERAL("fixture/\xf0\x9f\x98\x80.txt")), STRING_LITERAL("face")));
    CHECK(string_match(test_file_read(STRING_LITERAL("fixture/inner/deep.txt")), STRING_LITERAL("deep")));
    return TRUE;
}

/* Each failure of a path and of an open. */
static bool32 test_files_open_failures(void) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    io_file file;

    memory_fill(text, 'a', sizeof(text));

    CHECK(test_open_fails(STRING_LITERAL("missing.txt"), IO_FILE_MODE_READ, ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_open_fails(STRING_LITERAL("missing/new.txt"), IO_FILE_MODE_WRITE, ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_open_fails(STRING_LITERAL("fixture/alpha.txt/x"), IO_FILE_MODE_READ, ERROR_CODE_FILE_NOT_FOUND));
    /* A separator after the name of a file: the path names nothing, as a path below a file does. */
    CHECK(test_open_fails(STRING_LITERAL("fixture/alpha.txt/"), IO_FILE_MODE_READ, ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_open_fails(STRING_LITERAL("fixture"), IO_FILE_MODE_READ, ERROR_CODE_FILE_IS_DIRECTORY));
    CHECK(test_open_fails(STRING_LITERAL("fixture"), IO_FILE_MODE_WRITE, ERROR_CODE_FILE_IS_DIRECTORY));
    CHECK(test_open_fails(STRING_LITERAL(""), IO_FILE_MODE_READ, ERROR_CODE_PATH_INVALID));
    CHECK(test_open_fails(STRING_LITERAL("zero\0byte"), IO_FILE_MODE_READ, ERROR_CODE_PATH_INVALID));
    CHECK(test_open_fails(string_make(text, sizeof(text)), IO_FILE_MODE_READ, ERROR_CODE_PATH_TOO_LONG));
    CHECK(test_open_fails(string_make(NULL, 3), IO_FILE_MODE_READ, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_open_fails(string_make(NULL, 0), IO_FILE_MODE_READ, ERROR_CODE_PATH_INVALID));
    CHECK(test_open_fails(STRING_LITERAL("fixture/alpha.txt"), (io_file_mode)7, ERROR_CODE_ARGUMENT_INVALID));

    /* A text that is not UTF-8 is not a path on Windows. On Linux, it is a name that does not exist. */
    file = io_open(STRING_LITERAL("bad\xff.txt"), IO_FILE_MODE_READ);
    CHECK(file.handle == NULL);
    CHECK((error_code_get() == ERROR_CODE_PATH_INVALID) || (error_code_get() == ERROR_CODE_FILE_NOT_FOUND));
    error_code_set(ERROR_CODE_NONE);

    CHECK(test_failure_is(!io_remove(STRING_LITERAL("fixture")), ERROR_CODE_FILE_IS_DIRECTORY));
    CHECK(test_failure_is(!io_remove(STRING_LITERAL("")), ERROR_CODE_PATH_INVALID));
    CHECK(test_failure_is(!io_remove(STRING_LITERAL("fixture/alpha.txt/")), ERROR_CODE_FILE_NOT_FOUND));
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/alpha.txt")) == PLATFORM_PATH_KIND_FILE);
    return TRUE;
}

/* Each failure of the functions that get an open file. */
static bool32 test_files_handle_failures(void) {
    io_file none;
    io_file reader;
    io_file writer;
    string path = STRING_LITERAL("handles.txt");

    none.handle = NULL;
    test_destination_guard();
    CHECK(test_failure_is(io_read_size(none) == PLATFORM_SIZE_INVALID, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(io_read(test_destination(16), none).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(!io_write(none, STRING_LITERAL("x")), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(!io_close(none), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_destination_is_guard());

    writer = io_open(path, IO_FILE_MODE_WRITE);
    CHECK(writer.handle != NULL);
    CHECK(test_failure_is(!io_write(writer, string_make(NULL, 2)), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(io_read(test_destination(16), writer).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_destination_is_guard());
    CHECK(io_write(writer, STRING_LITERAL("text")));
    CHECK(io_close(writer));
    /* A file that is not open any more. */
    CHECK(test_failure_is(!io_write(writer, STRING_LITERAL("x")), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(io_read(test_destination(16), writer).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_destination_is_guard());

    reader = io_open(path, IO_FILE_MODE_READ);
    CHECK(reader.handle != NULL);
    CHECK(test_failure_is(!io_write(reader, STRING_LITERAL("x")), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(io_read(memory_make_span(NULL, 16), reader).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(string_match(io_read(test_destination(16), reader), STRING_LITERAL("text")));
    CHECK(io_close(reader));
    CHECK(io_remove(path));
    return TRUE;
}

/* The standard streams are open files. */
static bool32 test_streams(void) {
    io_file output = io_get_stream(IO_STREAM_OUTPUT);
    io_file error = io_get_stream(IO_STREAM_ERROR);

    CHECK((output.handle != NULL) && (error.handle != NULL) && (output.handle != error.handle));
    CHECK(io_write(output, string_make(NULL, 0)));
    CHECK(io_print(string_make(NULL, 0)));
    CHECK(test_failure_is(io_get_stream((io_stream)5).handle == NULL, ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------------------------ */

static bool32 test_memory_blocks(void) {
    static const usize SIZES[] = {1, 4095, 4096, 65537, MEGABYTES(1), MEGABYTES(64)};

    for (usize index = 0; index < ARRAY_COUNT(SIZES); index += 1) {
        usize size = SIZES[index];
        span block = platform_allocate_memory(size);
        u8* bytes = (u8*)block.data;

        CHECK((block.data != NULL) && (block.size == size));
        CHECK(((uptr)block.data % 4096) == 0);
        for (usize offset = 0; offset < size; offset += 4096) {
            usize last = MIN(offset + 4096, size) - 1;

            CHECK((bytes[offset] == 0) && (bytes[last] == 0));
            bytes[last] = 0xA5;
            bytes[offset] = (u8)(offset >> 12);
        }
        for (usize offset = 0; offset < size; offset += 4096) {
            usize last = MIN(offset + 4096, size) - 1;

            CHECK(bytes[offset] == (u8)(offset >> 12));
            CHECK((last == offset) || (bytes[last] == 0xA5));
        }
        CHECK(platform_memory_release(block));
    }
    return TRUE;
}

static bool32 test_memory_cycles(void) {
    for (usize cycle = 0; cycle < TEST_MEMORY_CYCLES; cycle += 1) {
        span block = platform_allocate_memory(KILOBYTES(64));
        span reserved = platform_reserve_memory(MEGABYTES(1));

        CHECK(block.data != NULL);
        CHECK(((u8*)block.data)[KILOBYTES(64) - 1] == 0);
        ((u8*)block.data)[0] = 1;
        CHECK(platform_memory_release(block));

        CHECK(reserved.data != NULL);
        CHECK(platform_memory_commit(reserved, KILOBYTES(64)));
        CHECK(((u8*)reserved.data)[KILOBYTES(64) - 1] == 0);
        ((u8*)reserved.data)[0] = 1;
        CHECK(platform_memory_release(reserved));
    }
    return TRUE;
}

static bool32 test_memory_reserved(void) {
    span block = platform_reserve_memory(TEST_RESERVED_SIZE);
    u8* bytes = (u8*)block.data;

    CHECK((block.data != NULL) && (block.size == TEST_RESERVED_SIZE));
    CHECK(((uptr)block.data % 4096) == 0);

    CHECK(platform_memory_commit(block, 1));
    CHECK(bytes[0] == 0);
    bytes[0] = TEST_GUARD;

    /* More bytes become usable. The first byte keeps its value. */
    CHECK(platform_memory_commit(block, MEGABYTES(4) + 1));
    CHECK(bytes[0] == TEST_GUARD);
    for (usize offset = 4096; offset <= MEGABYTES(4); offset += 4096) {
        CHECK((bytes[offset] == 0) && (bytes[offset - 1] == 0));
        bytes[offset] = (u8)(offset >> 12);
    }

    /* A call for bytes that are usable changes no value. */
    CHECK(platform_memory_commit(block, MEGABYTES(1)));
    CHECK(bytes[0] == TEST_GUARD);
    for (usize offset = 4096; offset <= MEGABYTES(4); offset += 4096) {
        CHECK(bytes[offset] == (u8)(offset >> 12));
    }

    CHECK(platform_memory_release(block));

    /* All bytes of a block that is not a multiple of a page. */
    block = platform_reserve_memory(KILOBYTES(64) + 1);
    bytes = (u8*)block.data;
    CHECK(block.data != NULL);
    CHECK(platform_memory_commit(block, KILOBYTES(64) + 1));
    CHECK((bytes[0] == 0) && (bytes[KILOBYTES(64)] == 0));
    bytes[KILOBYTES(64)] = TEST_GUARD;
    CHECK(platform_memory_release(block));
    return TRUE;
}

static bool32 test_memory_arena(void) {
    span block = platform_reserve_memory(MEGABYTES(256));
    arena memory = arena_make_reserved(block, platform_memory_commit);
    usize sum = 0;

    CHECK(block.data != NULL);
    for (usize index = 1; index <= 64; index += 1) {
        usize size = (index * KILOBYTES(16)) + index;
        u8* part = (u8*)arena_allocate(&memory, size, 8);

        CHECK((part != NULL) && (((uptr)part % 8) == 0));
        CHECK((part[0] == 0) && (part[size / 2] == 0) && (part[size - 1] == 0));
        memory_fill(part, TEST_GUARD, size);
        sum += size;
    }

    /* The arena made only a part of the block usable. */
    CHECK((memory.used >= sum) && (memory.size >= memory.used));
    CHECK(memory.size <= MEGABYTES(64));
    CHECK(platform_memory_release(block));
    return TRUE;
}

static bool32 test_memory_failures(void) {
    CHECK(test_failure_is(platform_allocate_memory(0).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(platform_allocate_memory((USIZE_MAX / 2) + 1).data == NULL, ERROR_CODE_MEMORY_UNAVAILABLE));
    CHECK(test_failure_is(platform_allocate_memory(USIZE_MAX).data == NULL, ERROR_CODE_MEMORY_UNAVAILABLE));
    CHECK(test_failure_is(!platform_memory_release(memory_make_span(NULL, 16)), ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

static bool32 test_memory_reserved_failures(void) {
    span block;

    CHECK(test_failure_is(platform_reserve_memory(0).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(platform_reserve_memory(USIZE_MAX).data == NULL, ERROR_CODE_MEMORY_UNAVAILABLE));
    CHECK(test_failure_is(!platform_memory_commit(memory_make_span(NULL, 16), 1), ERROR_CODE_ARGUMENT_INVALID));

    block = platform_reserve_memory(KILOBYTES(64));
    CHECK(block.data != NULL);
    CHECK(test_failure_is(!platform_memory_commit(block, 0), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(!platform_memory_commit(block, KILOBYTES(64) + 1), ERROR_CODE_ARGUMENT_INVALID));
    CHECK(platform_memory_release(block));
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Paths and directories
 * ------------------------------------------------------------------------------------------ */

/* The state of a directory. The union gives an address that a pointer permits. */
typedef union test_directory_block {
    void* pointers[512];
    u8 bytes[4096];
} test_directory_block;

static test_directory_block test_directory_memory;

static const string TEST_NAMES[TEST_NAME_COUNT] = {
    STRING_INITIALIZER("alpha.txt"),
    STRING_INITIALIZER("MixedCase.TXT"),
    STRING_INITIALIZER("\xc3\xa9t\xc3\xa9.txt"),
    STRING_INITIALIZER("\xe4\xb8\xad.txt"),
    STRING_INITIALIZER("\xf0\x9f\x98\x80.txt"),
    STRING_INITIALIZER("inner"),
};

static bool32 test_path_kinds(void) {
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture")) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/")) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_get_path_kind(STRING_LITERAL(".")) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/inner")) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/alpha.txt")) == PLATFORM_PATH_KIND_FILE);
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/\xe4\xb8\xad.txt")) == PLATFORM_PATH_KIND_FILE);
    CHECK(platform_get_path_kind(STRING_LITERAL("missing")) == PLATFORM_PATH_KIND_NONE);
    CHECK(platform_get_path_kind(STRING_LITERAL("missing/below")) == PLATFORM_PATH_KIND_NONE);
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/alpha.txt/below")) == PLATFORM_PATH_KIND_NONE);
    error_code_set(ERROR_CODE_NONE);
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/alpha.txt/")) == PLATFORM_PATH_KIND_NONE);
    CHECK(error_code_get() == ERROR_CODE_NONE);
    CHECK(test_failure_is(platform_get_path_kind(STRING_LITERAL("")) == PLATFORM_PATH_KIND_UNKNOWN,
                          ERROR_CODE_PATH_INVALID));
    return TRUE;
}

/* Makes directories, and examines each failure that a test can cause. */
static bool32 test_make_directory(void) {
    static const struct {
        string path;
        error_code code;
    } FAILURES[] = {
        {STRING_INITIALIZER("made"), ERROR_CODE_PATH_EXISTS},
        {STRING_INITIALIZER("made/"), ERROR_CODE_PATH_EXISTS},
        {STRING_INITIALIZER("fixture/alpha.txt"), ERROR_CODE_PATH_EXISTS},
        {STRING_INITIALIZER("."), ERROR_CODE_PATH_EXISTS},
        {STRING_INITIALIZER("/"), ERROR_CODE_PATH_EXISTS},
        {STRING_INITIALIZER("missing/below"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER("fixture/alpha.txt/below"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER(""), ERROR_CODE_PATH_INVALID},
        {STRING_INITIALIZER("zero\0byte"), ERROR_CODE_PATH_INVALID},
    };
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    CHECK(platform_make_directory(STRING_LITERAL("made")));
    CHECK(platform_get_path_kind(STRING_LITERAL("made")) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_make_directory(STRING_LITERAL("made/" TEST_NAME_CHARACTERS)));
    CHECK(platform_get_path_kind(STRING_LITERAL("made/" TEST_NAME_CHARACTERS)) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_make_directory(STRING_LITERAL("made/separator/")));
    CHECK(platform_get_path_kind(STRING_LITERAL("made/separator")) == PLATFORM_PATH_KIND_DIRECTORY);

    for (usize index = 0; index < ARRAY_COUNT(FAILURES); index += 1) {
        CHECK(test_failure_is(!platform_make_directory(FAILURES[index].path), FAILURES[index].code));
    }
    memory_fill(text, 'a', sizeof(text));
    CHECK(test_failure_is(!platform_make_directory(string_make(text, sizeof(text))), ERROR_CODE_PATH_TOO_LONG));
    CHECK(test_failure_is(!platform_make_directory(string_make(NULL, 3)), ERROR_CODE_ARGUMENT_INVALID));
    /* A failure makes nothing. */
    CHECK(platform_get_path_kind(STRING_LITERAL("missing")) == PLATFORM_PATH_KIND_NONE);
    return TRUE;
}

/*
 * A separator after the name of a file, in a path that goes through a link to the directory `fixture`. The path names
 * nothing. The script makes the link only if the file system has links.
 */
static bool32 test_path_links(void) {
    platform_directory directory;

    if (platform_get_path_kind(STRING_LITERAL("link")) == PLATFORM_PATH_KIND_NONE) {
        return TRUE;
    }
    CHECK(platform_get_path_kind(STRING_LITERAL("link/")) == PLATFORM_PATH_KIND_DIRECTORY);
    CHECK(platform_get_path_kind(STRING_LITERAL("link/alpha.txt")) == PLATFORM_PATH_KIND_FILE);
    CHECK(platform_get_path_kind(STRING_LITERAL("link/alpha.txt/")) == PLATFORM_PATH_KIND_NONE);
    CHECK(test_open_fails(STRING_LITERAL("link/alpha.txt/"), IO_FILE_MODE_READ, ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_failure_is(!io_remove(STRING_LITERAL("link/alpha.txt/")), ERROR_CODE_FILE_NOT_FOUND));
    directory = platform_open_directory(memory_make_span(&test_directory_memory, sizeof(test_directory_memory)),
                                        STRING_LITERAL("link/alpha.txt/"));
    CHECK(test_failure_is(directory.handle == NULL, ERROR_CODE_FILE_NOT_FOUND));
    CHECK(platform_get_path_kind(STRING_LITERAL("fixture/alpha.txt")) == PLATFORM_PATH_KIND_FILE);
    return TRUE;
}

/* Reads all names of the directory `fixture`, and compares them with the names that CMake made. */
static bool32 test_directory_names(void) {
    string path = STRING_LITERAL("fixture");
    usize size = platform_open_directory_size(path);
    bool32 found[TEST_NAME_COUNT] = {FALSE};
    usize count = 0;
    platform_directory directory;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= sizeof(test_directory_memory)));
    directory = platform_open_directory(memory_make_span(&test_directory_memory, size), path);
    CHECK(directory.handle != NULL);

    while (TRUE) {
        usize name_size = platform_directory_read_size(directory);
        string name = platform_directory_read(test_destination(PLATFORM_NAME_SIZE_MAX), directory);
        bool32 known = FALSE;

        CHECK((name_size != PLATFORM_SIZE_INVALID) && (name.data == (const char*)test_destination_bytes));
        CHECK(name.size == name_size);
        if (name.size == 0) {
            break;
        }
        for (usize index = 0; index < TEST_NAME_COUNT; index += 1) {
            if (string_match(name, TEST_NAMES[index])) {
                CHECK(!found[index]);
                found[index] = TRUE;
                known = TRUE;
            }
        }
        CHECK(known);
        count += 1;
    }
    CHECK(count == TEST_NAME_COUNT);

    /* The end stays the end. */
    CHECK(platform_directory_read_size(directory) == 0);
    CHECK(platform_directory_read_kind(directory) == PLATFORM_PATH_KIND_NONE);
    CHECK(platform_directory_read(test_destination(16), directory).size == 0);
    CHECK(platform_directory_close(directory));
    return TRUE;
}

/* A destination that is too small for a name keeps the entry for the next read. */
static bool32 test_directory_small(void) {
    string path = STRING_LITERAL("fixture/inner");
    platform_directory directory = platform_open_directory(SPAN_FROM_ARRAY(test_directory_memory.bytes), path);
    usize name_size;
    string name;

    CHECK(directory.handle != NULL);
    name_size = platform_directory_read_size(directory);
    CHECK(name_size == 8);
    test_destination_guard();
    name = platform_directory_read(test_destination(name_size - 1), directory);
    CHECK(test_failure_is(name.data == NULL, ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_destination_is_guard());
    name = platform_directory_read(test_destination(name_size), directory);
    CHECK(string_match(name, STRING_LITERAL("deep.txt")));
    CHECK(platform_directory_read_size(directory) == 0);
    CHECK(platform_directory_close(directory));
    return TRUE;
}

/* Opens a directory, and reads and closes it. The state is the only part that the call takes. */
static bool32 test_directory_open_call(arena* memory, const void* input, span* result) {
    const string* path = (const string*)input;
    platform_directory directory = platform_open_directory_in_arena(memory, *path);

    *result = memory_make_span(directory.handle, (directory.handle != NULL) ? platform_open_directory_size(*path) : 0);
    if (directory.handle == NULL) {
        return TRUE;
    }
    CHECK(string_match(platform_directory_read(test_destination(PLATFORM_NAME_SIZE_MAX), directory),
                       STRING_LITERAL("deep.txt")));
    CHECK(platform_directory_read_size(directory) == 0);
    return platform_directory_close(directory);
}

static bool32 test_directory_arena(void) {
    static const usize STATE_ALIGNMENT = sizeof(void*);
    static const struct {
        string path;
        error_code code;
    } FAILURES[] = {
        {STRING_INITIALIZER("missing"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER("fixture/alpha.txt"), ERROR_CODE_PATH_NOT_DIRECTORY},
        {STRING_INITIALIZER("fixture/alpha.txt/below"), ERROR_CODE_FILE_NOT_FOUND},
        {STRING_INITIALIZER(""), ERROR_CODE_PATH_INVALID},
    };
    string path = STRING_LITERAL("fixture/inner");
    usize size = platform_open_directory_size(path);
    platform_directory directory;
    platform_directory expected;
    arena memory;
    arena small;
    string name;
    usize count = 0;

    CHECK(size <= TEST_ARENA_RESULT_MAX);
    CHECK(test_arena_check(test_directory_open_call, &path, size, STATE_ALIGNMENT));
    for (usize index = 0; index < ARRAY_COUNT(FAILURES); index += 1) {
        memory = test_arena_make(8, TEST_ARENA_RESULT_MAX, TRUE);
        CHECK(test_arena_failure_is(test_directory_open_call, &FAILURES[index].path, &memory, FAILURES[index].code));
    }

    /* The names come in the sequence of the reads that have a destination. */
    path = STRING_LITERAL("fixture");
    memory = arena_make(SPAN_FROM_ARRAY(test_source));
    directory = platform_open_directory_in_arena(&memory, path);
    expected = platform_open_directory(SPAN_FROM_ARRAY(test_directory_memory.bytes), path);
    CHECK((directory.handle != NULL) && (expected.handle != NULL));
    for (;;) {
        usize name_size = platform_directory_read_size(directory);
        usize mark;

        CHECK(name_size != PLATFORM_SIZE_INVALID);
        CHECK(test_failure_is(platform_directory_read_in_arena(NULL, directory).data == NULL,
                              ERROR_CODE_ARGUMENT_INVALID));
        if (name_size > 0) {
            /* An arena that is too small keeps the entry. */
            small = test_arena_make(2, 2 + name_size - 1, (count % 2) != 0);
            CHECK(test_failure_is(platform_directory_read_in_arena(&small, directory).data == NULL,
                                  ERROR_CODE_ARENA_FULL));
            CHECK(small.used == 2);
        }
        small = test_arena_make(3, 3 + name_size, (count % 2) != 0);
        name = platform_directory_read_in_arena(&small, directory);
        CHECK((name.data == (const char*)small.data + 3) && (name.size == name_size));
        CHECK((small.used == 3 + name_size) &&
              test_arena_is_guard(&small, 3 + name_size, 3 + name_size + TEST_ARENA_REST));
        CHECK(string_match(name, platform_directory_read(test_destination(PLATFORM_NAME_SIZE_MAX), expected)));
        if (name.size == 0) {
            break;
        }
        /* A name that stays in the arena of the state does not change the state. */
        mark = arena_get_mark(&memory);
        CHECK(string_copy_in_arena(&memory, name).size == name_size);
        CHECK(arena_get_mark(&memory) == (mark + name_size));
        count += 1;
    }
    CHECK(count == TEST_NAME_COUNT);
    CHECK(platform_directory_close(directory) && platform_directory_close(expected));

    directory.handle = NULL;
    memory = test_arena_make(0, 16, FALSE);
    CHECK(test_failure_is(platform_directory_read_in_arena(&memory, directory).data == NULL,
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(memory.used == 0);
    return TRUE;
}

static bool32 test_directory_failures(void) {
    span block = SPAN_FROM_ARRAY(test_directory_memory.bytes);
    usize size = platform_open_directory_size(STRING_LITERAL("fixture"));
    platform_directory none;

    none.handle = NULL;
    CHECK(test_failure_is(platform_open_directory(block, STRING_LITERAL("missing")).handle == NULL,
                          ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_failure_is(platform_open_directory(block, STRING_LITERAL("fixture/alpha.txt")).handle == NULL,
                          ERROR_CODE_PATH_NOT_DIRECTORY));
    CHECK(test_failure_is(platform_open_directory(block, STRING_LITERAL("fixture/alpha.txt/below")).handle == NULL,
                          ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_failure_is(platform_open_directory(block, STRING_LITERAL("fixture/alpha.txt/")).handle == NULL,
                          ERROR_CODE_FILE_NOT_FOUND));
    CHECK(test_failure_is(platform_open_directory(block, STRING_LITERAL("")).handle == NULL, ERROR_CODE_PATH_INVALID));
    CHECK(test_failure_is(platform_open_directory_size(STRING_LITERAL("")) == PLATFORM_SIZE_INVALID,
                          ERROR_CODE_PATH_INVALID));

    memory_fill(test_directory_memory.bytes, TEST_GUARD, sizeof(test_directory_memory.bytes));
    CHECK(test_failure_is(
        platform_open_directory(memory_make_span(block.data, size - 1), STRING_LITERAL("fixture")).handle == NULL,
        ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(
        platform_open_directory(memory_make_span(test_directory_memory.bytes + 1, size), STRING_LITERAL("fixture"))
                .handle == NULL,
        ERROR_CODE_SPAN_MISALIGNED));
    CHECK(
        test_failure_is(platform_open_directory(memory_make_span(NULL, size), STRING_LITERAL("fixture")).handle == NULL,
                        ERROR_CODE_ARGUMENT_INVALID));
    for (usize index = 0; index < sizeof(test_directory_memory.bytes); index += 1) {
        CHECK(test_directory_memory.bytes[index] == TEST_GUARD);
    }

    CHECK(test_failure_is(platform_directory_read_size(none) == PLATFORM_SIZE_INVALID, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(
        test_failure_is(platform_directory_read_kind(none) == PLATFORM_PATH_KIND_UNKNOWN, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(
        test_failure_is(platform_directory_read(test_destination(16), none).data == NULL, ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(!platform_directory_close(none), ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

/*
 * Finds the kind of an entry of a directory. A directory with no such entry gives `PLATFORM_PATH_KIND_NONE`. The kind
 * of each entry must agree with `platform_get_path_kind`, which goes through a link.
 */
static bool32 test_entry_find_kind(string path, string wanted, platform_path_kind* kind) {
    platform_directory directory = platform_open_directory(SPAN_FROM_ARRAY(test_directory_memory.bytes), path);
    platform_path_kind found;

    *kind = PLATFORM_PATH_KIND_NONE;
    CHECK(directory.handle != NULL);
    while (TRUE) {
        char joined[PLATFORM_NAME_SIZE_MAX + 32];
        string name;

        found = platform_directory_read_kind(directory);
        /* The entry stays the next entry. */
        CHECK(platform_directory_read_kind(directory) == found);
        name = platform_directory_read(test_destination(PLATFORM_NAME_SIZE_MAX), directory);
        CHECK((name.data != NULL) && ((found == PLATFORM_PATH_KIND_NONE) == (name.size == 0)));
        if (name.size == 0) {
            break;
        }
        CHECK((found == PLATFORM_PATH_KIND_FILE) || (found == PLATFORM_PATH_KIND_DIRECTORY) ||
              (found == PLATFORM_PATH_KIND_LINK));
        *kind = string_match(name, wanted) ? found : *kind;
        if ((path.size + name.size + 1u) <= sizeof(joined)) {
            string parts[3];
            platform_path_kind through;

            parts[0] = path;
            parts[1] = STRING_LITERAL("/");
            parts[2] = name;
            through = platform_get_path_kind(string_join(SPAN_FROM_ARRAY(joined), parts, 3, string_make(NULL, 0)));
            CHECK((found == PLATFORM_PATH_KIND_LINK) || (through == found));
        }
    }
    return platform_directory_close(directory);
}

/* The kinds of files, directories, and links. A link that leads to a directory or to nothing is a link. */
static bool32 test_directory_kinds(void) {
    static const struct {
        string path;
        string name;
        platform_path_kind kind;
    } ROWS[] = {
        {STRING_INITIALIZER("fixture"), STRING_INITIALIZER("alpha.txt"), PLATFORM_PATH_KIND_FILE},
        {STRING_INITIALIZER("fixture"), STRING_INITIALIZER("\xf0\x9f\x98\x80.txt"), PLATFORM_PATH_KIND_FILE},
        {STRING_INITIALIZER("fixture"), STRING_INITIALIZER("inner"), PLATFORM_PATH_KIND_DIRECTORY},
        {STRING_INITIALIZER("fixture/inner"), STRING_INITIALIZER("deep.txt"), PLATFORM_PATH_KIND_FILE},
        {STRING_INITIALIZER("fixture"), STRING_INITIALIZER("missing"), PLATFORM_PATH_KIND_NONE},
        {STRING_INITIALIZER("."), STRING_INITIALIZER("fixture"), PLATFORM_PATH_KIND_DIRECTORY},
#if PLATFORM_OS_LINUX
        /* A program in WSL gets no links from the script. The system has these. */
        {STRING_INITIALIZER("/proc/self"), STRING_INITIALIZER("exe"), PLATFORM_PATH_KIND_LINK},
        {STRING_INITIALIZER("/proc/self"), STRING_INITIALIZER("cwd"), PLATFORM_PATH_KIND_LINK},
        {STRING_INITIALIZER("/proc/self"), STRING_INITIALIZER("fd"), PLATFORM_PATH_KIND_DIRECTORY},
        {STRING_INITIALIZER("/proc/self"), STRING_INITIALIZER("status"), PLATFORM_PATH_KIND_FILE},
        {STRING_INITIALIZER("/dev"), STRING_INITIALIZER("null"), PLATFORM_PATH_KIND_FILE},
#endif
    };
    /* The system or the file system can refuse to make these. */
    static const string LINKS[] = {STRING_INITIALIZER("link"), STRING_INITIALIZER("lost"),
                                   STRING_INITIALIZER("symbol.txt")};
    platform_path_kind kind;

    for (usize row = 0; row < ARRAY_COUNT(ROWS); row += 1) {
        CHECK(test_entry_find_kind(ROWS[row].path, ROWS[row].name, &kind));
        CHECK(kind == ROWS[row].kind);
    }
    for (usize index = 0; index < ARRAY_COUNT(LINKS); index += 1) {
        CHECK(test_entry_find_kind(STRING_LITERAL("."), LINKS[index], &kind));
        CHECK((kind == PLATFORM_PATH_KIND_LINK) || (kind == PLATFORM_PATH_KIND_NONE));
    }
    return TRUE;
}

#if PLATFORM_OS_WINDOWS
/* Tells if a directory has an entry with a name. */
static bool32 test_directory_has(string path, string wanted) {
    platform_directory directory = platform_open_directory(SPAN_FROM_ARRAY(test_directory_memory.bytes), path);
    bool32 found = FALSE;

    if (directory.handle == NULL) {
        return FALSE;
    }
    for (;;) {
        string name = platform_directory_read(test_destination(PLATFORM_NAME_SIZE_MAX), directory);

        if ((name.data == NULL) || (name.size == 0)) {
            break;
        }
        found = found || string_match(name, wanted);
    }
    return platform_directory_close(directory) && found;
}

/*
 * Windows has two more forms of the path of a directory. A drive with no separator after it is the working directory
 * of that drive. A path with the prefix `\\?\` goes to the system with no change, thus it has only `\` as its
 * separator. The working directory of the tests is on the drive of the program.
 */
static bool32 test_directory_forms(void) {
    static char program[PLATFORM_PATH_SIZE_MAX];
    static char text[PLATFORM_PATH_SIZE_MAX + 8];
    usize size = platform_get_process_path_size();
    string path;
    usize last;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size <= sizeof(program)));
    path = platform_get_process_path(SPAN_FROM_ARRAY(program));
    CHECK(path.data != NULL);
    if ((path.size < 3) || (path.data[1] != ':')) {
        return TRUE;
    }
    text[0] = path.data[0];
    text[1] = ':';
    CHECK(test_directory_has(string_make(text, 2), STRING_LITERAL("fixture")));

    last = string_find_last(path, STRING_LITERAL("/"));
    CHECK(last != STRING_INDEX_NONE);
    memory_copy(text, "\\\\?\\", 4);
    for (usize index = 0; index < last; index += 1) {
        text[4 + index] = (path.data[index] == '/') ? '\\' : path.data[index];
    }
    CHECK(test_directory_has(string_make(text, 4 + last), string_make(path.data + last + 1, path.size - last - 1)));
    return TRUE;
}
#endif

/* ---------------------------------------------------------------------------------------------
 * The process
 * ------------------------------------------------------------------------------------------ */

static bool32 test_process_path(void) {
    usize size = platform_get_process_path_size();
    string path;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size > 0) && (size <= PLATFORM_PATH_SIZE_MAX));
    test_destination_guard();
    CHECK(
        test_failure_is(platform_get_process_path(test_destination(size - 1)).data == NULL, ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_destination_is_guard());
    CHECK(test_failure_is(platform_get_process_path(memory_make_span(NULL, size)).data == NULL,
                          ERROR_CODE_ARGUMENT_INVALID));

    path = platform_get_process_path(test_destination(size));
    CHECK((path.data == (const char*)test_destination_bytes) && (path.size == size));
    CHECK(string_ends_with(path, STRING_LITERAL("/shmo_platform_test")) ||
          string_ends_with(path, STRING_LITERAL("/shmo_platform_test.exe")));
    CHECK(string_find(path, STRING_LITERAL("\\")) == STRING_INDEX_NONE);
    CHECK(platform_get_path_kind(path) == PLATFORM_PATH_KIND_FILE);
    return TRUE;
}

/* The working directory of the tests has the directory `fixture`. */
static bool32 test_working_directory(void) {
    static char bytes[PLATFORM_PATH_SIZE_MAX + 16];
    usize size = platform_get_working_directory_size();
    string path;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size > 1) && (size <= PLATFORM_PATH_SIZE_MAX));
    test_destination_guard();
    CHECK(test_failure_is(platform_get_working_directory(test_destination(size - 1)).data == NULL,
                          ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_destination_is_guard());
    CHECK(test_failure_is(platform_get_working_directory(memory_make_span(NULL, size)).data == NULL,
                          ERROR_CODE_ARGUMENT_INVALID));

    path = platform_get_working_directory(test_destination(size));
    CHECK((path.data == (const char*)test_destination_bytes) && (path.size == size));
    CHECK(string_find(path, STRING_LITERAL("\\")) == STRING_INDEX_NONE);
    CHECK(!string_ends_with(path, STRING_LITERAL("/")));
#if PLATFORM_OS_WINDOWS
    CHECK((path.data[1] == ':') && (path.data[2] == '/'));
#else
    CHECK(path.data[0] == '/');
#endif
    CHECK(platform_get_path_kind(string_concatenate(SPAN_FROM_ARRAY(bytes), path, STRING_LITERAL("/fixture"))) ==
          PLATFORM_PATH_KIND_DIRECTORY);
    return TRUE;
}

static bool32 test_working_directory_call(arena* memory, const void* input, span* result) {
    string path = platform_get_working_directory_in_arena(memory);

    UNUSED(input);
    *result = memory_make_span((void*)path.data, path.size);
    return (path.data == NULL) ||
           string_match(path, platform_get_working_directory(test_destination(sizeof(test_destination_bytes))));
}

static bool32 test_process_path_call(arena* memory, const void* input, span* result) {
    string path = platform_get_process_path_in_arena(memory);

    UNUSED(input);
    *result = memory_make_span((void*)path.data, path.size);
    return (path.data == NULL) ||
           string_match(path, platform_get_process_path(test_destination(sizeof(test_destination_bytes))));
}

static bool32 test_environment_call(arena* memory, const void* input, span* result) {
    const string* name = (const string*)input;
    string value = platform_get_environment_in_arena(memory, *name);

    *result = memory_make_span((void*)value.data, value.size);
    return (value.data == NULL) ||
           string_match(value, platform_get_environment(test_destination(sizeof(test_destination_bytes)), *name));
}

static bool32 test_process_arena(void) {
    static const struct {
        string name;
        error_code code;
    } FAILURES[] = {
        {STRING_INITIALIZER("SHMO_NO_SUCH_VARIABLE"), ERROR_CODE_VARIABLE_NOT_FOUND},
        {STRING_INITIALIZER(""), ERROR_CODE_ARGUMENT_INVALID},
        {STRING_INITIALIZER("PA=TH"), ERROR_CODE_ARGUMENT_INVALID},
        {{NULL, 0}, ERROR_CODE_ARGUMENT_INVALID},
    };
    string name = STRING_LITERAL("PATH");
    usize size = platform_get_environment_size(name);

    CHECK(test_arena_check(test_process_path_call, NULL, platform_get_process_path_size(), 1));
    CHECK(test_arena_check(test_working_directory_call, NULL, platform_get_working_directory_size(), 1));
    if (size <= TEST_ARENA_RESULT_MAX) {
        CHECK(test_arena_check(test_environment_call, &name, size, 1));
    }
    for (usize index = 0; index < ARRAY_COUNT(FAILURES); index += 1) {
        arena memory = test_arena_make(1, 1, FALSE);

        CHECK(test_arena_failure_is(test_environment_call, &FAILURES[index].name, &memory, FAILURES[index].code));
    }

    /* The functions read a name or a path before they take memory. Thus the input can be in the free bytes. */
    {
        arena memory = arena_make(SPAN_FROM_ARRAY(test_source));
        platform_directory directory;

        memory_copy(test_source, "PATH", 4);
        name = platform_get_environment_in_arena(&memory, string_make((const char*)test_source, 4));
        CHECK((name.data == (const char*)test_source) && (name.size == size));
        CHECK(string_match(
            name, platform_get_environment(test_destination(sizeof(test_destination_bytes)), STRING_LITERAL("PATH"))));

        memory.used = 0;
        memory_copy(test_source, "fixture/inner", 13);
        directory = platform_open_directory_in_arena(&memory, string_make((const char*)test_source, 13));
        CHECK(directory.handle == test_source);
        CHECK(string_match(platform_directory_read_in_arena(&memory, directory), STRING_LITERAL("deep.txt")));
        CHECK(platform_directory_close(directory));

        memory.used = 0;
        name = platform_get_process_path(SPAN_FROM_ARRAY(test_source));
        name = platform_find_program_in_arena(&memory, name);
        CHECK((name.data == (const char*)test_source) &&
              string_match(name, platform_get_process_path(test_destination(sizeof(test_destination_bytes)))));
    }
    return TRUE;
}

static bool32 test_environment(void) {
    string name = STRING_LITERAL("PATH");
    usize size = platform_get_environment_size(name);
    string value;

    CHECK((size != PLATFORM_SIZE_INVALID) && (size > 0) && (size < sizeof(test_destination_bytes)));
    value = platform_get_environment(test_destination(size), name);
    CHECK((value.data == (const char*)test_destination_bytes) && (value.size == size));

    test_destination_guard();
    CHECK(test_failure_is(platform_get_environment(test_destination(size - 1), name).data == NULL,
                          ERROR_CODE_SPAN_TOO_SMALL));
    CHECK(test_failure_is(platform_get_environment(memory_make_span(NULL, size), name).data == NULL,
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(
        platform_get_environment(test_destination(64), STRING_LITERAL("SHMO_NO_SUCH_VARIABLE")).data == NULL,
        ERROR_CODE_VARIABLE_NOT_FOUND));
    CHECK(
        test_failure_is(platform_get_environment_size(STRING_LITERAL("SHMO_NO_SUCH_VARIABLE")) == PLATFORM_SIZE_INVALID,
                        ERROR_CODE_VARIABLE_NOT_FOUND));
    CHECK(test_destination_is_guard());

    CHECK(test_failure_is(platform_get_environment_size(STRING_LITERAL("")) == PLATFORM_SIZE_INVALID,
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(platform_get_environment_size(STRING_LITERAL("PA=TH")) == PLATFORM_SIZE_INVALID,
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(platform_get_environment_size(STRING_LITERAL("PA\0TH")) == PLATFORM_SIZE_INVALID,
                          ERROR_CODE_ARGUMENT_INVALID));
    CHECK(test_failure_is(platform_get_environment_size(string_make(NULL, 0)) == PLATFORM_SIZE_INVALID,
                          ERROR_CODE_ARGUMENT_INVALID));
    return TRUE;
}

static test_function* const TESTS[] = {
    test_files_sizes,
    test_files_full,
    test_files_full_arena,
    test_files_parts,
    test_files_rewrite,
    test_files_rename,
    test_pipe_open,
    test_pipe_ready,
    test_files_fixture,
    test_files_open_failures,
    test_files_handle_failures,
    test_streams,
    test_memory_blocks,
    test_memory_cycles,
    test_memory_failures,
    test_memory_reserved,
    test_memory_arena,
    test_memory_reserved_failures,
    test_path_kinds,
    test_path_links,
    test_make_directory,
    test_directory_names,
    test_directory_small,
    test_directory_arena,
    test_directory_failures,
    test_directory_kinds,
#if PLATFORM_OS_WINDOWS
    test_directory_forms,
#endif
    test_process_path,
    test_working_directory,
    test_environment,
    test_process_arena,
};

/* ---------------------------------------------------------------------------------------------
 * Modes that another program examines
 * ------------------------------------------------------------------------------------------ */

/* Writes the bytes that platform_run.cmake expects. The large part examines a write of many bytes. */
static i32 test_mode_streams(void) {
    io_file output = io_get_stream(IO_STREAM_OUTPUT);
    io_file error = io_get_stream(IO_STREAM_ERROR);
    string pattern = STRING_LITERAL("0123456789abcdef");

    for (usize index = 0; index < 4096; index += 1) {
        memory_copy(test_source + (index * pattern.size), pattern.data, pattern.size);
    }
    if ((output.handle == NULL) || (error.handle == NULL)) {
        return TEST_MODE_FAILED;
    }
    if (!io_write(output, STRING_LITERAL("output line\n" TEST_NAME_CHARACTERS "\n")) ||
        !io_write(error, STRING_LITERAL("error line\n\xce\xbb\n")) ||
        !io_write(output, string_make((const char*)test_source, 4096 * pattern.size)) ||
        !io_write(error, STRING_LITERAL("end\n"))) {
        return TEST_MODE_FAILED + 1;
    }
    return 0;
}

/* Reads the standard input stream with a destination of 7 bytes, and writes what it read. */
static i32 test_mode_input(void) {
    char digits[STRING_NUMBER_SIZE_MAX];
    usize total = 0;
    string count;

    while (TRUE) {
        string part = io_scan(memory_make_span(test_destination_bytes + total, 7));

        if (part.data != (const char*)test_destination_bytes + total) {
            return TEST_MODE_FAILED;
        }
        if (part.size == 0) {
            break;
        }
        total += part.size;
        if ((total + 7) > sizeof(test_destination_bytes)) {
            return TEST_MODE_FAILED + 1;
        }
    }
    count = string_from_u64(SPAN_FROM_ARRAY(digits), total, 10);
    if ((count.data == NULL) || !io_print(count) || !io_print(STRING_LITERAL(":")) ||
        !io_print(string_make((const char*)test_destination_bytes, total))) {
        return TEST_MODE_FAILED + 2;
    }
    return 0;
}

/* Copies the standard input stream, which is a pipe, to the standard output stream. */
static i32 test_mode_pipe(void) {
    io_file input = io_get_stream(IO_STREAM_INPUT);
    arena memory = arena_make_reserved(SPAN_FROM_ARRAY(test_destination_bytes), test_arena_commit);
    string bytes;

    if ((input.handle == NULL) || (io_read_size(input) != PLATFORM_SIZE_INVALID) ||
        (error_code_get() != ERROR_CODE_FILE_SIZE_UNKNOWN)) {
        return TEST_MODE_FAILED;
    }
    error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
    (void)arena_allocate(&memory, 3, 1);
    bytes = io_read_full_in_arena(&memory, input);
    if ((bytes.data != (const char*)test_destination_bytes + 3) || (memory.used != (bytes.size + 3)) ||
        (error_code_get() != ERROR_CODE_STREAM_UNAVAILABLE)) {
        return TEST_MODE_FAILED + 1;
    }
    /* The pipe is at its end. */
    if (io_read_full_in_arena(&memory, input).size != 0) {
        return TEST_MODE_FAILED + 2;
    }
    return io_print(bytes) ? 0 : (TEST_MODE_FAILED + 3);
}

/* Reads a pipe into an arena that has fewer bytes than the pipe. */
static i32 test_mode_pipe_full(void) {
    arena memory = arena_make(memory_make_span(test_destination_bytes, 100));

    if ((io_read_full_in_arena(&memory, io_get_stream(IO_STREAM_INPUT)).data != NULL) ||
        (error_code_get() != ERROR_CODE_ARENA_FULL) || (memory.used != 0)) {
        return TEST_MODE_FAILED;
    }
    return io_print(STRING_LITERAL("full")) ? 0 : (TEST_MODE_FAILED + 1);
}

/* Reads the file that platform_run.cmake made, finds its name in the directory, and writes a file. */
static i32 test_mode_names(void) {
    string input = STRING_LITERAL(TEST_NAME_CHARACTERS "-in.txt");
    platform_directory directory;
    bool32 found = FALSE;

    if (!string_match(test_file_read(input), STRING_LITERAL("from cmake"))) {
        return TEST_MODE_FAILED;
    }
    directory = platform_open_directory(SPAN_FROM_ARRAY(test_directory_memory.bytes), STRING_LITERAL("."));
    if (directory.handle == NULL) {
        return TEST_MODE_FAILED + 1;
    }
    while (TRUE) {
        string name = platform_directory_read(test_destination(PLATFORM_NAME_SIZE_MAX), directory);

        if ((name.data == NULL) || (name.size == 0)) {
            break;
        }
        found = found || string_match(name, input);
    }
    platform_directory_close(directory);
    if (!found) {
        return TEST_MODE_FAILED + 2;
    }
    if (!test_file_write(STRING_LITERAL(TEST_NAME_CHARACTERS "-out.txt"), STRING_LITERAL("from program\n"))) {
        return TEST_MODE_FAILED + 3;
    }
    return 0;
}

/* Compares the value of the variable that platform_run.cmake set. */
static i32 test_mode_environment(void) {
    string value = platform_get_environment(test_destination(sizeof(test_destination_bytes)),
                                            STRING_LITERAL("SHMO_PLATFORM_VALUE"));

    if (value.data == NULL) {
        return TEST_MODE_FAILED;
    }
    if (!string_match(value, STRING_LITERAL(TEST_NAME_CHARACTERS " value=1"))) {
        return TEST_MODE_FAILED + 1;
    }
    return 0;
}

/* Waits for a pipe that gets no bytes. The script measures the time. */
static i32 test_mode_wait(void) {
    io_file reader;
    io_file writer;

    if (!io_open_pipe(&reader, &writer)) {
        return TEST_MODE_FAILED;
    }
    if (io_wait_ready(reader, TEST_WAIT_MILLISECONDS)) {
        return TEST_MODE_FAILED + 1;
    }
    return (io_close(reader) && io_close(writer)) ? 0 : (TEST_MODE_FAILED + 2);
}

i32 main(string_list args) {
    if (args.size >= 2) {
        string mode = args.data[1];

        if (string_match(mode, STRING_LITERAL("--streams"))) {
            return test_mode_streams();
        }
        if (string_match(mode, STRING_LITERAL("--input"))) {
            return test_mode_input();
        }
        if (string_match(mode, STRING_LITERAL("--pipe"))) {
            return test_mode_pipe();
        }
        if (string_match(mode, STRING_LITERAL("--pipe-full"))) {
            return test_mode_pipe_full();
        }
        if (string_match(mode, STRING_LITERAL("--names"))) {
            return test_mode_names();
        }
        if (string_match(mode, STRING_LITERAL("--environment"))) {
            return test_mode_environment();
        }
        if (string_match(mode, STRING_LITERAL("--wait"))) {
            return test_mode_wait();
        }
        return TEST_MODE_FAILED + 10;
    }
    return test_table_run(TESTS, ARRAY_COUNT(TESTS));
}
