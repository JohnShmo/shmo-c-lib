#ifndef SHMO_PLATFORM_H
#define SHMO_PLATFORM_H

/**
 * @file
 * Interface between the program and the operating system.
 *
 * The platform layer runs the program. It collects the arguments of the command line, and it
 * calls the function of the program. start.h declares the entry point that calls it.
 *
 * The platform layer also gives access to memory, to directories, and to facts about the
 * process. It can reserve addresses, and make them usable later. file_io.h declares the
 * functions for files and for the standard streams.
 *
 * A path is UTF-8 text with no terminator. The character `/` divides its parts on each system.
 * A relative path starts at the working directory of the process. An empty path, a path that
 * contains a zero byte, and a path of more than `PLATFORM_PATH_SIZE_MAX` bytes are failures.
 *
 * A function that fails sets the error code of the thread. Refer to error_code.h. Each function
 * examines its arguments before it calls the system. A function that fails because of an
 * argument does not write to its destination.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** The largest number of arguments that a process accepts. The name of the program is one of them. */
#define PLATFORM_ARGUMENT_COUNT_MAX 4096

/**
 * The exit status of a program that stops because it has too many arguments. The platform layer
 * does not use it. A program that reads its arguments gives it when its list of arguments fails.
 */
#define PLATFORM_EXIT_ARGUMENTS_REFUSED 2

/** The largest number of bytes in a path. */
#define PLATFORM_PATH_SIZE_MAX 4095

/** The largest number of bytes in the name of one entry of a directory. */
#define PLATFORM_NAME_SIZE_MAX 765

/** The result of a size function that fails. */
#define PLATFORM_SIZE_INVALID USIZE_MAX

/* ---------------------------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------------------------ */

/**
 * Gets a block of memory from the system. This function is an allocator.
 *
 * Each byte of the block is zero. The block starts at an address that each type permits.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the size is zero.
 * The code `ERROR_CODE_MEMORY_UNAVAILABLE` shows that the system gives no block of that size.
 *
 * @param size The number of bytes.
 * @return The block, or a `span` that has `NULL` data on failure.
 */
SHMO_API span platform_allocate_memory(usize size);

/**
 * Reserves a block of addresses. This function is an allocator.
 *
 * No byte of the block is usable until `platform_memory_commit` makes it usable. The system
 * gives memory only to the usable bytes. The block starts at the start of a page.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the size is zero.
 * The code `ERROR_CODE_MEMORY_UNAVAILABLE` shows that the system has no free addresses for a
 * block of that size.
 *
 * @param size The number of bytes.
 * @return The block, or a `span` that has `NULL` data on failure.
 */
SHMO_API span platform_reserve_memory(usize size);

/**
 * Makes the first bytes of a reserved block usable. The type of this function is
 * `arena_commit_function`. Thus an arena from `arena_make_reserved` can use it.
 *
 * Each byte that becomes usable is zero. A byte that was usable before keeps its value.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the block has `NULL` data, that the size
 * is zero, or that the size is larger than the block.
 * The code `ERROR_CODE_MEMORY_UNAVAILABLE` shows that the system does not make the bytes usable.
 *
 * @param block The block, with the data and the size that `platform_reserve_memory` gave.
 * @param size The number of bytes from the start of the block that become usable.
 * @return `TRUE` on success. `FALSE` on failure. On failure, the usable bytes stay usable.
 */
SHMO_API bool32 platform_memory_commit(span block, usize size);

/**
 * Gives a block back to the system.
 *
 * @param block The block, with the data and the size that `platform_allocate_memory` or
 *        `platform_reserve_memory` gave.
 * @return `TRUE` on success. `FALSE` on failure, with `ERROR_CODE_ARGUMENT_INVALID` for a
 *         block that has `NULL` data or that the system refuses. Windows refuses each block that
 *         it does not know. Linux refuses only a block that does not start at a page.
 */
SHMO_API bool32 platform_memory_release(span block);

/* ---------------------------------------------------------------------------------------------
 * Paths and directories
 * ------------------------------------------------------------------------------------------ */

