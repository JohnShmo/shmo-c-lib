# Interface rules

These rules apply to each library function of shmo. A library function is a function that a header in `include/shmo/` declares. A program that uses the library can also apply the rules to its own functions.

The rules have four subjects:

- The memory for a result
- The size of that memory
- The report of a failure
- The mark of a function of the interface

A function gets the memory for its result in one of two forms: a destination `span` with a size function, or an arena. Each function that has a size function also has a second function that gets an arena. The name of that function has the suffix `_in_arena`.

## Memory for a result

A function does not give memory that it allocated to its caller. The only exception is a function that is an allocator. `platform_allocate_memory` is an example. Refer to [Platform layer](platform-layer.md).

A function that needs memory for its result gets that memory from its caller. The caller gives a `span` as the destination. `memory_utilities.h` defines the type.

| Member | Contents |
| --- | --- |
| `data` | The first byte of the block |
| `size` | The number of bytes in the block |

`SPAN_FROM_ARRAY(array)` gives a `span` for an array. `memory_make_span(data, size)` gives a `span` for all other blocks.

These rules apply to the result:

- The result refers to the bytes that the function wrote into the destination.
- The result can have a type that is not `span`. A `string`, a `string_list`, and a `char *` are examples.
- If the result contains objects that are not bytes, the destination must start at an address that these objects permit.
- A result that is `NULL` shows a failure. If the result is a struct, its pointer member is `NULL`.
- A function that fails does not write to the destination. Thus the function examines all its arguments before it writes.

## Size functions

The caller must know how large the destination must be. Thus each function that has a destination has a size function.

- The name of the size function is the name of the function with the suffix `_size`.
- The size function has the same parameters, without the destination.
- The size function gives the number of bytes that the result needs. A destination that has this size is always sufficient.
- A size function that can fail gives a constant that no size can have. The header of the module defines the constant.

This example joins strings in a block on the stack.

```c
char block[256];
usize size = string_join_size(parts, count, separator);
string joined;

if (size > sizeof(block)) {
    return FALSE;
}
joined = string_join(SPAN_FROM_ARRAY(block), parts, count, separator);
```

The size of a result is not always known before the call. A file can grow after the call of its size function. Such a function must have a different way to tell the caller the necessary size. `io_read_size` gives the size for `io_read_full`. `io_read_full` gives a result that is smaller than the destination at the end of the file. Refer to [File input and output](file-io.md).

## The suffix `_in_arena`

A caller that has an arena does not need the size before the call. Thus each function that has a size function also has a function with the suffix `_in_arena`. That function takes exactly the memory for its result from an arena.

This example joins strings in an arena.

```c
string joined = string_join_in_arena(memory, parts, count, separator);

if (joined.data == NULL) {
    return FALSE;
}
```

