#ifndef SHMO_FILE_IO_H
#define SHMO_FILE_IO_H

/**
 * @file
 * Input and output through files.
 *
 * Each input and each output goes through an open file. A standard stream of the process is
 * also an open file. `io_print` and `io_scan` use the standard output and input streams.
 *
 * A path follows the rules of platform.h. The functions that get a path can fail with these
 * error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that a path that has bytes has `NULL` data.
 * The code `ERROR_CODE_PATH_INVALID` shows that the path is empty, contains a zero byte, or
 * is not text that the system permits.
 * The code `ERROR_CODE_PATH_TOO_LONG` shows that the path has too many bytes.
 *
 * A function that fails sets the error code of the thread. Refer to error_code.h.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/memory_utilities.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"

/* ---------------------------------------------------------------------------------------------
 * Files
 * ------------------------------------------------------------------------------------------ */

/** An open file. A `NULL` handle shows that the file is not open. */
typedef struct io_file {
    /** The value that the system gives for the open file. */
    void* handle;
} io_file;

/** The access that `io_open` gets for a file. */
typedef enum io_file_mode {
    /** Read the bytes of a file that exists. */
    IO_FILE_MODE_READ,
    /** Make a file, or remove all bytes of a file that exists, and then write to it. */
    IO_FILE_MODE_WRITE
} io_file_mode;

/**
 * Opens a file.
 *
 * The function can fail with these error codes, in addition to the codes of a path.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that `mode` is not an `io_file_mode`.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that nothing has the path. The mode
 * `IO_FILE_MODE_READ` needs the file, and each mode needs the directory of the file.
 * The code `ERROR_CODE_FILE_ACCESS_DENIED` shows that the system does not permit the access.
 * The code `ERROR_CODE_FILE_IS_DIRECTORY` shows that the path names a directory.
 *
 * @param path The path of the file.
 * @param mode The access to get.
 * @return The open file, or a file that has a `NULL` handle on failure.
 */
SHMO_API io_file io_open(string path, io_file_mode mode);

/**
 * Closes a file that `io_open` opened. Do not close a standard stream.
 *
 * @param file The open file. After the call, the handle is not correct.
 * @return `TRUE` on success. `FALSE` on failure, with `ERROR_CODE_ARGUMENT_INVALID` for a
 *         `NULL` handle, and `ERROR_CODE_SYSTEM_FAILED` for an error of the system.
 */
SHMO_API bool32 io_close(io_file file);

/**
 * Gives the number of bytes from the position of a file to its end. This is the size of the
 * destination that `io_read_full` needs for the remaining bytes.
 *
 * A different process can change the size of the file after the call. Thus read until a read
 * gives an empty result.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the handle is `NULL`.
 * The code `ERROR_CODE_FILE_SIZE_UNKNOWN` shows that the file has no size. A pipe is an example.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the number is too large for a `usize`.
 *
 * @param file The open file.
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize io_read_size(io_file file);

/**
 * Reads bytes from the position of a file with one read of the system, and moves the position
 * after them.
 *
 * The result has at least one byte if the file has bytes before its end, and not more bytes
 * than the destination. It can have fewer bytes than the destination before the end of the
 * file. A console, a terminal, and a pipe give the bytes that they have, for example one line
 * of text. An empty result shows the end of the file. It has the data of the destination. A
 * destination that has no bytes also gives an empty result.
 *
 * On Windows, the function reads text from a console as UTF-16 and gives it as UTF-8. A part
 * of the text that the destination does not hold stays for the next read. The character
 * Ctrl+Z at the start of a line of the console ends the input.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows a `NULL` handle, a destination with `NULL` data,
 * or a file that is not open for a read.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the bytes.
 * @param file The open file.
 * @return The bytes, or a `string` that has `NULL` data on failure.
 */
SHMO_API string io_read(span destination, io_file file);