/** The kind of the thing that a path names. */
typedef enum platform_path_kind {
    /** The function failed. The error code tells the cause. */
    PLATFORM_PATH_KIND_UNKNOWN,
    /** Nothing has the path. */
    PLATFORM_PATH_KIND_NONE,
    /** A thing that is not a directory. */
    PLATFORM_PATH_KIND_FILE,
    /** A directory. */
    PLATFORM_PATH_KIND_DIRECTORY,
    /**
     * A link: a symbolic link, or a junction of Windows. Only `platform_directory_read_kind` gives this kind.
     * `platform_get_path_kind` gives the kind of the thing that the link leads to.
     */
    PLATFORM_PATH_KIND_LINK
} platform_path_kind;

/** An open directory. A `NULL` handle shows that the directory is not open. */
typedef struct platform_directory {
    /** The state of the directory. It is in the destination of `platform_open_directory`. */
    void* handle;
} platform_directory;

/**
 * Gives the kind of the thing that a path names. A path that nothing has is not a failure. For a link, the function
 * gives the kind of the thing that the link leads to.
 *
 * The function can fail with the codes of a path, and with `ERROR_CODE_FILE_ACCESS_DENIED`
 * and `ERROR_CODE_SYSTEM_FAILED`.
 *
 * @param path The path.
 * @return The kind, or `PLATFORM_PATH_KIND_UNKNOWN` on failure.
 */
SHMO_API platform_path_kind platform_get_path_kind(string path);

/**
 * Makes a directory. The directory that holds it must exist.
 *
 * The function can fail with the codes of a path, and with these error codes.
 * The code `ERROR_CODE_PATH_EXISTS` shows that a file or a directory has the path.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that a part of the path before the last one is
 * absent, or that it is not a directory.
 * The code `ERROR_CODE_FILE_ACCESS_DENIED` shows that the system does not permit a new directory
 * at that place.
 * The codes `ERROR_CODE_STORAGE_FULL` and `ERROR_CODE_SYSTEM_FAILED` show a failure of the system.
 *
 * @param path The path of the new directory. A separator at its end has no effect.
 * @return `TRUE` on success. `FALSE` on failure.
 */
SHMO_API bool32 platform_make_directory(string path);

/**
 * Gives the size of the destination that `platform_open_directory` needs.
 *
 * @param path The path of the directory. The function examines only the text of the path.
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` if the path has an error code of a path.
 */
SHMO_API usize platform_open_directory_size(string path);

/**
 * Opens a directory to read the names of its entries.
 *
 * The function can fail with these error codes, in addition to the codes of a path.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the size
 * that `platform_open_directory_size` gives.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an
 * address that the state permits. An address that a pointer permits is sufficient.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that nothing has the path.
 * The code `ERROR_CODE_PATH_NOT_DIRECTORY` shows that the path names a thing that is not a
 * directory.
 * The code `ERROR_CODE_FILE_ACCESS_DENIED` shows that the system does not permit the access.
 *
 * @param destination The block that receives the state of the directory. Keep it until the
 *        call of `platform_directory_close`.
 * @param path The path of the directory.
 * @return The open directory, or a directory that has a `NULL` handle on failure.
 */
SHMO_API platform_directory platform_open_directory(span destination, string path);

/**
 * Opens a directory to read the names of its entries, with the state of the directory in memory from an arena.
 * Do not reset the arena to a mark before the state until the call of `platform_directory_close`.
 *
 * The function can fail with the error codes of `platform_open_directory` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the result.
 * @param path The path of the directory.
 * @return The open directory, or a directory that has a `NULL` handle on failure.
 */
SHMO_API platform_directory platform_open_directory_in_arena(arena* memory, string path);

/**
 * Gives the size of the next name that `platform_directory_read` gives.
 *
 * @param directory The open directory.
 * @return The number of bytes. Zero shows that the directory has no more entries. On failure,
 *         the result is `PLATFORM_SIZE_INVALID`, with the codes of `platform_directory_read`.
 */
SHMO_API usize platform_directory_read_size(platform_directory directory);

/**
 * Gives the kind of the next entry of a directory. The entry stays the next entry, thus call the function before
 * the read of its name. The function does not go through a link. Thus a program can go through a tree of directories
 * that has a link to a directory above it.
 *
 * The systems give the kind together with the name. Only a file system that does not know the kind needs one more
 * access.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the handle is `NULL`.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 * On Linux, the codes `ERROR_CODE_FILE_NOT_FOUND` and `ERROR_CODE_FILE_ACCESS_DENIED` can occur
 * for a file system that does not know the kind.
 *
 * @param directory The open directory.
 * @return The kind: a file, a directory, or a link. `PLATFORM_PATH_KIND_NONE` shows that the directory has no more
 *         entries. On failure, the result is `PLATFORM_PATH_KIND_UNKNOWN`.
 */
