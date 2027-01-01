# Platform layer

The platform layer is the interface between the library and the operating system. Each operating system has one C source file. That file defines the functions of `platform.h` and the system functions of `file_io.h`. All other files use only the headers.

The platform layer runs the program. It collects the arguments of the command line, and it calls the function `main` of the program.

The platform layer also gives access to memory, to directories, and to facts about the process. The functions for files and for the standard streams are in the io module. Refer to [File input and output](file-io.md).

## Files

| File | Library | Contents |
| --- | --- | --- |
| `include/shmo/platform.h` | `shmo` | The interface |
| `include/shmo/start.h` | `shmo_start` | The declarations of the entry point and of the function `main` |
| `src/platform_windows.c` | `shmo` | The code for Windows |
| `src/platform_linux.c` | `shmo` | The code for Linux |
| `src/platform_linux_<processor>.S` | `shmo` | The functions for one processor family on Linux that C cannot express |
| `src/start_windows.c` | `shmo_start` | The entry point for Windows |
| `src/start_linux_<processor>.S` | `shmo_start` | The entry point for one processor family on Linux |
| `src/image_windows_thread.c` | `shmo`, `shmo_start` | The directory of the thread-local objects of a Windows image |
| `src/image_windows_x86.S` | `shmo`, `shmo_start` | The thread-local symbol for Clang on 32-bit x86 Windows |
| `src/image_windows_msvc_x86.asm` | `shmo`, `shmo_start` | The thread-local symbol for MSVC on 32-bit x86 Windows |
| `src/image_windows_float.c` | `shmo`, `shmo_runtime`, `shmo_start` | The mark of a Windows image that uses floating-point numbers |

`CMakeLists.txt` selects the source files from the target operating system. `shmo` is a shared library. `shmo_start` is a static library, the start library. Refer to [Build](build.md).

| Test file | Contents |
| --- | --- |
| `tests/argument_test.c` | The test program for the arguments |
| `tests/argument_count.cmake` | The script that starts a program with a number of arguments |
| `tests/platform_test.c` | The test program for files, streams, memory, directories, and the process |
| `tests/platform_run.cmake` | The script that starts the test program of the platform layer in an empty working directory |
| `tests/c_runtime_test.c` | A test program that uses the C runtime library together with the library |
| `tests/child_test.c` | The test program for the functions that find and start other programs |
| `tests/debugger_test.c` | The test program for `platform_process_has_debugger` |

## Interface

| Function | Operation |
| --- | --- |
| `platform_process_run` | Collects the arguments of the command line, calls the function of the program, and stops the process with its result |
| `platform_process_exit` | Stops the process immediately and gives an exit status to the operating system |
| `platform_process_has_debugger` | Tells if a debugger controls the process |
| `platform_process_ignore_interrupts` | Makes the process go on when a user interrupts the program of the terminal |
| `platform_allocate_memory` | Gets a block of memory from the system |
| `platform_reserve_memory` | Gets a block of addresses from the system, with no usable byte |
| `platform_memory_commit` | Makes the first bytes of a reserved block usable |
| `platform_memory_release` | Gives a block of memory back to the system |
| `platform_get_path_kind` | Tells if a path names a file, a directory, or nothing |
| `platform_make_directory` | Makes a directory |
| `platform_open_directory_size` | Gives the size of the state of an open directory |
| `platform_open_directory` | Opens a directory, and writes its state into a destination |
| `platform_open_directory_in_arena` | Opens a directory, and takes the memory for its state from an arena |
| `platform_directory_read_size` | Gives the size of the next name of a directory |
| `platform_directory_read_kind` | Tells if the next entry of a directory is a file, a directory, or a link |
| `platform_directory_read` | Gives the next name of a directory |
| `platform_directory_read_in_arena` | Gives the next name of a directory in memory from an arena |
| `platform_directory_close` | Closes a directory |
| `platform_get_process_path_size` | Gives the size of the path of the executable file |
| `platform_get_process_path` | Gives the path of the executable file |
| `platform_get_process_path_in_arena` | Gives the path of the executable file in memory from an arena |
| `platform_get_working_directory_size` | Gives the size of the path of the working directory |
| `platform_get_working_directory` | Gives the path of the working directory |
| `platform_get_working_directory_in_arena` | Gives the path of the working directory in memory from an arena |
| `platform_get_environment_size` | Gives the size of the value of an environment variable |
| `platform_get_environment` | Gives the value of an environment variable |
| `platform_get_environment_in_arena` | Gives the value of an environment variable in memory from an arena |
| `platform_list_environment_size` | Gives the size of the list of the environment variables |
| `platform_list_environment` | Lists the environment variables, each as `NAME=value` |
| `platform_list_environment_in_arena` | Lists the environment variables in memory from an arena |
| `platform_make_process_arguments` | Gives the arguments of the command line to a program that uses the C runtime library |
| `platform_find_program_size` | Gives the size of the path of the executable file of a program |
| `platform_find_program` | Finds the executable file of a program, also in the directories of `PATH` |
| `platform_find_program_in_arena` | Finds the executable file as `platform_find_program` does, and gives its path in memory from an arena |
| `platform_child_options_make` | Gives the options of a child that gets the environment and the streams of the process |
| `platform_child_start_size` | Gives the size of the work block of `platform_child_start` |
| `platform_child_start` | Starts a program in a new process, the child |
| `platform_child_start_in_arena` | Starts a child, and takes the memory for its work from an arena |
| `platform_child_wait` | Waits until a child stops, and gives its exit status |

