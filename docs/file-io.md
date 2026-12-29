# File input and output

The io module gives input and output through files. Each input and each output goes through an open file. A standard stream of the process is also an open file. Thus the same functions read and write a disk file, a pipe, a console, and a terminal.

`include/shmo/file_io.h` declares the functions. Each function name starts with `io_`. The functions obey the [Interface rules](interface-rules.md).

`src/file_io.c` defines the functions that are the same on each system. The platform layer of each system defines the other functions. Refer to [Platform layer](platform-layer.md).

## Files

| File | Contents |
| --- | --- |
| `include/shmo/file_io.h` | The interface |
| `src/file_io.c` | `io_read_full`, `io_read_full_in_arena`, `io_print`, and `io_scan` |
| `src/platform_windows.c` | The other functions for Windows |
| `src/platform_linux.c` | The other functions for Linux |
| `tests/platform_test.c` | The test program for files and streams. It also examines the platform layer. |
| `tests/platform_run.cmake` | The script that starts the test program in an empty working directory |

The functions are in the shared library `shmo`. Refer to [Build](build.md).

## Interface

| Function | Operation |
| --- | --- |
| `io_open` | Opens a file for a read or for a write |
| `io_close` | Closes a file |
| `io_read_size` | Gives the number of bytes from the position of a file to its end |
| `io_read` | Reads bytes from a file into a destination with one read of the system |
| `io_is_ready` | Tells if a read of a file ends with no wait |
| `io_wait_ready` | Waits until a read of a file ends with no wait, for a limited time |
| `io_read_full` | Reads bytes from a file until the destination is full or the file ends |
| `io_read_full_in_arena` | Reads the bytes from the position of a file to its end into memory from an arena |
| `io_write` | Writes all bytes of a `string` to a file |
| `io_remove` | Removes a file |
| `io_rename` | Gives a file a new path |
| `io_open_pipe` | Opens the two ends of a pipe |
| `io_get_stream` | Gives a standard stream as an open file |
| `io_print` | Writes all bytes of a `string` to the standard output stream |
| `io_scan` | Reads bytes from the standard input stream into a destination |

Each function that fails sets the error code of the thread. Each function examines its arguments before it calls the system. A size function that fails gives `PLATFORM_SIZE_INVALID` of `platform.h`.