SHMO_API platform_path_kind platform_directory_read_kind(platform_directory directory);

/**
 * Gives the name of the next entry of a directory. The function does not give the names `.`
 * and `..`. The sequence of the names comes from the system.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the handle or the data of the destination
 * is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the name.
 * The entry then stays the next entry.
 * The code `ERROR_CODE_PATH_INVALID` shows that the name is not text that UTF-8 can hold. The
 * function then goes to the entry after it, thus the next call gives the next name.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the name.
 * @param directory The open directory.
 * @return The name. After the last entry, the result is empty and has the data of the
 *         destination. On failure, the result is a `string` that has `NULL` data.
 */
SHMO_API string platform_directory_read(span destination, platform_directory directory);

/**
 * Gives the name of the next entry of a directory, in memory from an arena.
 *
 * The function can fail with the error codes of `platform_directory_read` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 * The entry then stays the next entry.
 *
 * @param memory The arena that gives the memory for the result.
 * @param directory The open directory.
 * @return The name. After the last entry, the result is empty. On failure, the result is a `string` that has
 *         `NULL` data.
 */
SHMO_API string platform_directory_read_in_arena(arena* memory, platform_directory directory);

/**
 * Closes a directory that `platform_open_directory` opened.
 *
 * @param directory The open directory. After the call, the handle is not correct.
 * @return `TRUE` on success. `FALSE` on failure, with `ERROR_CODE_ARGUMENT_INVALID` for a
 *         `NULL` handle, and `ERROR_CODE_SYSTEM_FAILED` for an error of the system.
 */
SHMO_API bool32 platform_directory_close(platform_directory directory);

/* ---------------------------------------------------------------------------------------------
 * The process
 * ------------------------------------------------------------------------------------------ */

/**
 * Gives the size of the destination that `platform_get_process_path` needs.
 *
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize platform_get_process_path_size(void);

/**
 * Gives the path of the executable file of the process. The character `/` divides its parts.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the path.
 * The code `ERROR_CODE_PATH_TOO_LONG` shows that the path has too many bytes.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the path.
 * @return The path, or a `string` that has `NULL` data on failure.
 */
SHMO_API string platform_get_process_path(span destination);

/**
 * Gives the path of the executable file of the process, in memory from an arena. The character `/` divides its parts.
 *
 * The function can fail with the error codes of `platform_get_process_path` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the result.
 * @return The path, or a `string` that has `NULL` data on failure.
 */
SHMO_API string platform_get_process_path_in_arena(arena* memory);

/**
 * Gives the size of the destination that `platform_get_working_directory` needs.
 *
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize platform_get_working_directory_size(void);

/**
 * Gives the complete path of the working directory of the process. Each relative path starts there.
 *
 * The character `/` divides the parts of the path. The path has no `/` at its end, unless it is the root of a file
 * system or of a drive.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the path.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that a different program removed the directory. Only Linux gives it.
 * The code `ERROR_CODE_PATH_TOO_LONG` shows that the path has too many bytes.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the path.
 * @return The path, or a `string` that has `NULL` data on failure.
 */
SHMO_API string platform_get_working_directory(span destination);

/**
 * Gives the complete path of the working directory of the process, in memory from an arena.
 *
 * The function can fail with the error codes of `platform_get_working_directory` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the result.
 * @return The path, or a `string` that has `NULL` data on failure.
 */
SHMO_API string platform_get_working_directory_in_arena(arena* memory);

/**
 * Gives the size of the destination that `platform_get_environment` needs.
 *
 * @param name The name of the environment variable.
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize platform_get_environment_size(string name);

/**
 * Gives the value of an environment variable of the process.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows a destination with `NULL` data, or a name that
 * is not correct. A correct name has 1 to `PLATFORM_PATH_SIZE_MAX` bytes, and no zero byte or `=`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the value.
 * The code `ERROR_CODE_VARIABLE_NOT_FOUND` shows that the process has no variable with the name.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the value.
 * @param name The name of the variable. On Windows, the case of a letter in the name has no effect.
 * @return The value, or a `string` that has `NULL` data on failure. An empty value has the
 *         data of the destination.
 */