`start.h` declares two more functions. The start library defines `platform_process_start`, and the program defines `main`. Refer to [Start of a program](#start-of-a-program).

The functions follow the interface rules. Refer to [Interface rules](interface-rules.md). Each function that fails sets the error code of the thread. Each function examines its arguments before it calls the system.

| Macro | Value | Function |
| --- | --- | --- |
| `PLATFORM_PATH_SIZE_MAX` | 4095 | The largest number of bytes in a path |
| `PLATFORM_NAME_SIZE_MAX` | 765 | The largest number of bytes in the name of one entry of a directory |
| `PLATFORM_SIZE_INVALID` | `USIZE_MAX` | The result of a size function that fails. The io module also uses this value. |

`platform_main_function` is the type of the function of a program. `main` has this type.

```c
typedef i32 (*platform_main_function)(string_list args);
```

## Start of a program

A program has one of two forms.

| Form | Entry point | Function of the program | Source of the arguments |
| --- | --- | --- | --- |
| Without the C runtime library | `platform_process_start` in the start library | `i32 main(string_list args)` | The platform layer |
| With the C runtime library | The start code of the C runtime library | The C function `main` | The C runtime library |

A program without the C runtime library links `shmo`, `shmo_runtime`, and `shmo_start`. It includes `shmo/start.h`. A program with the C runtime library links only `shmo`. It does not include `shmo/start.h`. Refer to [Build](build.md).

A program without the C runtime library starts in these steps:

1. The loader of the system loads the executable and its shared libraries. It prepares the thread-local objects of the first thread. Refer to [Thread-local objects](#thread-local-objects).
2. The loader starts the executable at `platform_process_start`.
3. `platform_process_start` calls `platform_process_run` with the address of `main`. On Linux, it also gives the address of the first stack.
4. `platform_process_run` collects the arguments of the command line.
5. It calls `main` with the arguments.
6. It gives the result of `main` to `platform_process_exit`.

Only the start code calls `platform_process_run`. The function does not return.

`platform_process_exit` stops the process at once. In a program that uses the C runtime library, it does not do the work of the C function `exit`. For example, it does not call the functions that `atexit` records.

## The function `main`

```c
i32 main(string_list args);
```

`main` is the entry point of a program without the C runtime library. `start.h` declares it, and each such program defines it. Each test program of the library defines its own `main`.

The parameter `args` is a `string_list`. Refer to [String utilities](string-utilities.md). Each string is one argument of the command line in UTF-8. The first string is usually the name of the program. The list and the bytes of its strings stay in memory until the process stops.

On Linux, a program can start a process without arguments. The list is then empty. Linux does not examine the bytes of an argument, thus an argument can contain bytes that are not UTF-8.

A list that has `NULL` data shows that the platform layer could not collect the arguments. The error code of the thread then gives the cause. Refer to [Arguments](#arguments). A program that reads its arguments must examine the list first.

The result of `main` is the exit status of the process. Zero shows success.

The program does not contain the C runtime library. Thus the C compiler has no rule for the parameters of `main`.

GCC and Clang for MinGW and Cygwin add a call to `__main` at the start of `main`. The C runtime library usually supplies that function. `start_windows.c` defines it, and the function does nothing. The macro `COMPILER_HAS_MAIN_START` tells if the C compiler adds the call. Refer to [Base layer](base-layer.md).

## Arguments

Each platform layer has a static object for the list of arguments. The object has `PLATFORM_ARGUMENT_COUNT_MAX` strings. The platform layer gets no memory from the operating system for the arguments.

| Macro | Value | Function |
| --- | --- | --- |
| `PLATFORM_ARGUMENT_COUNT_MAX` | 4096 | The largest number of arguments. The name of the program is one of them. |
| `PLATFORM_EXIT_ARGUMENTS_REFUSED` | 2 | The exit status of a program that stops because it has too many arguments. The platform layer does not use it. |

If a process has more arguments than the limit, `platform_process_run` sets the error code `ERROR_CODE_ARGUMENTS_TOO_MANY`. It then calls the function of the program with a list that has `NULL` data and no strings. Thus the limit applies only to a program that reads its arguments:

- A program that does not read its arguments runs with each number of arguments.
- A program that reads its arguments examines the list first. If the list has `NULL` data, the program usually stops with the exit status `PLATFORM_EXIT_ARGUMENTS_REFUSED`.

```c
i32 main(string_list args) {
    if (args.data == NULL) {
        return PLATFORM_EXIT_ARGUMENTS_REFUSED;
    }
    ...
}
```

| System | Source of the arguments | Bytes of the arguments |
| --- | --- | --- |
| Windows | The command line from `GetCommandLineW`. The platform layer divides it. | In the static object, after the list |
| Linux | The first stack of the process. The kernel divides the arguments. | On the first stack |

In a program that uses the C runtime library, the platform layer does not collect the arguments. The limit does not apply to such a program.

## Paths

A path is UTF-8 text with no terminator, as an argument of `main` is. The character `/` divides the parts of a path on each system. Windows also accepts `\`. A relative path starts at the working directory of the process.

These paths are failures:

| Path | Error code |
| --- | --- |
| A path that has bytes and `NULL` data | `ERROR_CODE_ARGUMENT_INVALID` |
| An empty path | `ERROR_CODE_PATH_INVALID` |
| A path that contains a zero byte | `ERROR_CODE_PATH_INVALID` |
| A path that has more than `PLATFORM_PATH_SIZE_MAX` bytes | `ERROR_CODE_PATH_TOO_LONG` |
| On Windows, a path that is not correct UTF-8, or that contains a character that Windows does not permit | `ERROR_CODE_PATH_INVALID` |

Linux does not examine the bytes of a path. Thus, on Linux, a path that is not correct UTF-8 is a correct path.

A path below a file, such as `notes.txt/part`, names nothing. So does the path of a file with a separator after it, such as `notes.txt/`. On each system, a function gives the same result for such a path as for a path that does not exist.

The functions of the io module use the same rules for a path. Refer to [File input and output](file-io.md).

## Memory

`platform_allocate_memory` gets a block of memory from the system. It is an allocator, which the interface rules permit. Each byte of the block is zero. The block starts at the start of a page. Thus each type can have its address.

`platform_reserve_memory` gets a block of addresses from the system. It is also an allocator. No byte of the block is usable, and the system gives no memory to the block. The block starts at the start of a page.

`platform_memory_commit` makes the first bytes of a reserved block usable. The system gives memory to those bytes. Each byte that becomes usable is zero. A byte that was usable before keeps its value. Thus a program can reserve a large block, and make its bytes usable when it needs them.

The type of `platform_memory_commit` is `arena_commit_function`, thus an arena can use it. Refer to [Base layer](base-layer.md#reserved-arena).

`platform_memory_release` gives the block back to the system. Give it the `span` that `platform_allocate_memory` or `platform_reserve_memory` gave, with the same data and the same size.

| Failure | Error code |
| --- | --- |
| The size is zero. | `ERROR_CODE_ARGUMENT_INVALID` |
| The system has no block of that size. | `ERROR_CODE_MEMORY_UNAVAILABLE` |
| The commit gets a block that has `NULL` data, or a size that is larger than the block. | `ERROR_CODE_ARGUMENT_INVALID` |
| The system does not make the bytes usable. | `ERROR_CODE_MEMORY_UNAVAILABLE` |
| The release gets a block that has `NULL` data, or a block that the system refuses. Windows refuses each block that it does not know. Linux refuses only a block that does not start at a page: the release of whole pages that have no block gives success. | `ERROR_CODE_ARGUMENT_INVALID` |

## Directories

`platform_get_path_kind` gives the kind of the thing that a path names.

| Kind | Meaning |
| --- | --- |
| `PLATFORM_PATH_KIND_UNKNOWN` | The function failed. The error code tells the cause. |
| `PLATFORM_PATH_KIND_NONE` | Nothing has the path. This result is not a failure. |
| `PLATFORM_PATH_KIND_FILE` | A thing that is not a directory |
| `PLATFORM_PATH_KIND_DIRECTORY` | A directory |
| `PLATFORM_PATH_KIND_LINK` | A symbolic link, or a junction of Windows. `platform_get_path_kind` never gives this kind: it gives the kind of the thing that the link leads to. |

`platform_make_directory` makes one directory. It does not make the directories that hold the new one. A program that needs them makes each part of the path, from the first part.

| Failure of `platform_make_directory` | Error code |
| --- | --- |
| A file or a directory has the path. | `ERROR_CODE_PATH_EXISTS` |
| A part of the path before the last one does not exist, or it is not a directory. | `ERROR_CODE_FILE_NOT_FOUND` |
| The system does not permit a new directory at that place. | `ERROR_CODE_FILE_ACCESS_DENIED` |

`platform_directory` is an open directory. Its state is in the destination of `platform_open_directory`. Thus keep that destination until the call of `platform_directory_close`. The destination must start at an address that a pointer permits.

`platform_directory_read` gives one name for each call. It does not give the names `.` and `..`. The sequence of the names comes from the system. After the last name, the result is empty and has the data of the destination.

If the destination is too small for a name, the function fails with `ERROR_CODE_SPAN_TOO_SMALL`. The entry then stays the next entry. `platform_directory_read_size` gives the size of the next name, or zero after the last name. A destination of `PLATFORM_NAME_SIZE_MAX` bytes is sufficient for each name.

`platform_directory_read_kind` gives the kind of the next entry, and the entry stays the next entry. After the last entry, the kind is `PLATFORM_PATH_KIND_NONE`. The function does not go through a link. Thus a program can go through a tree that has a link to a directory above it. The program goes only into the entries of the kind `PLATFORM_PATH_KIND_DIRECTORY`.

The systems give the kind together with the name. Thus a program that needs the kind of each entry does not need `platform_get_path_kind`, which examines each path on the disk.

`platform_open_directory_in_arena` keeps the state in an arena, thus do not give that memory back before the call of `platform_directory_close`. `platform_directory_read_in_arena` can take the memory for the names from the same arena. If the arena is too small for a name, the entry stays the next entry.

This example reads all names of a directory.

```c
platform_directory directory = platform_open_directory_in_arena(memory, path);

if (directory.handle == NULL) {
    return error_code_get();
}
while (TRUE) {
    string name = platform_directory_read_in_arena(memory, directory);

    if ((name.data == NULL) || (name.size == 0)) {
        break;
    }
    /* Use the name. */
}
platform_directory_close(directory);
```

| Failure of `platform_open_directory` | Error code |
| --- | --- |
| The destination has `NULL` data. | `ERROR_CODE_ARGUMENT_INVALID` |
| The destination is smaller than the size that `platform_open_directory_size` gives. | `ERROR_CODE_SPAN_TOO_SMALL` |
| The destination does not start at an address that the state permits. | `ERROR_CODE_SPAN_MISALIGNED` |
| Nothing has the path. | `ERROR_CODE_FILE_NOT_FOUND` |
| The path names a thing that is not a directory. | `ERROR_CODE_PATH_NOT_DIRECTORY` |
| The system does not permit the access. | `ERROR_CODE_FILE_ACCESS_DENIED` |

## The process

`platform_get_process_path` gives the path of the executable file of the process. The character `/` divides its parts on each system.

`platform_get_working_directory` gives the complete path of the working directory. Each relative path of the process starts there. The path has no `/` at its end, unless it is the root of a file system or of a drive. On Linux, a different program can remove the directory during the run. The function then gives `ERROR_CODE_FILE_NOT_FOUND`.

`platform_get_environment` gives the value of an environment variable. A name must have 1 to `PLATFORM_PATH_SIZE_MAX` bytes, and no zero byte and no `=`. A variable that the process does not have gives `ERROR_CODE_VARIABLE_NOT_FOUND`. A variable that has an empty value gives an empty result with the data of the destination.

On Windows, the case of a letter in the name has no effect. On Linux, the case has an effect.

`platform_list_environment` gives each variable that `platform_get_environment` can give, in the sequence of the environment. Each text has the form `NAME=value`. The name has the letters that the environment has: on Windows, a program sees `Path` or `PATH`. A program that compares names with their case needs these letters. The list does not have these texts:

- A text with no name before the `=`. A command window of Windows keeps the working directory of each drive in such a text: `=C:=C:\work`.
- On Windows, a text that UTF-8 cannot hold, because one half of a pair of UTF-16 units is absent.

`platform_process_has_debugger` tells if a debugger controls the process. A program can then stop at a defect, and its user sees the state in the debugger. A debugger can start and stop its control at each moment, thus the result is the state during the call. The function does not change the error code. It gives `FALSE` if the system cannot tell.

### Arguments of a program with the C runtime library

In a program with the C runtime library, `platform_process_run` does not run. The C function `main` gets the arguments from the C runtime library. It gives its two parameters to `platform_make_process_arguments`. That function gives the arguments as a `string_list` in UTF-8, with the limit of `platform_process_run`.

```c
int main(int argc, char** argv) {
    string_list args = platform_make_process_arguments(argc, (const char* const*)argv);

    if (args.data == NULL) {
        return PLATFORM_EXIT_ARGUMENTS_REFUSED;
    }
    ...
}
```

| System | Source of the arguments |
| --- | --- |
| Windows | The command line from `GetCommandLineW`. The function divides it as `platform_process_run` does. It does not read `argv`, because the C runtime library gives `argv` in the code page of the system, and not in UTF-8. |
| Linux | The bytes of `argv`. The function does not copy them. |

The list uses the static object of the arguments. Call the function one time.

## Other programs

A program can start a different program in a new process, the child. These steps start a child and wait for it:

1. `platform_find_program` gives the path of the executable file from a name, for example `clang`.
2. `platform_child_start` starts the child with that path and the arguments. The function does not wait.
3. `platform_child_wait` waits until the child stops, and gives its exit status.

```c
string found = platform_find_program_in_arena(memory, STRING_LITERAL("clang"));
platform_child child;
i32 status;

if (found.data == NULL) {
    return error_code_get();
}
child = platform_child_start_in_arena(memory, found, arguments, platform_child_options_make());
if ((child.handle == NULL) || !platform_child_wait(child, &status)) {
    return error_code_get();
}
```

### The path of a program

`platform_find_program` applies these rules:

- A name that contains `/` is a path. On Windows, a `\` also makes a path. The result is that path if it names a file.
- Each other name is the name of a file in a directory of `PATH`. The function examines the directories in their sequence, and the first file is the result.
- Only a complete path in `PATH` counts. The function goes past a relative directory, such as `.` or `tools`, and past an empty one. Thus a folder that becomes the working directory cannot supply a program. On Windows, `C:tools` and `\tools` depend on the process also, and they do not count.
- On Windows, a name with no `.` in its last part gets the extension `.exe`. The function does not read `PATHEXT`.
- On Windows, a directory of `PATH` can have quotation marks around it. The character `;` divides the directories.
- On Linux, the file in a directory of `PATH` must be executable. The character `:` divides the directories.
- On Windows, the character `/` divides the parts of the result.

The function gives `ERROR_CODE_FILE_NOT_FOUND` if no file agrees.

### The child

The child gets the path as its first argument, and then the arguments. The child also gets these parts of the process:

- The environment variables
- The working directory
- The three standard streams

The options can change a part of this list. Refer to [Options of a child](#options-of-a-child).

`platform_child_start` uses its destination only during the call. The destination must start at an address that a pointer permits. `platform_child_start_size` gives its size. The path, the lists, the arguments, the variables, and the directory must not have bytes in the destination. The function fails with `ERROR_CODE_SPAN_OVERLAP` for such an input. `platform_child_start_in_arena` takes the same memory from an arena, and gives it back before it returns.

`platform_child_wait` waits until the child stops. After the call, the handle of the child is not correct, also on failure. Call `platform_child_wait` one time for each child.

| Event | Result of the start | Result of the wait |
| --- | --- | --- |
| No file has the path. | `ERROR_CODE_FILE_NOT_FOUND` | None |
| The directory of the options does not exist, or it is not a directory. | `ERROR_CODE_FILE_NOT_FOUND` | None |
| The system does not permit the start. | `ERROR_CODE_FILE_ACCESS_DENIED` | None |
| The file is not a program for the system. | `ERROR_CODE_SYSTEM_FAILED` | None |
| The child stops with an exit status. | A child | The exit status |
| A signal stops the child on Linux. | A child | `PLATFORM_CHILD_EXIT_SIGNAL_BASE` (128) plus the number of the signal |

On Linux, the list of variables comes from the first stack of the process, or from the C runtime library. Refer to [Environment on Linux](#environment-on-linux).

### Options of a child

`platform_child_options` tells what a child gets in place of a part of the process. A member that is zero changes nothing. `platform_child_options_make` gives a value with no change.

| Member | Contents |
| --- | --- |
| `variables` | More variables for the environment, each in the form `NAME=value` |
| `directory` | The working directory. An empty text gives the child the one of the process. |
| `input` | The handle of the `io_file` that is the standard input stream of the child |
| `output` | The handle of the `io_file` that is the standard output stream of the child |
| `error` | The handle of the `io_file` that is the standard error stream of the child |

These rules apply to the variables:

- The child gets each variable of the list, and each variable of the process whose name is not in the list.
- On Windows, the case of a letter in a name has no effect. On Linux, the case has an effect.
- If a name is in the list two times, the last text counts.
- The name ends before the first `=`. The value can have more of them.
- The value can be empty. The child then has the variable with an empty value. An option cannot remove a variable.
- A text with no `=`, with no name, or with a zero byte gives `ERROR_CODE_ARGUMENT_INVALID`. On Windows, a text that is not correct UTF-8 gives it also.

With variables, the work block also holds the environment of the child. Thus its size depends on the environment of the process.

These rules apply to the directory:

- A relative path starts at the working directory of the process.
- The directory has no effect on the path of the program. A relative path of the program also starts at the working directory of the process.
- The first argument of the child is the path of the program, as the caller gives it. In a different directory, a relative path there does not lead to the program.
- A path that is not a correct path gives its error code also from `platform_child_start_size`.
- If the directory does not exist, no child starts.

Two streams can have one handle. A stream of the process can be a different stream of the child. A handle that is not an open file gives `ERROR_CODE_ARGUMENT_INVALID`.

`io_open_pipe` gives a pipe for the output of a child. Close the writer after the start, read the output to its end, and then wait for the child. Refer to [Pipes](file-io.md#pipes).

```c
platform_child_options options = platform_child_options_make();
io_file reader;
io_file writer;
platform_child child;
string output;

if (!io_open_pipe(&reader, &writer)) {
    return error_code_get();
}
options.output = writer.handle;
child = platform_child_start_in_arena(memory, path, arguments, options);
io_close(writer);
output = io_read_full_in_arena(memory, reader);
io_close(reader);
if ((child.handle == NULL) || !platform_child_wait(child, &status)) {
    return error_code_get();
}
```

`input` gives a child the reader of a pipe. The process then writes to the child while it runs. Close the reader after the start. When the process closes the writer, the child gets the end of its input. `io_is_ready` tells if the child wrote an answer. Refer to [Read with no wait](file-io.md#read-with-no-wait).

### An interruption during the wait

The key Ctrl+C interrupts each program that uses the terminal: the process and its child. A process stops there, unless it does something different. But a child can use Ctrl+C for its own work, as a debugger does. The process then stops first, and the child has no parent that waits for it.

`platform_process_ignore_interrupts` makes the process go on. It then waits until the child stops, and it can do its last work. There is no function that takes the effect back.

| System | What the process ignores | A child that starts after the call |
| --- | --- | --- |
| Windows | Ctrl+C and Ctrl+Break | No effect |
| Linux | The signals `SIGINT` and `SIGQUIT` | The child also ignores the signals, until it sets a function for them. |

Call the function after the start of the child. An interruption between the two calls stops the process and the child.

## Error codes

The platform layer and the io module change each error of the system into a code of `error_code.h`. Refer to [Interface rules](interface-rules.md).

| Code | Cause on Windows | Cause on Linux |
| --- | --- | --- |
| `ERROR_CODE_FILE_NOT_FOUND` | `ERROR_FILE_NOT_FOUND`, `ERROR_PATH_NOT_FOUND`, `ERROR_DIRECTORY`, and the two network path errors | `ENOENT`, `ENOTDIR` |
| `ERROR_CODE_FILE_ACCESS_DENIED` | `ERROR_ACCESS_DENIED`, a sharing or lock violation, `ERROR_WRITE_PROTECT` | `EACCES`, `EPERM`, `EROFS` |
| `ERROR_CODE_FILE_IS_DIRECTORY` | `ERROR_ACCESS_DENIED` for a path that names a directory | `EISDIR` |
| `ERROR_CODE_PATH_INVALID` | `ERROR_INVALID_NAME`, `ERROR_BAD_PATHNAME`, `ERROR_NO_UNICODE_TRANSLATION`, text that is not correct UTF-8 | None |
| `ERROR_CODE_PATH_TOO_LONG` | `ERROR_FILENAME_EXCED_RANGE` | `ENAMETOOLONG` |
| `ERROR_CODE_PATH_EXISTS` | `ERROR_ALREADY_EXISTS`, `ERROR_FILE_EXISTS`, and `ERROR_ACCESS_DENIED` for a new directory at the root of a drive | `EEXIST` |
| `ERROR_CODE_STORAGE_FULL` | `ERROR_DISK_FULL`, `ERROR_HANDLE_DISK_FULL` | `ENOSPC`, `EDQUOT`, `EFBIG` |
| `ERROR_CODE_MEMORY_UNAVAILABLE` | `ERROR_NOT_ENOUGH_MEMORY`, `ERROR_OUTOFMEMORY`, `ERROR_COMMITMENT_LIMIT` | `ENOMEM` |
| `ERROR_CODE_FILE_SIZE_UNKNOWN` | A file that is not a disk file | `ESPIPE`, and `EINVAL` from a seek |
| `ERROR_CODE_SIZE_OVERFLOW` | A size of 4 GiB or more on a 32-bit processor | `EOVERFLOW`, and a size of 4 GiB or more on a 32-bit processor |
| `ERROR_CODE_STREAM_UNAVAILABLE` | `GetStdHandle` gives no handle | None |
| `ERROR_CODE_ARGUMENT_INVALID` | `ERROR_INVALID_HANDLE`, and `ERROR_ACCESS_DENIED` for a read or a write in the incorrect mode | `EBADF` |
| `ERROR_CODE_VARIABLE_NOT_FOUND` | `ERROR_ENVVAR_NOT_FOUND` | No entry in the environment |
| `ERROR_CODE_SYSTEM_FAILED` | Each other error | Each other error |

`ERROR_CODE_SYSTEM_FAILED` is one code for many causes. The interface rules permit this exception for errors of the system only.

A read and a write of a file use some rules of their own. Refer to [File input and output](file-io.md#error-codes).

## Thread-local objects

The macro `THREAD_LOCAL` marks an object that has one copy for each thread. The error code of the thread is such an object. The linker puts the initial values of the thread-local objects of an image in one part of the image. Each thread needs a block of memory that contains a copy of that part.

On each system, the loader makes the block of the first thread. It does this before the entry point of the executable runs. Thus the platform layer does not prepare the thread-local objects. The loader needs data in the image. The C runtime library usually supplies that data. On Windows, the library and the start library supply it to an image without the C runtime library.

## Windows

The code calls the functions of the system library `kernel32`. It contains no code for one specific processor.

### Arguments on Windows

Windows gives the arguments as one text in UTF-16. `platform_windows.c` gets the text from `GetCommandLineW`, and it divides the text with `command_line_split`. Refer to [Command line](command-line.md).

`command_line_split` writes the list and the bytes of the arguments into one destination. A zero byte follows the bytes of each argument. Thus each argument is also a C string. The static object has memory for the two parts:

- `PLATFORM_ARGUMENT_COUNT_MAX` strings for the list.
- 102397 bytes for the arguments in UTF-8 and their zero bytes.

Windows permits a maximum of 32767 units in a command line. One unit gives a maximum of 3 bytes in UTF-8. Each of a maximum of `PLATFORM_ARGUMENT_COUNT_MAX` arguments adds one zero byte. Thus the bytes of the arguments always go into the object.

The platform layer counts the arguments with `command_line_split_count` before it divides the text. If the count is larger than the limit, it does not divide the text. The function of the program then gets a list that has `NULL` data.

### Entry point on Windows

Windows starts the executable at `platform_process_start` after it loads the libraries of the executable. `start_windows.c` defines the function. Windows gives the arguments as one text, thus the function gives `NULL` in place of a stack address to `platform_process_run`.

### Image objects on Windows

An image is an executable or a shared library. A Windows image without the C runtime library needs some objects that the C runtime library usually supplies. The library supplies them in these files.

| Object | File | Function |
| --- | --- | --- |
| `_tls_used`, `_tls_index`, `_tls_start`, `_tls_end` | `image_windows_thread.c` | The directory of the thread-local objects |
| `__tls_array` | `image_windows_x86.S`, `image_windows_msvc_x86.asm` | The position of the list of thread-local blocks on 32-bit x86 |
| `_fltused` | `image_windows_float.c` | The mark of an image that uses floating-point numbers |

The loader of Windows makes the thread-local block of each image for each thread. It does this for the first thread and for each thread that starts later. The loader reads the position of the initial values from a directory in the image.

| Object | Function |
| --- | --- |
| `_tls_used` | The directory. The linker looks for an object that has this name. |
| `_tls_index` | The loader writes the index of the block of the image to this object. |
| `_tls_start` | The first byte of the initial values. Its section is `.tls`. |
| `_tls_end` | The byte after the initial values. Its section is `.tls$ZZZ`. |

The linker sorts the sections by name. Thus the thread-local objects of all files of the image are between `_tls_start` and `_tls_end`.

The library `shmo` contains `image_windows_thread.c` for its own thread-local objects. The start library gives the file to each other image. The code of a thread-local object reads `_tls_index`. Thus the linker takes the file from the start library only for an image that has thread-local objects.

On 32-bit x86, code for a thread-local object reads the list of blocks from the data of its thread. MSVC and Clang take the position of the list from the address of the symbol `__tls_array`. C cannot define a symbol that has a constant address. Thus one assembly file for each of these compilers defines the symbol. `shmo` and the start library contain the file. GCC does not use the symbol.

The Microsoft linker looks for the object `_fltused` in each image that has floating-point code. The object has no other use. The libraries `shmo` and `shmo_runtime` contain `image_windows_float.c`. The start library gives the file to each other image.

### Memory, directories, and the process on Windows

Windows uses UTF-16 for each path, name, and value. `MultiByteToWideChar` changes a path from UTF-8, and `WideCharToMultiByte` changes a result back to UTF-8. The conversion of a path refuses text that is not correct UTF-8. The conversion of a name refuses a unit that UTF-8 cannot hold.

| Operation | Functions of `kernel32` |
| --- | --- |
| The process | `GetCommandLineW`, `ExitProcess`, `IsDebuggerPresent`, `SetConsoleCtrlHandler`, `GetModuleFileNameW`, `GetCurrentDirectoryW`, `GetEnvironmentVariableW` |
| Other programs | `CreateProcessW`, `GetStdHandle`, `DuplicateHandle`, `WaitForSingleObject`, `GetExitCodeProcess`, `CloseHandle`, `GetEnvironmentStringsW`, `FreeEnvironmentStringsW`, `CompareStringOrdinal` |
| Memory | `VirtualAlloc`, `VirtualFree` |
| Directories | `GetFileAttributesW`, `CreateDirectoryW`, `FindFirstFileW`, `FindNextFileW`, `FindClose` |

`platform_allocate_memory` calls `VirtualAlloc` with `MEM_RESERVE` and `MEM_COMMIT`. `platform_reserve_memory` calls it with `MEM_RESERVE` and `PAGE_NOACCESS`. `platform_memory_commit` calls it with `MEM_COMMIT` for the first bytes of the block. Windows keeps memory for a page only after `MEM_COMMIT`.

Windows gives `ERROR_INVALID_NAME` for a path with a separator after the name of a file. But if a part of the path is a junction, Windows ignores that separator. Thus each function that gets such a path first examines it with no separator at its end. If the shorter path names a file, the path names nothing.

`FindFirstFileW` gives the first entry when it opens the directory. Thus the state of a directory keeps the next entry until a read takes it. The pattern of the search is the path, a `\` if the path does not end with a separator or with `:`, and `*`. Thus a drive with no separator, such as `E:`, is the working directory of that drive. A path with the prefix `\\?\` keeps its form.

The entry of the search has the attributes and the tag of a reparse point. `platform_directory_read_kind` gives a link only when the macro `IsReparseTagNameSurrogate` accepts the tag. A file that a service keeps on a different computer also has a reparse point, and its tag is not that of a link.

A read that gives a name also moves the search to the next entry. If the system fails in that move, the read still gives its name, and the state keeps the error code. Each later read of the directory, and each later call of the size function, then fails with that code. A name that UTF-8 cannot hold gives `ERROR_CODE_PATH_INVALID`, and the read goes to the entry after it. Thus a later read gives the names after such a name.

`platform_get_process_path` and `platform_get_working_directory` change each `\` in the path into `/`.

`platform_process_ignore_interrupts` gives `SetConsoleCtrlHandler` a function. The system calls that function in a new thread. A child inherits the state that `SetConsoleCtrlHandler` sets with no function, but it does not inherit a function.

The name of an environment variable that is not correct UTF-8 gives `ERROR_CODE_ARGUMENT_INVALID`. A value that UTF-8 cannot hold gives `ERROR_CODE_SYSTEM_FAILED`.

`platform_child_start` makes the command line of the child with `command_line_join`. Refer to [Command line](command-line.md). The work block holds that command line. Windows accepts a command line of 32767 units or fewer, with the terminator. A longer command line gives `ERROR_CODE_INPUT_TOO_LARGE`.

A path that ends with `.bat` or `.cmd` gives `ERROR_CODE_SYSTEM_FAILED` from `platform_child_start` and from its size function. The letters can have each case, and spaces and periods after the extension do not change the result. Windows starts such a batch file with its command interpreter. The command interpreter reads the command line with rules of its own. Thus the child does not get the arguments as they are, and an argument can run as a command.

`CreateProcessW` gets the path of the file. Thus Windows does not search for the program. The system finds a relative path from the working directory of the process. It wants a complete path for the directory of the child, thus `GetFullPathNameW` makes that path complete. The child inherits copies of the three standard handles, or of the handles of the options. The files that the library opens are not inheritable, thus the child gets no handle of them.

Windows wants the variables of an environment in the sequence of their names, with no difference between the cases of a letter. The environment of the process has this sequence. Thus `platform_child_start` puts each new variable at its place. The time is the number of the variables of the process times the number of the new ones.

### Stack on Windows

The functions that change a path keep the text in a block on the stack. The block for the value of an environment variable has 64 KiB.

An executable reserves `SHMO_STACK_SIZE` bytes for its stack. The default value is 0x100000, which is 1 MiB. Windows gives a page to the stack when the code first touches the guard page below the stack. Thus a function with a stack frame of one page or more first calls the stack probe function of `shmo_runtime`. Refer to [Base layer](base-layer.md) and [Build](build.md).

## Linux

The library does not contain the C standard library, thus the code calls the kernel directly. The function `linux_system_call` does the call. It takes the number of the system call and six arguments.

### System calls on Linux

Each processor family has its own instruction for the call, its own registers, and its own system call numbers. C cannot express the instruction and the registers. Thus each processor family has one assembly file that defines `linux_system_call`. `platform_linux.c` declares the function and contains the numbers. The symbol is hidden. Thus the library does not export it.

| Processor | Assembly file | Instruction |
| --- | --- | --- |
| x64 | `platform_linux_x64.S` | `syscall` |
| 32-bit x86 | `platform_linux_x86.S` | `int 0x80` |
| ARM64 | `platform_linux_arm64.S` | `svc` |
| 32-bit ARM | `platform_linux_arm32.S` | `svc` |
| 64-bit RISC-V | `platform_linux_riscv.S` | `ecall` |
| 32-bit RISC-V | `platform_linux_riscv.S` | `ecall` |

The build gives all the assembly files to the assembler. Each file uses the fact macros of `compiler.h`, and it is empty for all other processors. For a processor that has no system call numbers in `platform_linux.c`, the build stops with an error message.

The C compiler is also the assembler. Thus the Linux build needs Clang or GCC.

The numbers come from the system call tables of the Linux kernel sources.

| System call | x64 | 32-bit x86 | 32-bit ARM | ARM64 and RISC-V |
| --- | --- | --- | --- | --- |
| `read` | 0 | 3 | 3 | 63 |
| `write` | 1 | 4 | 4 | 64 |
| `close` | 3 | 6 | 6 | 57 |
| `lseek`, or `_llseek` on a 32-bit processor | 8 | 140 | 140 | 62 |
| The memory map call | 9 | 192 | 192 | 222 |
| `munmap` | 11 | 91 | 91 | 215 |
| `getdents64` | 217 | 220 | 217 | 61 |
| `exit_group` | 231 | 252 | 248 | 94 |
| `openat` | 257 | 295 | 322 | 56 |
| `mkdirat` | 258 | 296 | 323 | 34 |
| `unlinkat` | 263 | 301 | 328 | 35 |
| `readlinkat` | 267 | 305 | 332 | 78 |
| `faccessat` | 269 | 307 | 334 | 48 |
| `clone` | 56 | 120 | 120 | 220 |
| `execve` | 59 | 11 | 11 | 221 |
| `waitid` | 247 | 284 | 280 | 95 |
| `pipe2` | 293 | 331 | 359 | 59 |
| `dup3` | 292 | 330 | 358 | 24 |
| `renameat`, or `renameat2` on RISC-V | 264 | 302 | 329 | 38 on ARM64, 276 on RISC-V |
| `getcwd` | 79 | 183 | 183 | 17 |
| `rt_sigaction` | 13 | 174 | 174 | 134 |
| `ppoll`, or `ppoll_time64` on 32-bit RISC-V | 271 | 309 | 336 | 73 on ARM64 and 64-bit RISC-V, 414 on 32-bit RISC-V |

| Flag of `openat` | Value | Exception |
| --- | --- | --- |
| Read | `0` | None |
| Write | `01` | None |
| Create | `0100` | None |
| Truncate | `01000` | None |
| Close on exec | `02000000` | None |
| Directory | `0200000` | `040000` on ARM64 and 32-bit ARM |
| Large file | `0100000` on 32-bit x86 and 32-bit RISC-V | `0400000` on 32-bit ARM. Zero on a 64-bit processor. |

Each call of `openat` uses the flags close on exec and large file.

### Entry point on Linux

The kernel loads the executable and the system dynamic loader, for example `/lib64/ld-linux-x86-64.so.2` on x64. The dynamic loader loads the shared libraries. Then it starts the entry point of the executable without a C function call. The stack pointer then points to the data that the kernel prepared for the process:

| Position | Contents |
| --- | --- |
| The address in the stack pointer | The number of arguments |
| The subsequent positions | One pointer to each argument. Each argument ends with a zero byte. |
| After the pointers | A null pointer |
| After the null pointer | One pointer to each environment variable, in the form `NAME=value`, and then a null pointer |

Each position has the size of a pointer.

A C function cannot read the stack pointer. Thus the start library has one assembly file for each processor family. Each file defines `platform_process_start`. That function does these operations:

1. It sets the frame pointer to zero. This marks the first frame of the program for a debugger.
2. It puts the address of `main` in the register of the first argument of a C function. It puts the address in the stack pointer in the register of the second argument. On 32-bit x86, it puts the two values on the stack.
3. It aligns the stack for a C function. On ARM64, the stack has that alignment when the process starts.
4. It calls `platform_process_run`.

| Processor | Assembly file |
| --- | --- |
| x64 | `start_linux_x64.S` |
| 32-bit x86 | `start_linux_x86.S` |
| ARM64 | `start_linux_arm64.S` |
| 32-bit ARM | `start_linux_arm32.S` |
| 64-bit RISC-V and 32-bit RISC-V | `start_linux_riscv.S` |

`platform_process_run` is in `platform_linux.c`. It reads the number of arguments and the pointers. If the number is larger than the limit, the function of the program gets a list that has `NULL` data. Else the function makes the list with `string_list_from_terminated`. Refer to [String utilities](string-utilities.md). Then it calls the function of the program.

The list refers to the bytes that the kernel put on the first stack. The platform layer does not copy them.

The executable has a fixed address. The kernel sets the size of the stack.

On RISC-V, the start code of the C runtime library sets the global pointer register. An executable without the C runtime library does not contain that code. Thus the build tells the linker not to use that register.

### Environment on Linux

`platform_get_environment` and `platform_list_environment` read a list of C strings of the form `NAME=value`. A null pointer follows the last string. The list comes from one of three sources:

| Code | Source of the list |
| --- | --- |
| In a process with the C runtime library | The object `environ` of the C runtime library |
| After `platform_process_run` of the same copy of shmo | The pointers after the arguments on the first stack. The function keeps their address. |
| Each other code | The file `/proc/self/environ` of the kernel |

`platform_linux.c` declares `environ` with `COMPILER_WEAK`. If no image of the process defines `environ`, its address is `NULL`. The function then uses the list from the first stack.

The last row is for a shared library that has its own copy of shmo, in a program without the C runtime library. The program starts its own copy, and the copy of the library has no start. The function then reads the file at each call, and gives the memory back. Thus the threads of the process share no state. If the process has no such file, the environment is empty.

The C runtime library changes `environ` when the program sets a variable. The two functions read `environ` at each call. Thus they give the value that the program set.

### Thread-local objects on Linux

The dynamic loader makes the thread-local block of the first thread before the entry point of the executable runs. The block holds the objects of the executable and of each library that the loader loads at the start.

A program that links the static libraries without the C runtime library has no interpreter. The kernel starts it, and no dynamic loader runs. Thus `platform_process_run` makes the block first, before it reads a thread-local object. Refer to [Build](build.md#static-libraries).

1. It finds the auxiliary vector after the environment on the first stack. The vector gives the address, the size, and the number of the program headers.
2. If a program header is the interpreter, the dynamic loader made the block, and the function does nothing.
3. Else it finds the segment of the thread-local objects. A program with no such segment needs no block.
4. It gets the memory of the block with the memory map call. The memory has zero bytes. It copies the initial values from the segment.
5. It sets the thread pointer of the processor.

| Processor | Place of the block | Thread pointer |
| --- | --- | --- |
| x64 | Below the thread pointer. The thread pointer points to a word that holds its own address. | `arch_prctl` (158) with `ARCH_SET_FS` |
| 32-bit x86 | The same as x64 | `set_thread_area` (243), and then the selector in `gs` |
| ARM64 | After a control block of 16 bytes above the thread pointer | The register `tpidr_el0` |
| 32-bit ARM | After a control block of 8 bytes above the thread pointer | The private call `set_tls` (0x0F0005) |
| RISC-V | At the thread pointer | The register `tp` |

The thread pointer has the alignment of the segment, and the alignment of a pointer at least. On x64 and 32-bit x86, the block starts below the thread pointer. The distance is the size of the segment as a multiple of the alignment of the segment. The linker calculates the offsets of the objects with the same number. The function reads no thread-local object, thus it does not set the error code. If it cannot make the block, the process stops with the exit status 127.

The library uses the initial-exec model of thread-local storage. The build gives the option `-ftls-model=initial-exec` to the C compiler. The code reads a thread-local object at an offset from the thread pointer. The dynamic loader writes that offset into the library when it loads the library. Thus the code makes no call to the dynamic loader.

The static libraries use the same model. In a program with no dynamic loader, the linker writes the offsets.

For some 32-bit ARM processors, the C compiler calls the function `__aeabi_read_tp` to read the thread pointer. The C runtime library usually supplies that function. `platform_linux_arm32.S` defines it as a hidden symbol for the code of the library. `start_linux_arm32.S` defines a second hidden copy for the code of the executable, because a hidden symbol of the shared library is not visible to it. That copy is a weak symbol: in a program that links the static libraries, the copy of the library replaces it. The function continues in a function that the kernel supplies at a constant address.

### Memory, directories, and the process on Linux

Each function calls the kernel through `linux_system_call`.

`platform_allocate_memory` uses the memory map call. It gets private memory that has no file. The kernel rounds the size up to a page. Thus the function refuses a size that is less than 64 KiB below `USIZE_MAX`. It gives `ERROR_CODE_MEMORY_UNAVAILABLE` for that size, and it does not call the kernel.

`platform_reserve_memory` uses the same call with no access rights. `platform_memory_commit` uses the protect call. It gives read and write access to the first bytes of the block. The kernel counts a private page as memory only when the process can write the page. Thus the commit can fail with `ENOMEM`, and the reservation does not use memory.

The kernel also gives `ENOMEM` for addresses that are not in a block. Thus `platform_memory_commit` gives `ERROR_CODE_MEMORY_UNAVAILABLE` for the two causes.

The kernel has no call that gives the kind of a path without a `stat` struct. The layout of that struct is different for each processor. Thus `platform_get_path_kind` uses two calls:

1. `faccessat` with no access rights. `ENOENT` or `ENOTDIR` shows that nothing has the path.
2. `openat` with the directory flag. Success shows a directory. `ENOTDIR` shows a file.

The kernel examines the directory flag before the access rights. Thus a directory that the process cannot read gives `EACCES`, and the function gives `PLATFORM_PATH_KIND_DIRECTORY`.

`platform_make_directory` uses `mkdirat` with the access rights `0777`. The kernel removes the rights that the mask of the process does not permit.

`platform_open_directory` opens the path with the directory flag. The kernel gives `ENOTDIR` for a file and for a path below a file. The function then gets the kind of the path to select `ERROR_CODE_PATH_NOT_DIRECTORY` or `ERROR_CODE_FILE_NOT_FOUND`.

`platform_directory_read` reads the entries with `getdents64` into a block of 2048 bytes in the state. Each entry has the same layout on each processor:

| Offset | Size | Contents |
| --- | --- | --- |
| 0 | 8 | The inode number |
| 8 | 8 | The offset of the next entry |
| 16 | 2 | The size of the entry |
| 18 | 1 | The type of the entry |
| 19 | The remaining bytes | The name, with a zero byte after it |

The type is a directory, a link, or a different thing. A file system can give the type 0: it does not know the type. `platform_directory_read_kind` then uses two more calls in the open directory:

1. `readlinkat`. Success shows a link. `EINVAL` shows a different thing.
2. `openat` with the directory flag, as `platform_get_path_kind` does.

`platform_get_process_path` reads the link `/proc/self/exe` with `readlinkat`. The kernel cuts a path that does not fit into the block. Thus a full block shows a path that is too long.

`platform_process_has_debugger` reads the file `/proc/self/status`. The line `TracerPid` has the number of the process that traces this one, or 0. A debugger uses `ptrace` for its control. Thus each other program that uses it also counts, such as `strace`. A system with no `/proc` gives `FALSE`.

### Other programs on Linux

`platform_child_start` writes the work block before it starts the child. The block holds one pointer for the path, one for each argument, and a null pointer. The texts follow, each with a zero byte. The child gets the environment that `platform_get_environment` reads.

The function starts the child in these steps:

1. `pipe2` makes a pipe that closes when a program starts.
2. `clone` with the signal `SIGCHLD` makes the child. The child is a copy of the process.
3. The child sets its standard streams with `dup3`. With a directory in the options, it calls `chdir`. Then it calls `execve`. If a call fails, the child writes the error to the pipe, and stops with the exit status 127.
4. The parent reads the pipe. No bytes show that the program started. An error shows that the program did not start: the parent waits for the child and gives the error.

The child changes its directory before `execve` reads the path of the program. Thus the process makes a relative path of the program complete before the clone, but only with a directory in the options.

A process can have a closed standard stream, for example when it is a service. The kernel then gives the number of that stream to the next file that the process opens. Two rules follow from this:

- The pipe of step 1 never has the number of a standard stream. The function opens more pipes until the numbers are higher, and it closes the pipes that it does not need.
- A file of the options can have the number of its own stream. Each file of the library closes when a program starts. Thus the child makes a copy of the file with a different number, and then a copy with the number of the stream. The last copy stays open.

`platform_child_wait` uses `waitid`, because 32-bit RISC-V has no `wait4`. The signal information gives the cause and the status. The union of that information starts after three 32-bit numbers, at the next 8 bytes on a 64-bit processor.

## Limits

- The platform layer has no function for time or for threads.
- It cannot make a directory or change the name of a file.
- `platform_child_wait` cannot stop after a time. It waits until the child stops.
- On Linux, the dynamic loader or `platform_process_run` makes the thread-local block of the first thread only. A function that starts a thread without the C runtime library must make the block for that thread.
- On a Windows computer, only x64 runs the code that makes the thread-local block of a static program. The other processors compile it.
- On Linux, a program can load a library later, for example with `dlopen`. The dynamic loader has only a small block for the thread-local objects of such libraries. shmo needs 4 bytes of it. If other libraries use the complete block, the load fails.
- On Windows, the system can refuse a path of more than 259 characters.
- On a Windows computer, the presets build and test the Linux code for x64 only. The builds for the other processors compile, but no test examines their system call numbers at run time. Refer to [Build](build.md).
- WSL 1 is not a Linux kernel. A function that passes the tests in WSL 1 can fail on a Linux kernel.

## Tests

### Tests of the arguments

These tests start a program and examine the arguments that its function `main` receives. Thus they examine the full path from the operating system to `main`.

The program `shmo_argument_test` reads the expected arguments from its own command line. Before the argument `--`, each argument is one expected value. An expected value is the letter `x`, and then two hexadecimal digits for each byte. The arguments after `--` must be equal to the expected values.

```
shmo_argument_test x74776f20776f726473 x61 -- "two words" a
```

| Test | Arguments that the test gives |
| --- | --- |
| `arguments_none_pass` | No arguments |
| `arguments_plain_pass` | Arguments without special characters |
| `arguments_white_space_pass` | Arguments that contain spaces and a tab |
| `arguments_quotation_marks_pass` | Arguments that contain quotation marks |
| `arguments_backslashes_pass` | Arguments that contain backslashes, also at the end and before a quotation mark |
| `arguments_empty_pass` | Empty arguments |
| `arguments_characters_pass` | Arguments that contain characters of 2, 3, and 4 bytes in UTF-8 |
| `arguments_different_bytes_fail`, `arguments_different_count_fail` | Arguments that are not the expected values. The test passes if the program finds the difference. |

The script `tests/argument_count.cmake` starts a program with a number of arguments. It compares the exit status, and it can examine the standard error stream. The build reads the limit from `include/shmo/platform.h`.

| Test | Number of arguments | Exit status | Standard error stream |
| --- | --- | --- | --- |
| `arguments_at_limit_pass` | The limit | 0 | Not examined |
| `arguments_over_limit_stop` | The limit plus 1 | 2 | Empty |

With the argument `--count` and a number, `shmo_argument_test` makes sure that it has that number of arguments. Above the limit, `main` gets a list that has `NULL` data. The program then gives the exit status 2 only if the error code is `ERROR_CODE_ARGUMENTS_TOO_MANY`, and it writes no message. A different error code gives the exit status 6. The program gives the exit status 2 in no other case. Thus the test examines that `main` runs, that its list has no data, and that the error code tells the cause.

The functions that divide a command line have their own tests. Refer to [Command line](command-line.md).

### Tests of the platform functions

The script `tests/platform_run.cmake` starts the test program `shmo_platform_test`. For each mode, the script removes the working directory of that mode in the build tree, and makes it again. Then it starts the program in that directory. Each path in the tests is relative. Thus the same tests run on Windows and, through WSL, on Linux. Refer to [Build](build.md).

| Test | Mode | What it examines |
| --- | --- | --- |
| `platform_functions_pass` | No argument | The functions, with the test functions in `platform_test.c` |
| `platform_streams_match` | `--streams` | The bytes of the standard output and error streams |
| `platform_input_matches` | `--input` | The bytes that the program reads from the standard input stream |
| `platform_pipe_matches` | `--pipe` | The bytes that the program reads from a pipe into an arena |
| `platform_pipe_full_stops` | `--pipe-full` | The failure of a read of a pipe into an arena that is too small |
| `platform_names_match` | `--names` | Paths with characters of 2, 3, and 4 bytes in UTF-8 |
| `platform_environment_matches` | `--environment` | The bytes of an environment variable that is not ASCII |
| `platform_wait_ends` | `--wait` | The time of `io_wait_ready` for a pipe that gets no bytes |

In the test `platform_functions_pass`, the exit status of the program is the position of the first test function that fails. The first function has the position 1.

Before the test `platform_functions_pass`, the script makes the directory `fixture`. It contains five files and one directory. The names include mixed case and characters that are not ASCII. The program does these tests of the platform layer:

| Subject | Test |
| --- | --- |
| Memory | Blocks of 1 byte to 64 MiB: zero bytes, a write and a read of each page, the alignment, the release |
| Memory | 1000 cycles of allocate and release, and of reserve, commit, and release. Each failure. |
| Memory | A reserved block of 16 GiB, or of 256 MiB on a 32-bit system: the alignment, zero bytes after each commit, the values after a commit of usable bytes, the release. A block that is not a multiple of a page. |
| Memory | An arena from a reserved block of 256 MiB and `platform_memory_commit`: 64 parts, their alignment, and their zero bytes. The arena makes 64 MiB or less usable. |
| Paths | The kind of a file, a directory, a path that does not exist, and a path below a file |
| New directories | A new directory, one in the new directory, and a path with a separator at its end. Each failure in the table of `platform_make_directory`, except the access. |
| Links | A path through a link to `fixture`, with a separator after the name of a file. On a file system with no links, the test has no effect. |
| Directories | All names of `fixture`, each one time. The size functions and the end. |
| Directories | A destination that is too small for a name, and each failure of an open |
| Directories | The state and each name in an arena. The names are the same as the names of the functions that have a destination. An arena that is one byte too small keeps the entry. |
| The process | The path of the executable ends with the name of the test program, contains no `\`, and has the kind `FILE`. |
| The process | The path of the working directory is complete, contains no `\`, does not end with a `/`, and has the directory `fixture`. |
| The process | The variable `PATH` has a value. A variable that does not exist is a failure. Each failure of a name. |
| The process | The two paths and the variable `PATH` in an arena, with `test_arena_check` of `arena_check.h` |

The program also examines the files and the streams. The tests `platform_streams_match`, `platform_input_matches`, `platform_pipe_matches`, `platform_pipe_full_stops`, and `platform_wait_ends` examine only the io module. Refer to [File input and output](file-io.md#tests).

In the test `platform_names_match`, CMake writes a file with a name that is not ASCII. The program reads the file, and it finds its name in the working directory. Then the program writes a second file, and CMake reads it. Thus a different program examines each conversion of a path.

In the test `platform_environment_matches`, the script sets the variable `SHMO_PLATFORM_VALUE`. Its value is not ASCII, and it contains `=`. WSL gives a Windows variable to a Linux program only if the variable `WSLENV` names it. Thus the script also adds the name to `WSLENV`.

### Test of a program with the C runtime library

The test `c_runtime_program_passes` starts the program `shmo_c_runtime_test`. That program uses the C runtime library and its start code. It does not link `shmo_start` or `shmo_runtime`. Its source file includes `<string.h>` together with the headers of the library. The program does these tests:

- It uses functions of the library and of the C runtime library together.
- It gets the value of the variable `PATH`, and it gets a variable that does not exist. On Linux, the values come from `environ` of the C runtime library.
- It writes a line with `io_print`.

The test gives the program the arguments `a b` and the letter U+00E9. The program gets them through `platform_make_process_arguments`. On Windows, the letter examines the conversion of the command line to UTF-8.

A build for a different system has no C runtime library for that system. Thus a Linux build on a Windows computer does not have this test.

### Test of the debugger

The test `debugger_found` starts the program `shmo_debugger_test`, which uses the C runtime library. The program starts itself with no debugger, and `platform_process_has_debugger` gives `FALSE` there. Then it starts itself again and traces the second process. The function gives `TRUE` there. On Windows, `CreateProcessW` with `DEBUG_ONLY_THIS_PROCESS` makes the program a debugger. On Linux, the second process calls `ptrace`. The function must not change the error code.

A Linux build on a Windows computer does not have this test, because it has no C runtime library for Linux.

### Tests of other programs

The program `shmo_child_test` starts itself as a child. The first argument of a child selects its work.

| Test | What it examines |
| --- | --- |
| `child_functions_pass` | The functions of other programs, with the test functions in `child_test.c` |
| `child_streams_inherited` | A child writes a line to its standard output stream. The test finds the line in the output of the parent. |

The test `child_functions_pass` does these tests:

| Subject | Test |
| --- | --- |
| The path of a program | The path of the test program, a path that does not exist, and each failure of a destination |
| The search in `PATH` | `cmd` on Windows and `sh` on Linux. A name that no directory has. |
| Arguments | A child gets ten arguments with spaces, quotation marks, backslashes, an empty argument, a tab, and characters that are not ASCII. |
| Exit status | A child gives the exit status 42. |
| Failures | Each failure of a destination. An argument with a zero byte. A path that does not exist, and a directory. A wait with no child. |
| Results in an arena | The path of the test program and the search in `PATH`. Two children from one arena that has exactly the bytes for one start. An arena that is one byte too small. |
| Overlap | The path, the list, and an argument in the bytes that the start writes, and after these bytes |
| Variables | A child examines one variable: a new one, an empty value, a value with a `=`, a name that is not ASCII, a name two times, and a new value for `PATH`. The other variables stay. Each text that is not correct. |
| Directory | A child compares its working directory: a relative path, a complete path, a path with `..`, and letters that are not ASCII, each with and without a variable. A program that starts with its name only, in the directory above. A directory that does not exist, a file, and each text that is not a correct path. |
| Streams | The two output streams of a child in one pipe, in two pipes, and in the other sequence. 200 KB from a child through a pipe. A child that answers each text of its input pipe while it runs. A handle that is not an open file. The starts of a process that closed its standard streams, one after the other: a pipe as the input, a pipe as the output, and a path that no file has. |
| Interruptions | A program interrupts its own terminal: it stops, or it goes on after `platform_process_ignore_interrupts`. A child of a program that ignores the interruption stops. On Windows, the program has a console of its own with no window. |
| A new path for a program that runs | Only on Windows: the old path is then free for a different program. That program cannot replace the first one. |
| Arguments with the C runtime library | Each failure of `platform_make_process_arguments`. On Linux, a list of texts. On Windows, the arguments of `main`. |

## How to add a processor for Linux

1. Add a file `src/platform_linux_<processor>.S` that defines `linux_system_call` for the processor. Make the symbol hidden.
2. Add a file `src/start_linux_<processor>.S` that defines `platform_process_start`. Refer to [Entry point on Linux](#entry-point-on-linux).
3. The C compiler can call a function to read the thread pointer. If it does this for the processor, define that function in the file of step 1.
4. In `CMakeLists.txt`, add the file of step 1 to `SHMO_PLATFORM_SOURCES`, and the file of step 2 to `SHMO_START_SOURCES`.
5. In `platform_linux.c`, add the system call numbers of the processor. Compare the flags of `openat` with the kernel sources of the processor.
6. Build the library for the processor, and run the tests.

## How to add an operating system

1. Make sure that `compiler.h` has a fact macro for the operating system.
2. Add a file `src/platform_<system>.c`. Define each function of `platform.h` in it. Also define each function of `file_io.h` that `file_io.c` does not define. Refer to [File input and output](file-io.md).
3. Add the start code to the start library. It defines `platform_process_start`, and it calls `platform_process_run` with `main` and the data that the system gives for the arguments.
4. Make sure that the loader of the system prepares the thread-local objects of each image. The loader can need data that the C runtime library usually supplies. Then add a file that defines that data. `image_windows_thread.c` is an example.
5. In `platform_process_run`, collect the arguments into a static object. Above the limit, set `ERROR_CODE_ARGUMENTS_TOO_MANY` and give a list that has `NULL` data. Refer to [Arguments](#arguments).
6. Call the function of the program with the arguments, and give its result to `platform_process_exit`.
7. In `CMakeLists.txt`, add the operating system to the selection of the platform sources and of the start sources. In `cmake/shmo.cmake`, add the languages, the compile options, and the link options for the operating system.
8. Build the library on the operating system, and run the tests.