/**
 * Tells if a read of a file ends with no wait. The file has bytes, or it is at its end. The function reads nothing,
 * and it does not wait. Thus a program can do other work until a different program writes to a pipe.
 *
 * The file must be open for a read. A disk file is always ready. A pipe is ready when it has bytes, and when no
 * program has its writer any more. A file whose next read fails is ready also: the read gives the error code.
 *
 * On Linux, a terminal is ready when it has a complete line. On Windows, a console is ready when it has an event that
 * no program read, such as a key. The read then waits if the line is not complete. On Windows, a socket is always
 * ready.
 *
 * The function fails with the code `ERROR_CODE_ARGUMENT_INVALID` if the handle is `NULL`, or if the file is not open
 * any more. A file that is not ready is not a failure: the error code does not change.
 *
 * @param file The open file.
 * @return `TRUE` if a read ends with no wait. `FALSE` if a read waits, and on failure.
 */
SHMO_API bool32 io_is_ready(io_file file);

/**
 * Waits until a read of a file ends with no wait, for a limited time. Refer to `io_is_ready`. A program that gets bytes
 * from two files can wait for the first one for a short time, and then look at the second one.
 *
 * The wait ends when the file is ready. The system can make it some milliseconds longer than the time.
 *
 * The function fails with the error codes of `io_is_ready`, and it then does not wait. The end of the time is not a
 * failure: the error code does not change.
 *
 * @param file The open file.
 * @param milliseconds The maximum time. With 0, the function does not wait.
 * @return `TRUE` if a read ends with no wait. `FALSE` if the time is over, and on failure.
 */
SHMO_API bool32 io_wait_ready(io_file file, u32 milliseconds);

/**
 * Reads bytes from the position of a file until the destination is full or the file ends, and
 * moves the position after them. The function calls `io_read` until one of the two occurs.
 *
 * A result that is smaller than the destination shows the end of the file.
 *
 * The function can fail with the error codes of `io_read`. On failure, the destination can
 * contain a part of the bytes.
 *
 * @param destination The block that receives the bytes.
 * @param file The open file.
 * @return The bytes, or a `string` that has `NULL` data on failure.
 */
SHMO_API string io_read_full(span destination, io_file file);

/**
 * Reads bytes from the position of a file to its end into memory from an arena, and moves the position after them.
 *
 * The function reads until a read gives no bytes. Thus it also reads a file that has no size, such as a pipe, and a
 * file whose size changes during the call.
 *
 * The function can fail with the error codes of `io_read`, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes for the bytes of the file.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the number of bytes is too large for a `usize`.
 * On failure, the position of the file can be different.
 *
 * @param memory The arena that gives the memory for the bytes.
 * @param file The open file.
 * @return The bytes, or a `string` that has `NULL` data on failure. A file that has no more bytes gives an empty
 *         result.
 */
SHMO_API string io_read_full_in_arena(arena* memory, io_file file);

/**
 * Writes all bytes to the position of a file, and moves the position after them.
 *
 * On Windows, the function writes text to a console as UTF-16. A different file gets the
 * bytes with no change.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows a `NULL` handle, bytes with `NULL` data, or a
 * file that is not open for a write.
 * The code `ERROR_CODE_STORAGE_FULL` shows that the device has no space for the bytes.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows a different error of the system. The file can
 * then contain a part of the bytes.
 *
 * @param file The open file.
 * @param bytes The bytes to write.
 * @return `TRUE` if the file received all bytes, and `FALSE` on failure.
 */
SHMO_API bool32 io_write(io_file file, string bytes);

/**
 * Removes a file.
 *
 * The function can fail with these error codes, in addition to the codes of a path.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that nothing has the path.
 * The code `ERROR_CODE_FILE_ACCESS_DENIED` shows that the system does not permit the removal.
 * The code `ERROR_CODE_FILE_IS_DIRECTORY` shows that the path names a directory.
 *
 * @param path The path of the file.
 * @return `TRUE` on success, and `FALSE` on failure.
 */
SHMO_API bool32 io_remove(string path);