SHMO_API string platform_get_environment(span destination, string name);

/**
 * Gives the value of an environment variable of the process, in memory from an arena.
 *
 * The function can fail with the error codes of `platform_get_environment` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the result.
 * @param name The name of the variable. On Windows, the case of a letter in the name has no effect.
 * @return The value, or a `string` that has `NULL` data on failure. An empty value has data that is not
 *         `NULL`.
 */
SHMO_API string platform_get_environment_in_arena(arena* memory, string name);

/**
 * Gives the size of the destination that `platform_list_environment` needs.
 *
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize platform_list_environment_size(void);

/**
 * Lists the environment variables of the process.
 *
 * Each `string` has the form `NAME=value`. The name has the letters of the environment, also on
 * Windows, where the case of a letter in a name has no effect. The sequence is the one of the
 * environment. The list has each variable that `platform_get_environment` can give.
 *
 * The function writes one `string` for each variable at the start of the destination, and the bytes
 * of the variables after the `string` objects.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result. A
 * different thread can change the environment after the call of the size function.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an address that
 * a `string` permits.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the `string` objects and the bytes of the variables.
 * @return The variables, or a `string_list` that has `NULL` data on failure. A list that has no
 *         variables has the data of the destination.
 */
SHMO_API string_list platform_list_environment(span destination);

/**
 * Lists the environment variables of the process, in memory from an arena. The result has the layout of the result of
 * `platform_list_environment`.
 *
 * The function can fail with the error codes of `platform_list_environment` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the result.
 * @return The variables, or a `string_list` that has `NULL` data on failure.
 */
SHMO_API string_list platform_list_environment_in_arena(arena* memory);

/**
 * The function that runs a program. `main` has this type.
 *
 * @param args The arguments of the command line in UTF-8. A list that has `NULL` data shows
 *        that the platform layer could not collect the arguments. The error code then gives the
 *        cause: `ERROR_CODE_ARGUMENTS_TOO_MANY` for a process that has more than
 *        `PLATFORM_ARGUMENT_COUNT_MAX` arguments.
 * @return The exit status of the process.
 */
typedef i32 (*platform_main_function)(string_list args);

/**
 * Runs a program, and then stops the process with the result of the program as its exit status.
 * The start code of each executable calls this function one time. This function does not return.
 *
 * The function collects the arguments of the command line and gives them to the function of
 * the program. If the process has more than `PLATFORM_ARGUMENT_COUNT_MAX` arguments, the
 * function sets the error code `ERROR_CODE_ARGUMENTS_TOO_MANY`. It then calls the function of the
 * program with a list that has `NULL` data. A program that does not read its arguments thus
 * runs with each number of arguments. A program that reads them must examine the list first.
 *
 * @param function The function of the program, usually `main`.
 * @param stack On Linux, the address that the stack pointer has when the process starts. The
 *        arguments are there. On Windows, the function does not read this value.
 */
SHMO_API COMPILER_NO_RETURN void platform_process_run(platform_main_function function, const void* stack);

/**
 * Stops the process immediately. This function does not return.
 *
 * @param exit_code The status that the process gives to the operating system.
 */
SHMO_API COMPILER_NO_RETURN void platform_process_exit(i32 exit_code);

/**
 * Tells if a debugger controls the process. A program can then stop at a defect with the instruction for a breakpoint.
 * With no debugger, that instruction ends the process.
 *
 * A debugger can start and stop its control at each moment. Thus the result is the state during the call. On Linux,
 * each program that traces the process counts as a debugger, such as `strace`.
 *
 * @return `TRUE` if a debugger controls the process. `FALSE` if no debugger does, and if the system cannot tell. The
 *         function does not change the error code.
 */
SHMO_API bool32 platform_process_has_debugger(void);

/**
 * Makes the process go on when a user interrupts the program of the terminal.
 *
 * The function is for a program that waits for a child. Ctrl+C goes to each program that uses the terminal. The child
 * can use it for its own work, or it can stop. This process then waits until the child stops, and it can do its last
 * work. There is no function that takes the effect back.
 *
 * On Windows, the process ignores Ctrl+C and Ctrl+Break. On Linux, it ignores the signals SIGINT and SIGQUIT.
 *
 * Call the function after the start of the child. On Linux, a child that starts after the call also ignores the two
 * signals, until it sets a function for them. On Windows, the call has no effect on a child.
 *
 * @return `TRUE` on success. `FALSE` on failure, with `ERROR_CODE_SYSTEM_FAILED`.
 */