A path follows the rules of the platform layer. Refer to [Paths](platform-layer.md#paths).

## Open files

`io_file` is an open file. Its member `handle` holds the value of the system. A `NULL` handle shows that the file is not open. Thus a function that gives an `io_file` shows a failure with a `NULL` handle.

| Mode | Operation of `io_open` |
| --- | --- |
| `IO_FILE_MODE_READ` | Opens a file that exists for a read |
| `IO_FILE_MODE_WRITE` | Makes the file, or removes all bytes of a file that exists. Then it opens the file for a write. |

The directory of the file must exist for each mode. A path that names a directory gives `ERROR_CODE_FILE_IS_DIRECTORY` in each mode.

| Failure of `io_open` | Error code |
| --- | --- |
| The path is not correct. | The error codes of a path |
| The mode is not an `io_file_mode`. | `ERROR_CODE_ARGUMENT_INVALID` |
| Nothing has the path, and the mode is `IO_FILE_MODE_READ`. Or the directory of the file does not exist. | `ERROR_CODE_FILE_NOT_FOUND` |
| The system does not permit the access. | `ERROR_CODE_FILE_ACCESS_DENIED` |
| The path names a directory. | `ERROR_CODE_FILE_IS_DIRECTORY` |

`io_close` closes a file that `io_open` opened. A `NULL` handle gives `ERROR_CODE_ARGUMENT_INVALID`. Do not close a standard stream.

`io_remove` removes a file. It gives the same error codes as `io_open`, except the code for the mode.

`io_rename` gives a file a new path. It gives the same error codes as `io_remove`, for each of the two paths. These rules apply:

- The function replaces a file that has the new path.
- The directory of the new path must exist. A new path on a different file system or drive gives `ERROR_CODE_SYSTEM_FAILED`.
- A new path that is the same as the old one changes nothing.
- The function refuses a directory for each of the two paths.
- After a failure, the file has its old path.
- On Windows, a program that runs can get a new path. A linker can then write a new program to the old path. But the function cannot replace a program that runs: it gives `ERROR_CODE_FILE_ACCESS_DENIED`.

## Read

`io_read` reads bytes from the position of a file with one read of the system. Then it moves the position after the bytes.

- If the file has bytes before its end, the result has one byte or more. It does not have more bytes than the destination.
- A disk file gives the bytes up to the size of the destination or to the end of the file.
- A console, a terminal, and a pipe give the bytes that they have at the time of the read. From a console or a terminal, this is usually one line of text with its line end.
- Thus a result that is smaller than the destination does not show the end of the file.
- An empty result shows the end of the file. It has the data of the destination. This result is not a failure.
- A destination that has data and no bytes also gives an empty result. The function then does not call the system. Thus give a destination of one byte or more.

The system transfers a maximum number of bytes for each read. A destination that is larger than that number gets a smaller result. Refer to [Windows](#windows) and [Linux](#linux).

`io_read_full` calls `io_read` until the destination is full or `io_read` gives an empty result. Thus a result that is smaller than the destination shows the end of the file. This result is not a failure.

`io_read_size` gives the number of bytes from the position of the file to its end. It is the size function of `io_read_full`. A different process can make the file larger after the size function. Thus read until a read gives an empty result.

A pipe, a console, and a terminal have no size. Thus `io_read_size` gives `ERROR_CODE_FILE_SIZE_UNKNOWN` for them. A standard stream that the shell connects to a file has the size of that file.

This example reads a full file.

```c
io_file file = io_open(path, IO_FILE_MODE_READ);
usize size;
string bytes;

if (file.handle == NULL) {
    return error_code_get();
}
size = io_read_size(file);
/* Get a destination of `size` bytes or more, then read. */
bytes = io_read_full(destination, file);
io_close(file);
```

### Read with no wait

`io_is_ready` tells if a read of a file ends with no wait. It reads nothing, and it does not wait. Thus a program can do a part of other work until a different program writes to a pipe:

```c
while (!io_is_ready(input) && work_do_part(work)) {
}
/* The input is ready, or no more work is there. */
bytes = io_read(destination, input);
```

| File | The file is ready |
| --- | --- |
| Disk file | Always |
| Pipe | When it has bytes, and when no process has its writer any more |
| Terminal on Linux | When it has a complete line, and at the end of the input |
| Console on Windows | When it has an event that no program read, such as a key. The read waits if the line is not complete. |
| Socket on Windows | Always |

A file whose next read fails is also ready: the read then gives the error code. Only a `NULL` handle and a file that is not open any more are failures of `io_is_ready`. They give `ERROR_CODE_ARGUMENT_INVALID`. A file that is not ready does not change the error code.

`io_wait_ready` waits until the file is ready, for a limited time in milliseconds. It gives the result of `io_is_ready` at the end of the wait. With a time of 0, it is the same as `io_is_ready`. A program that gets bytes from two files looks at them in turns, and it uses almost no processor time:

```c
while (!io_wait_ready(input, 10)) {
    if (io_is_ready(output_of_child)) {
        child_read_part(output_of_child);
    }
}
```

The system can make the wait some milliseconds longer than the time.

### Read into an arena

`io_read_full_in_arena` reads the bytes to the end of the file, and takes the memory from an arena. The size of the file is only an aid for the function: it reads until a read gives an empty result. Thus it also reads a pipe, and a file whose size changes during the call.

```c
io_file file = io_open(path, IO_FILE_MODE_READ);
string bytes;

if (file.handle == NULL) {
    return error_code_get();
}
bytes = io_read_full_in_arena(memory, file);
io_close(file);
```

An arena that has too few free bytes gives `ERROR_CODE_ARENA_FULL`. If the size of the file shows this, the function does not read. If not, the function finds it after a part of the read. On failure, the arena gets its bytes back, but the position of the file can be different.

A console and a terminal have no end until the user gives one. Thus do not use the function for them if the program must answer each line.

| Failure of a read | Error code |
| --- | --- |
| The handle is `NULL`, or the destination has `NULL` data. | `ERROR_CODE_ARGUMENT_INVALID` |
| The file is not open for a read, or it is not open any more. | `ERROR_CODE_ARGUMENT_INVALID` |
| An error of the system | `ERROR_CODE_SYSTEM_FAILED` |

| Failure of `io_read_size` | Error code |
| --- | --- |
| The handle is `NULL`. | `ERROR_CODE_ARGUMENT_INVALID` |
| The file has no size, or the system does not know the size. | `ERROR_CODE_FILE_SIZE_UNKNOWN` |
| On a 32-bit processor, the number is 4 GiB or more. | `ERROR_CODE_SIZE_OVERFLOW` |

## Write

`io_write` writes all bytes to the position of a file, or it fails. Then it moves the position after the bytes. A `string` with no bytes gives success, and the function does not call the system. The system transfers a maximum number of bytes for each write. Thus the function calls the system again until the file has all bytes.

| Failure of `io_write` | Error code |
| --- | --- |
| The handle is `NULL`, or the bytes have `NULL` data and a size that is not zero. | `ERROR_CODE_ARGUMENT_INVALID` |
| The file is not open for a write, or it is not open any more. | `ERROR_CODE_ARGUMENT_INVALID` |
| The device has no space for the bytes. | `ERROR_CODE_STORAGE_FULL` |
| A different error of the system | `ERROR_CODE_SYSTEM_FAILED` |

A failure of the system in `io_read_full`, in `io_read_full_in_arena`, or in `io_write` can occur after a part of the bytes. The destination or the file then contains that part. This is the only condition in which a function of the io module writes to its destination and fails.

## Pipes

`io_open_pipe` gives the two ends of a pipe as open files. A read from the reader gives the bytes that a program writes to the writer. The usual use is the output of a child. Refer to [Options of a child](platform-layer.md#options-of-a-child).

These rules apply:

- The read gives its end when no process has the writer. Thus close the writer after the start of the child, and before the read. If a child of the child also has the writer, the end comes after that process stops.
- The pipe holds a limited number of bytes: 64 KiB. A write to a full pipe waits for a read. Thus read the pipe to its end, and then wait for the child.
- For the same reason, do not read two pipes of one child in sequence. The child can wait for the second pipe while the process waits for the end of the first one. Give the two streams one pipe, or give a pipe to only one of them.
- A child gets the ends of a pipe only as its streams. It inherits no different handle of them.
- Close the reader and the writer with `io_close`.

A destination that is `NULL` gives `ERROR_CODE_ARGUMENT_INVALID`, and an error of the system gives `ERROR_CODE_SYSTEM_FAILED`. Each destination that is not `NULL` then gets a `NULL` handle.

## Standard streams

`io_get_stream` gives a standard stream of the process as an `io_file`. Read the input stream with `io_read` or `io_read_full`. Write to the output streams with `io_write`. Do not close a stream.

| Stream | Value | Use |
| --- | --- | --- |
| `IO_STREAM_INPUT` | 0 | Read |
| `IO_STREAM_OUTPUT` | 1 | Write |
| `IO_STREAM_ERROR` | 2 | Write |

The value of each stream is its file descriptor on POSIX.

| Failure of `io_get_stream` | Error code |
| --- | --- |
| The stream is not an `io_stream`. | `ERROR_CODE_ARGUMENT_INVALID` |
| On Windows, the process does not have the stream. | `ERROR_CODE_STREAM_UNAVAILABLE` |

`io_print` is `io_write` on the standard output stream. `io_scan` is `io_read` on the standard input stream. The two functions get the stream with `io_get_stream` at each call. Thus they can fail with the error codes of `io_get_stream`, and of the read or the write.

From a console or a terminal, `io_scan` usually gives one line of text with its line end. From a Linux terminal, the line end is LF. From a Windows console, the line end is CR LF. The functions do not change the line end.

To end the input on Linux, the user types Ctrl+D at the start of a line. On Windows, the user types Ctrl+Z at the start of a line, and then Enter. The end of the input of a console or a terminal is not permanent. A subsequent read waits for more text.

The functions do not change the mode of a console or a terminal.

This example writes each part of the standard input stream to the standard output stream.

```c
u8 block[256];

while (TRUE) {
    string part = io_scan(SPAN_FROM_ARRAY(block));

    if (part.data == NULL) {
        return error_code_get();
    }
    if (part.size == 0) {
        break;
    }
    if (!io_print(part)) {
        return error_code_get();
    }
}
```

### Console on Windows

A Windows console reads and shows bytes in its code page. The code page is usually not UTF-8. Thus `io_read` and `io_write` examine each file with `GetConsoleMode`. If the file is a console, the functions use UTF-16. A disk file and a pipe get and give the bytes with no change.

`io_write` changes the text into UTF-16 and writes it with `WriteConsoleW`. The function changes the text in parts of a maximum of 4096 bytes. A part ends before the first byte of a character, and not in the character. A byte that is not correct UTF-8 shows as the character U+FFFD.

`io_read` reads a maximum of 4096 units of UTF-16 with `ReadConsoleW`. If the last unit is the first unit of a surrogate pair, the function reads one more unit. Thus a surrogate pair stays together. The function changes the text into UTF-8. A unit that is not a correct character shows as U+FFFD.

The bytes in UTF-8 go into a static buffer. Each read gives bytes from the buffer until the buffer is empty. Then the next read reads the console again. Thus a small destination gets a line in parts.

The character Ctrl+Z is the unit `0x1A`. That unit at the start of a line ends the input. The result is then empty. The function ignores the other characters of that text. A line starts at the first unit of the process, and after each line feed. A read of the console that gives no units also gives an empty result.

## Error codes

Most functions change the error of the system with the table of the platform layer. Refer to [Error codes](platform-layer.md#error-codes). A read, a write, and a close use these rules:

| Function | Windows | Linux |
| --- | --- | --- |
| `io_read` | `ERROR_BROKEN_PIPE` gives the end of the file. `ERROR_ACCESS_DENIED` gives `ERROR_CODE_ARGUMENT_INVALID`. Each other error gives `ERROR_CODE_SYSTEM_FAILED`. An error of a console uses the table of the platform layer. | `EINTR` starts the call again. `EBADF` gives `ERROR_CODE_ARGUMENT_INVALID`. Each other error gives `ERROR_CODE_SYSTEM_FAILED`. |
| `io_write` | `ERROR_ACCESS_DENIED` gives `ERROR_CODE_ARGUMENT_INVALID`. `ERROR_DISK_FULL` and `ERROR_HANDLE_DISK_FULL` give `ERROR_CODE_STORAGE_FULL`. Each other error gives `ERROR_CODE_SYSTEM_FAILED`. An error of a console uses the table of the platform layer. | `EINTR` starts the call again. `EBADF` gives `ERROR_CODE_ARGUMENT_INVALID`. `ENOSPC`, `EDQUOT`, and `EFBIG` give `ERROR_CODE_STORAGE_FULL`. Each other error gives `ERROR_CODE_SYSTEM_FAILED`. |
| `io_close` | The table of the platform layer | `EINTR` gives success. `EBADF` gives `ERROR_CODE_ARGUMENT_INVALID`. Each other error gives `ERROR_CODE_SYSTEM_FAILED`. |

On each system, a write call that writes no bytes to a file or a pipe gives `ERROR_CODE_SYSTEM_FAILED`.

## Windows

The code calls the functions of the system library `kernel32`.

| Operation | Functions of `kernel32` |
| --- | --- |
| Files | `CreateFileW`, `ReadFile`, `WriteFile`, `GetFileType`, `GetFileSizeEx`, `SetFilePointerEx`, `CloseHandle`, `DeleteFileW`, `MoveFileExW`, `GetFileAttributesW`, `CreatePipe`, `PeekNamedPipe` |
| Streams and consoles | `GetStdHandle`, `GetConsoleMode`, `ReadConsoleW`, `WriteConsoleW`, `GetNumberOfConsoleInputEvents` |
| Text | `MultiByteToWideChar`, `WideCharToMultiByte` |

`io_file` holds the `HANDLE` of the file.

A file that `io_open` opens for a read permits other processes to read, write, and remove it. A file that it opens for a write permits other processes to read and remove it.

`CreateFileW` and `DeleteFileW` give `ERROR_ACCESS_DENIED` for a directory. The function then examines the path with `GetFileAttributesW`. A directory gives `ERROR_CODE_FILE_IS_DIRECTORY`.

`io_read_size` gives `ERROR_CODE_FILE_SIZE_UNKNOWN` for a file that `GetFileType` does not show as a disk file. For a disk file, `GetFileSizeEx` gives the size, and `SetFilePointerEx` gives the position.

`ReadFile` and `WriteFile` get a 32-bit count. Thus `io_read` reads a maximum of 1 GiB for each call. `io_write` writes a maximum of 1 GiB for each call of the system. It calls again until it has written all bytes.

`io_is_ready` gets the number of the bytes of a pipe from `PeekNamedPipe`. This call fails at the end of the pipe. For a console, the function looks at its buffer first, and then it gets the number of the events. No function of the system tells if a line is complete.

`io_wait_ready` does the same work again and again, because the system has no wait for a pipe with no name. Between two times, it calls `Sleep` for 1 to 10 milliseconds. `GetTickCount64` gives the time.

`io_get_stream` gets the handle of the stream from `GetStdHandle`. A `NULL` handle or `INVALID_HANDLE_VALUE` gives `ERROR_CODE_STREAM_UNAVAILABLE`. For example, a process with no console can have no standard streams.

## Linux

Each function calls the kernel through `linux_system_call`. Refer to [System calls on Linux](platform-layer.md#system-calls-on-linux).

The handle of an `io_file` is the file descriptor plus 1. Thus the standard input stream, which has the descriptor 0, has a handle that is not `NULL`.

`io_open` uses `openat`. For a read, it gives the flag read. For a write, it gives the flags write, create, and truncate. A file that `io_open` makes gets the access rights `0666`, before the mask of the process.

The kernel opens a directory for a read with no error. Thus `io_open` calls `getdents64` on the opened file with a block of 64 bytes. Each file that is not a directory gives `ENOTDIR`. Each other result shows a directory, and the function closes it and fails.

`unlinkat` can give `EPERM` for a directory. The function then gets the kind of the path. A directory gives `ERROR_CODE_FILE_IS_DIRECTORY`.

`io_rename` gets the kind of the two paths before the call, because `renameat` also gives a new path to a directory. `io_open_pipe` calls `pipe2` with the flag close on exec.

`io_read_size` uses three seek calls. They get the position, get the end, and then move back to the position. On a 32-bit processor, the seek call gives the 64-bit position through a pointer. Thus the function can give the size of a file of 2 GiB or more. A pipe and a terminal give `ESPIPE`.

The kernel makes the text of some files in `/proc` during the read. For such a file, the seek to the end gives `EINVAL` or the size zero. `EINVAL` gives `ERROR_CODE_FILE_SIZE_UNKNOWN`.

`io_read` does one `read` call. A read that the kernel stops with `EINTR` starts again. The kernel transfers a maximum of `0x7FFFF000` bytes for each call. `io_write` calls `write` again until it has written all bytes.

`io_wait_ready` does one `ppoll` call, and `io_is_ready` does it with a time of zero. Each result other than `POLLNVAL` shows that the file is ready. `POLLHUP` alone shows the end of a pipe. The time has 32-bit numbers on a 32-bit processor. RISC-V is the exception: its kernel has only the call with 64-bit numbers. A call that a signal stops starts again with the rest of the time, which the kernel writes.

`io_get_stream` gives the descriptors 0, 1, and 2. It does not call the kernel.

## Limits

- The io module has no function that moves the position of a file. It cannot open a file for a read and a write together. It cannot add bytes at the end of a file that exists.
- On Linux, `io_get_stream` does not examine the stream. A stream that the process does not have gives `ERROR_CODE_ARGUMENT_INVALID` at the first read or write.
- On Linux, a write to a pipe that has no reader stops the process. The library sets no handler for the signal `SIGPIPE`.
- On Linux, `io_open` for a read waits for a writer if the path names a named pipe.
- On Windows, the system can refuse a path of more than 259 characters.
- On a 32-bit processor, `io_read_size` gives `ERROR_CODE_SIZE_OVERFLOW` for 4 GiB or more.
- On Windows, the process has one buffer for the text of a console that a read did not give. The buffer does not record the console or the thread. Thus read a console from one thread only.
- In a program that uses the C runtime library, the functions of `<stdio.h>` keep bytes in buffers of their own. The io module does not use these buffers. Thus the output of the two can come in a different sequence. Also, `io_scan` does not get the bytes that the C runtime library read before.
- No automatic test examines a console or a terminal. Refer to [Tests](#tests).

## Tests

The tests start the program `shmo_platform_test` with the script `tests/platform_run.cmake`. Refer to [Tests of the platform functions](platform-layer.md#tests-of-the-platform-functions).

The test `platform_functions_pass` does these tests of the io module:

| Subject | Test |
| --- | --- |
| Files | A write and a read of 0, 1, 4095, 4096, 4097 bytes, and of 1 MiB. The size function before and after a read. An empty result at the end. |
| Files | `io_read_full` with a destination that is smaller than the file, then with a destination that is larger than the remaining bytes, and then at the end. A destination with `NULL` data. |
| Files | `io_read_full_in_arena` with files of 0 bytes to 1 MiB, from different positions, and with an arena that has exactly the bytes. An arena that is one byte too small. On Linux, a file of `/proc` whose size is not known. |
| Files | A read in parts with a small destination, and the size function after the first part |
| Files | A second write that removes the old bytes. Writes of 0, 1, and 2 bytes to one file. A remove, and an open and a remove after the remove. |
| Files | A new path for a file, also with a name that is not ASCII, for a path that has a file already, and for the same path. Each failure, which changes nothing. |
| Pipes | Two writes, the end after the writer closes, and a `NULL` destination |
| Ready files | A pipe with no bytes, with bytes, after a read of a part, and with a closed writer. A disk file at its start and at its end. A `NULL` handle. The same files with `io_wait_ready` and with the longest time: each file that is ready ends the wait. |
| Files | A read of each file in `fixture`. The names include characters that are not ASCII. |
| Failures of files | Each error code of a path and of an open. A directory as a file, for each mode and for a remove. A mode that is not an `io_file_mode`. A path that is not UTF-8. |
| Failures of files | A read or a write in the incorrect mode. A `NULL` handle. A destination or bytes with `NULL` data. A function that fails does not change the destination. |
| Streams | The output and error streams are open files, and they are different. A write of no bytes with `io_write` and with `io_print`. A stream that is not an `io_stream`. |

The test `platform_streams_match` keeps the standard output and error streams in files. The script compares each file byte for byte with the expected bytes. The bytes include characters that are not ASCII, no CR, and 64 KiB in one write.

In the test `platform_input_matches`, the script writes the file `input.txt` with text that is not ASCII. The text has no line end. The script gives the file to the standard input stream of the program. The program reads the stream with `io_scan` and a destination of 7 bytes until the end. Then it writes the number of bytes, a colon, and the bytes with `io_print`. The script compares the output with the expected bytes.

On Windows, the program reads the file. In WSL, the script `tests/wsl_run.py` gets the option `--input`. It then puts the bytes in the shell command, and the program reads them from a pipe. Refer to [Build](build.md).

In the test `platform_pipe_matches`, the script gives a text of 200 KB to the program through a pipe. The program makes sure that the pipe has no size, and reads it with `io_read_full_in_arena`. Then it writes the bytes to the standard output stream, and the script compares them. In the test `platform_pipe_full_stops`, the arena has 100 bytes. The program makes sure that the read fails with `ERROR_CODE_ARENA_FULL` and that the arena gets its bytes back.

In the test `platform_wait_ends`, the program waits 1200 milliseconds for a pipe that gets no bytes. The script makes sure that the clock shows a different second after it. The test `child_functions_pass` waits for the answer of a child with `io_wait_ready`.

No automatic test examines a console. To examine the output to a console, run the program in a console. The code page of the console must not be UTF-8.

```
chcp 437
build\clang-debug\bin\shmo_platform_test.exe --streams
```

The console must show the characters `é中😀` and `λ`.

To examine the input from a console, run the program with the mode `--input`.

```
build\clang-debug\bin\shmo_platform_test.exe --input
```

Type lines that contain characters that are not ASCII, and lines of more than 7 bytes. Then type Ctrl+Z and Enter. The program writes the number of bytes, a colon, and the text. The number includes the CR and the LF at the end of each line.