/**
 * Gives a file a new path. If a file has the new path already, the function replaces that file.
 *
 * The two paths must be on one file system or drive. The function gives the path of a file to the same file with no
 * change. On Windows, a program that runs can get a new path, but the function cannot replace it.
 *
 * The function can fail with these error codes, in addition to the codes of a path.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that nothing has the path, or that the directory of the new path does not
 * exist.
 * The code `ERROR_CODE_FILE_ACCESS_DENIED` shows that the system does not permit the change.
 * The code `ERROR_CODE_FILE_IS_DIRECTORY` shows that one of the two paths names a directory.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system, for example a new path on a different drive.
 *
 * @param path The path of the file.
 * @param new_path The new path of the file.
 * @return `TRUE` on success. `FALSE` on failure: the file then has its old path.
 */
SHMO_API bool32 io_rename(string path, string new_path);

/**
 * Opens a pipe. A read from the reader gives the bytes that a program writes to the writer.
 *
 * The usual use is the output of a child: the writer is a stream of the child. Refer to `platform_child_options`. Do
 * these steps in this sequence:
 *
 * 1. Start the child with the handle of the writer, and then close the writer.
 * 2. Read from the reader until its end, and close the reader.
 * 3. Wait for the child.
 *
 * The reader gives its end when no program has the writer. A writer that stays open in this process thus makes the read
 * wait with no end. A program that the child starts can also have the writer.
 *
 * A pipe holds a limited number of bytes. A write to a full pipe waits for a read. Thus a child stops its work if this
 * process waits for it before the read. The same occurs with two pipes for the two streams of a child, when this
 * process reads one of them to its end first. Give the two streams one pipe, or give a pipe to only one of them.
 *
 * A child gets the reader or the writer only as one of its streams.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that a destination is `NULL`.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param reader The object that receives the end for `io_read`. Close it with `io_close`.
 * @param writer The object that receives the end for `io_write`. Close it with `io_close`.
 * @return `TRUE` on success. `FALSE` on failure: each destination that is not `NULL` then gets a `NULL` handle.
 */
SHMO_API bool32 io_open_pipe(io_file* reader, io_file* writer);

/* ---------------------------------------------------------------------------------------------
 * Standard streams
 * ------------------------------------------------------------------------------------------ */

/** A standard stream of the process. The value of each stream is its file descriptor on POSIX. */
typedef enum io_stream {
    /** The standard input stream. */
    IO_STREAM_INPUT,
    /** The standard output stream. */
    IO_STREAM_OUTPUT,
    /** The standard error stream. */
    IO_STREAM_ERROR
} io_stream;

/**
 * Gives a standard stream as an open file. Read from the input stream with `io_read`, and
 * write to the output streams with `io_write`. Do not close a stream.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that `stream` is not an `io_stream`.
 * The code `ERROR_CODE_STREAM_UNAVAILABLE` shows that the process does not have the stream.
 *
 * @param stream The stream.
 * @return The file of the stream, or a file that has a `NULL` handle on failure.
 */
SHMO_API io_file io_get_stream(io_stream stream);

/**
 * Writes all bytes to the standard output stream. This is `io_write` on the file that
 * `io_get_stream(IO_STREAM_OUTPUT)` gives.
 *
 * The function can fail with the error codes of `io_get_stream` and of `io_write`.
 *
 * @param text The bytes to write.
 * @return `TRUE` if the stream received all bytes, and `FALSE` on failure.
 */
SHMO_API bool32 io_print(string text);

/**
 * Reads bytes from the standard input stream into a destination. This is `io_read` on the
 * file that `io_get_stream(IO_STREAM_INPUT)` gives.
 *
 * The result has the bytes that the stream has, up to the size of the destination. From a
 * console or a terminal, this is usually one line of text with its line end. An empty result
 * shows the end of the input.
 *
 * The function can fail with the error codes of `io_get_stream` and of `io_read`.
 *
 * @param destination The block that receives the bytes.
 * @return The bytes, or a `string` that has `NULL` data on failure.
 */
SHMO_API string io_scan(span destination);

#endif