SHMO_API bool32 platform_process_ignore_interrupts(void);

/**
 * Gives the arguments of the command line in UTF-8 to a program that uses the C runtime library.
 * The C function `main` of such a program calls it with its two parameters. The list and the
 * bytes of its strings stay in memory until the process stops. Call the function one time.
 *
 * On Linux, the list refers to the bytes of `texts`. On Windows, the function does not read
 * `texts`, because the C runtime library does not give them in UTF-8. It divides the command
 * line of the process.
 *
 * @param count The number of arguments, from the first parameter of `main`.
 * @param texts The arguments, from the second parameter of `main`.
 * @return The arguments. A list that has `NULL` data shows a failure. The error code then gives
 *         the cause: `ERROR_CODE_ARGUMENTS_TOO_MANY` for more than `PLATFORM_ARGUMENT_COUNT_MAX`
 *         arguments, and `ERROR_CODE_ARGUMENT_INVALID` for a negative count, or for `NULL` texts
 *         on Linux.
 */
SHMO_API string_list platform_make_process_arguments(i32 count, const char* const* texts);

/* ---------------------------------------------------------------------------------------------
 * Other programs
 * ------------------------------------------------------------------------------------------ */

/** A process that `platform_child_start` started. A `NULL` handle shows that no process started. */
typedef struct platform_child {
    /** The identity of the process for the system. */
    void* handle;
} platform_child;

/** The exit status of a child that a signal stopped is this value plus the number of the signal. Only Linux gives it.
 */
#define PLATFORM_CHILD_EXIT_SIGNAL_BASE 128

/**
 * Gives the size of the destination that `platform_find_program` needs.
 *
 * @param name The name or the path of the program.
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize platform_find_program_size(string name);

/**
 * Finds the executable file of a program.
 *
 * A name that contains a `/` is a path. The result is that path if it names a file. On
 * Windows, a `\` also makes a path. Each other name is the name of a file in a directory of
 * the environment variable `PATH`. The function examines the directories in their sequence, and it
 * goes past a directory that is not a complete path. Thus the working directory has no effect.
 * On Windows, a name with no `.` gets the extension `.exe`. On Linux, the file must be
 * executable. On Windows, the character `/` divides the parts of the result.
 *
 * The function can fail with these error codes, in addition to the codes of a path.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the path.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that no file has the path, or that no directory
 * of `PATH` has an executable file with the name.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param destination The block that receives the path.
 * @param name The name or the path of the program.
 * @return The path of the executable file, or a `string` that has `NULL` data on failure.
 */
SHMO_API string platform_find_program(span destination, string name);

/**
 * Finds the executable file of a program as `platform_find_program` does, and gives its path in memory from an arena.
 * The function examines the directories of `PATH` one time.
 *
 * The function can fail with the error codes of `platform_find_program` that do not depend on
 * the destination, and with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 *
 * @param memory The arena that gives the memory for the result.
 * @param name The name or the path of the program.
 * @return The path of the executable file, or a `string` that has `NULL` data on failure.
 */
SHMO_API string platform_find_program_in_arena(arena* memory, string name);

/**
 * What a child gets in place of a part of this process. A member that is zero changes nothing, thus
 * `platform_child_options_make` gives a value with no change.
 */
typedef struct platform_child_options {
    /**
     * More variables for the environment of the child. Each text has the form `NAME=value`.
     *
     * The child also gets each variable of this process whose name is not in the list. On Windows, the case of the
     * letters of a name has no effect. If a name is in the list two times, the last text counts. The value can be
     * empty: the child then has the variable, with an empty value. The value can contain a `=`.
     */
    string_list variables;
    /**
     * The working directory of the child. An empty text gives the child the one of this process. A relative path starts
     * at the working directory of this process.
     *
     * The directory has no effect on the path of the program. A relative path of the program also starts at the working
     * directory of this process.
     */
    string directory;
    /**
     * The handle of the `io_file` that is the standard input stream of the child. `NULL` gives the child the stream
     * of this process.
     */
    void* input;
    /** The handle of the standard output stream of the child, as `input`. */
    void* output;
    /** The handle of the standard error stream of the child, as `output`. The two can have one handle. */
    void* error;
} platform_child_options;