These rules apply, together with the rules of [Memory from an arena](#memory-from-an-arena):

- The arena replaces the destination as the first parameter. The other parameters are the same, and their sequence is the same.
- The result is equal to the result of the function that has a destination. It starts at the first free address that its type permits, and it takes no other bytes after it.
- An incorrect argument gives the same error code as in the function that has a destination. An arena that is `NULL` gives `ERROR_CODE_ARGUMENT_INVALID`.
- An input must not have bytes in the free bytes of the arena. The function fails with `ERROR_CODE_SPAN_OVERLAP` for such an input. An input in a part of the same arena is correct.
- A function of the platform layer that gets one path or one name reads it before it takes memory. Such a function permits each position of that input.

The function does less work than the size function and the function that has a destination together. For example, `json_parse_in_arena` examines the text one time, and `platform_find_program_in_arena` examines the directories one time.

Two functions use their memory in a different way:

| Function | Use of the memory |
| --- | --- |
| `platform_open_directory_in_arena` | The arena holds the state of the directory. Do not reset the arena to a mark before the state until the directory is closed. |
| `platform_child_start_in_arena` | The memory is only for the work of the function. The arena gets it back before the function returns. |

## Memory from an arena

Some functions cannot know the size of their result before they do the work. A function that makes a tree of objects from a text is an example. A size function for such a function must do all of the work two times. Thus such a function gets its memory from an arena. It has no size function, and its name has no suffix.

An arena is a block of memory that gives its bytes in parts, from the start to the end. The caller owns the block. `arena.h` defines the type `arena`. Refer to [Base layer](base-layer.md).

These rules apply to a function that gets an arena:

- The first parameter is the arena. Its type is `arena*`.
- The function takes the memory for its result from the arena. It can also take memory for its work.
- The result stays correct until the caller resets the arena to a mark before the result.
- On each failure, the function sets the error code and gives a `NULL` result. It also resets the arena to the mark at the start of the call. The free bytes of the arena can then have different values.
- A function that takes memory only for its work gives this memory back before it returns. `array_sort` is an example.
- An object such as a `string_builder`, a `json_writer`, or a map keeps the pointer to the arena. Each of its functions can take more memory. The header tells what a failure does to the object.
- An arena that has too few free bytes is a failure with the code `ERROR_CODE_ARENA_FULL`. A reserved arena that cannot make more bytes usable gives the same code.

In this example, `document_format` is a function of a program. It gets an arena. The example makes a text, writes it, and then gives its memory back to the arena.

```c
usize mark = arena_get_mark(arena);
string text = document_format(arena, document);

if (text.data == NULL) {
    return error_code_get();
}
io_print(text);
arena_reset(arena, mark);
```

Use a `span` and a size function when the size function is fast. `command_line_split` is an example: `command_line_split_size` counts the bytes of the arguments with the same code that writes them. Refer to [Command line](command-line.md). Use an arena when the size function must make the full result.

## Functions of the interface

The header of a module marks each library function with `SHMO_API`. The library exports only the functions that have this mark. All other functions of the library are not visible to a program. Refer to [Base layer](base-layer.md).

A function that the header defines as `static inline` has no mark. `memory_copy` and `string_make` are examples. The code of such a function goes into each file that calls it.

The runtime library uses the mark `SHMO_RUNTIME_API` for the functions of `runtime.h`.

## Error code

Each thread has one error code. A library function that fails sets the error code before it returns.

`error_code.h` declares the two functions that give access to the error code. No other file can name the object that holds it.

| Function | Operation |
| --- | --- |
| `error_code_get` | Gives the error code of the current thread |
| `error_code_set` | Sets the error code of the current thread |

A function that succeeds does not change the error code. Thus read the error code only after a result shows a failure.

```c
string copy = string_copy(destination, text);

if (copy.data == NULL) {
    return error_code_get();
}
```

### Codes

| Code | Cause |
| --- | --- |
| `ERROR_CODE_NONE` | No function failed. |
| `ERROR_CODE_ARGUMENT_INVALID` | An argument has a value that the function does not permit. |
| `ERROR_CODE_RANGE_INVALID` | A range of positions is not in the object, or its start is after its end. |
| `ERROR_CODE_SIZE_OVERFLOW` | The size of the result is too large for a `usize`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_OVERLAP` | The destination overlaps the inputs, and the function cannot keep the inputs. Or an input is in the free bytes of the arena. |
| `ERROR_CODE_SPAN_MISALIGNED` | The destination does not start at an address that the type of the result permits. |
| `ERROR_CODE_PATH_INVALID` | The path is empty, contains a zero byte, or is not text that the system permits. |
| `ERROR_CODE_PATH_TOO_LONG` | The path has more bytes than the platform layer or the system permits. |
| `ERROR_CODE_PATH_NOT_DIRECTORY` | The path of a directory names a thing that is not a directory. |
| `ERROR_CODE_PATH_EXISTS` | The path of a new directory names a thing that exists. |
| `ERROR_CODE_FILE_NOT_FOUND` | Nothing has the path. |
| `ERROR_CODE_FILE_ACCESS_DENIED` | The system does not permit the access to the file. |
| `ERROR_CODE_FILE_IS_DIRECTORY` | The path of a file names a directory. |
| `ERROR_CODE_FILE_SIZE_UNKNOWN` | The file has no size. A pipe and a console are examples. |
| `ERROR_CODE_STORAGE_FULL` | The device has no space for the bytes. |
| `ERROR_CODE_MEMORY_UNAVAILABLE` | The system gives no memory of that size. |
| `ERROR_CODE_STREAM_UNAVAILABLE` | The process does not have that standard stream. |
| `ERROR_CODE_VARIABLE_NOT_FOUND` | The environment of the process has no variable with that name. |
| `ERROR_CODE_SYSTEM_FAILED` | The system gave an error that has no code of its own. |
| `ERROR_CODE_INPUT_TOO_LARGE` | The input has more bytes or more parts than the numbers of the result can count. |
| `ERROR_CODE_ARENA_FULL` | The arena has too few free bytes for the part, or it cannot make the bytes usable. |
| `ERROR_CODE_ARGUMENTS_TOO_MANY` | The command line has more arguments than `PLATFORM_ARGUMENT_COUNT_MAX`. `platform_process_run` sets it before it calls `main`, and `platform_make_process_arguments` sets it. |
| `ERROR_CODE_NUMBER_OUT_OF_RANGE` | The type of the result has no value that is equal to the number. A number with a fraction is an example for an integer type. |
| `ERROR_CODE_NUMBER_INVALID` | The text is not a number of the form that the function reads. |

The JSON functions and the TOML functions set `ERROR_CODE_INPUT_TOO_LARGE` for a text that has too many bytes. `platform_child_start` and its size function set it for a command line that the system does not accept. A program can set it in its own functions.

### Names of the codes

The name of a code has the form `ERROR_CODE_<SUBJECT>_<CONDITION>`. The subject is the thing that has the problem. The condition tells what the problem is.

Add a code if no code tells the cause of a failure. Do not use one code for two different causes.

`ERROR_CODE_SYSTEM_FAILED` is the only exception. The operating system has many errors that a caller cannot correct. The platform layer gives this one code for each of them. Refer to [Platform layer](platform-layer.md).

### Results that are not failures

Some results show that a function found nothing. The result `STRING_INDEX_NONE` of `string_find` is an example. The result `PLATFORM_PATH_KIND_NONE` of `platform_get_path_kind` is a different example. Such a result is not a failure, and the function does not set the error code.

Input that has an incorrect form is not always a failure also. `command_line_split` gives a result for a command line that has incorrect quotation marks, and it does not set the error code for it. Refer to [Command line](command-line.md).

### Arguments that a function cannot report

Some functions have no result that can show a failure. A function that compares two strings is an example. Such a function examines its arguments with `ASSERT`.

## Thread-local objects

The macro `THREAD_LOCAL` in `base.h` marks an object that has one copy for each thread. Put the macro after `static` or `extern`.

```c
static THREAD_LOCAL error_code error_code_current = ERROR_CODE_NONE;
```

The loader of the operating system prepares the thread-local objects of the first thread before `main` starts. Refer to [Platform layer](platform-layer.md).

With a C compiler that `compiler.h` does not know, `THREAD_LOCAL` is empty. All threads then use one copy of the object. The fact macro `COMPILER_HAS_THREAD_LOCAL` has the value 0 for such a compiler.

## How to add a library function that has a destination

1. Make the destination the first parameter. Its type is `span`.
2. Add the size function. Make the two functions calculate the size with the same code.
3. Mark the declarations of the two functions in the header with `SHMO_API`.
4. In the function, examine each argument before the function writes to the destination.
5. On each failure, set the error code and give a `NULL` result.
6. Find out which inputs can overlap the destination. Refer to [String utilities](string-utilities.md) for examples.
7. In the header, document each error code that the function can set.
8. Add tests for each failure, for the size function, and for inputs that overlap the destination.
9. Add the function with the suffix `_in_arena`. Obey the procedure that follows.

## How to add a library function that gets an arena

1. Make the arena the first parameter. Its type is `arena*`.
2. Mark the declaration in the header with `SHMO_API`.
3. At the start of the function, get the mark of the arena with `arena_get_mark`.
4. Examine each argument before the function takes memory. Compare each input with the bytes that `arena_get_free` gives.
5. On each failure, reset the arena to that mark, set the error code, and give a `NULL` result.
6. In the header, document each error code that the function can set. Include `ERROR_CODE_ARENA_FULL`.
7. Add tests for each failure. Make sure that an arena that is one byte too small fails. After the failure, the arena must have the mark of the start of the call.
8. For a function with the suffix `_in_arena`, use `test_arena_check` of `tests/arena_check.h`. Compare the result with the result of the function that has a destination.