/** Gives the options of a child that gets the environment and the streams of this process. */
static inline platform_child_options platform_child_options_make(void) {
    platform_child_options options;

    options.variables = string_list_make(NULL, 0);
    options.directory = string_make(NULL, 0);
    options.input = NULL;
    options.output = NULL;
    options.error = NULL;
    return options;
}

/**
 * Gives the size of the destination that `platform_child_start` needs.
 *
 * With variables in the options, the size depends on the environment of this process.
 *
 * @param path The path of the executable file.
 * @param arguments The arguments after the name of the program.
 * @param options What the child gets in place of a part of this process.
 * @return The number of bytes, or `PLATFORM_SIZE_INVALID` on failure.
 */
SHMO_API usize platform_child_start_size(string path, string_list arguments, platform_child_options options);

/**
 * Starts a program in a new process, the child. The function does not wait for the child.
 *
 * The child gets the path as its first argument, and then the arguments. It gets the
 * environment variables, the working directory, and the three standard streams of this process.
 * The options can change each of the three.
 * The function uses the destination only during the call.
 *
 * The function can fail with these error codes, in addition to the codes of a path. The path of the program and the
 * directory of the options can give the codes of a path.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`. It
 * also shows an argument or a variable that has `NULL` data and bytes, or that contains a zero
 * byte. It shows a variable that has no `=` or no name, and a stream that is not an open file. On
 * Windows, it also shows an argument or a variable that is not correct UTF-8.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination is smaller than the size
 * that `platform_child_start_size` gives.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an
 * address that a pointer permits.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the path, a list, an
 * argument, a variable, or the directory.
 * The code `ERROR_CODE_INPUT_TOO_LARGE` shows a command line that the system does not accept.
 * The code `ERROR_CODE_FILE_NOT_FOUND` shows that no file has the path, or that the directory of the options is not a
 * directory.
 * The code `ERROR_CODE_FILE_ACCESS_DENIED` shows that the system does not permit the start.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system, for example a file that
 * is not an executable. On Windows, a batch file is not a program for the function. A path that
 * ends with `.bat` or `.cmd` gives this code, also from the size function.
 *
 * @param destination The block for the work of the function.
 * @param path The path of the executable file. `platform_find_program` gives it from a name.
 * @param arguments The arguments after the name of the program, in UTF-8.
 * @param options What the child gets in place of a part of this process.
 * @return The child, or a child that has a `NULL` handle on failure.
 */
SHMO_API platform_child platform_child_start(span destination, string path, string_list arguments,
                                             platform_child_options options);

/**
 * Starts a program in a new process as `platform_child_start` does. The function takes the memory for its work from an
 * arena, and it gives the memory back before it returns.
 *
 * The function can fail with the error codes of `platform_child_start` that do not depend on the destination, and with
 * these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the arena is `NULL`.
 * The code `ERROR_CODE_ARENA_FULL` shows that the arena has too few free bytes.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the path, a list, an argument, a variable, or the directory is in the
 * free bytes of the arena.
 *
 * @param memory The arena that gives the memory for the work of the function.
 * @param path The path of the executable file. `platform_find_program_in_arena` gives it from a name.
 * @param arguments The arguments after the name of the program, in UTF-8.
 * @param options What the child gets in place of a part of this process.
 * @return The child, or a child that has a `NULL` handle on failure.
 */
SHMO_API platform_child platform_child_start_in_arena(arena* memory, string path, string_list arguments,
                                                      platform_child_options options);

/**
 * Waits until a child stops, and gives its exit status. After the call, the handle of the
 * child is not correct, also on failure.
 *
 * On Linux, a child that a signal stopped gives `PLATFORM_CHILD_EXIT_SIGNAL_BASE` plus the
 * number of the signal.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the handle or the destination of the
 * status is `NULL`.
 * The code `ERROR_CODE_SYSTEM_FAILED` shows an error of the system.
 *
 * @param child The child that `platform_child_start` gave.
 * @param exit_status The object that receives the exit status of the child.
 * @return `TRUE` on success. `FALSE` on failure.
 */
SHMO_API bool32 platform_child_wait(platform_child child, i32* exit_status);

#endif
