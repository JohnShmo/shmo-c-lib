# Command line

Windows gives a process its arguments as one text in UTF-16. The process must divide that text. The C runtime library usually does this work. The library does not need the C runtime library, thus the command line functions do it.

`include/shmo/command_line.h` declares the functions. Each function name starts with `command_line_`. The functions obey the [Interface rules](interface-rules.md).

The functions call no function of an operating system. Thus the build compiles them for each system, and the tests run on each system. In the library, only the platform layer for Windows uses them. Refer to [Platform layer](platform-layer.md). A program can also use them.

## Files

| File | Contents |
| --- | --- |
| `include/shmo/command_line.h` | The declarations of the functions |
| `src/command_line.c` | The functions |
| `tests/command_line_test.c` | The test program |

## Functions

| Function | Operation |
| --- | --- |
| `command_line_split` | Divides a command line into its arguments, and writes them into a destination |
| `command_line_split_size` | Gives the size of the destination that `command_line_split` needs |
| `command_line_split_in_arena` | Divides a command line into its arguments, and takes the memory from an arena |
| `command_line_split_count` | Gives the number of arguments in a command line |
| `command_line_join` | Makes a command line from the name of a program and its arguments |
| `command_line_join_size` | Gives the size of the destination that `command_line_join` needs |
| `command_line_join_in_arena` | Makes a command line as `command_line_join` does, and takes the memory from an arena |

Each function gets the command line as a pointer to 16-bit units and a number of units. The number does not include a terminator. A zero unit in the text is a usual character.

`command_line_split` gives a `string_list`. Refer to [String utilities](string-utilities.md). The first string is the name of the program. Thus the list always has one or more strings.

The functions examine the command line with the same code. Thus the size function gives exactly the size that `command_line_split` writes.

This example divides a command line in a block on the stack.

```c
string block[64];
string_list arguments = command_line_split(SPAN_FROM_ARRAY(block), text, size);

if (arguments.data == NULL) {
    return error_code_get();
}
```

### Destination

The destination holds two parts. The first part is one `string` for each argument. The second part is the bytes of the arguments in UTF-8, one argument after the other. The strings refer to these bytes.

A zero byte follows the bytes of each argument. Thus each argument is also a C string. The size of a `string` does not include the zero byte. The size function includes it.

The destination must start at an address that a `string` permits. An array of `string` objects always does.

The result of `command_line_split_in_arena` has the same two parts, in memory from the arena. Refer to [Interface rules](interface-rules.md#the-suffix-_in_arena) for its failures.

### Failures

On failure, the data of the list is `NULL`, and the function does not write to the destination. The size function and the count function give `COMMAND_LINE_SIZE_INVALID` on failure.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The data of the destination is `NULL`, or the text is `NULL` and has units. |
| `ERROR_CODE_SIZE_OVERFLOW` | The command line is too large. The size of its result can be too large for a `usize`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_MISALIGNED` | The destination does not start at an address that a `string` permits. |
| `ERROR_CODE_SPAN_OVERLAP` | The command line has bytes where the function writes. |

## Rules

The rules are the rules of the Microsoft C runtime library. Programs that start a process on Windows write the command line for these rules.

White space is a space or a tab. No other character divides arguments.

### Name of the program

The first argument is the name of the program. It has its own rules:

- The name ends at the first white space that is not in a quoted part.
- A quotation mark starts or ends a quoted part. It is not a character of the name.
- A backslash is a usual character.

A command line that is empty, or that starts with white space, gives an empty name.

### Other arguments

White space between two arguments divides them. These rules apply in each argument:

- A quotation mark starts or ends a quoted part. It is not a character of the argument.
- White space in a quoted part is a character of the argument.
- In a quoted part, two adjacent quotation marks give one quotation mark, and the quoted part continues.
- A backslash that is not before a quotation mark is a usual character.
- Before a quotation mark, each two backslashes give one backslash.
- If one backslash then stays, the quotation mark is a character of the argument.
- A quoted part that has no end continues to the end of the command line.

Two adjacent quotation marks that are not in a quoted part give an empty argument.

| Command line | Arguments after the name |
| --- | --- |
| `tool "abc" d e` | `abc`, `d`, `e` |
| `tool a\\b d"e f"g h` | `a\\b`, `de fg`, `h` |
| `tool a\\\"b c d` | `a\"b`, `c`, `d` |
| `tool a\\\\"b c" d e` | `a\\b c`, `d`, `e` |
| `tool a"b"" c d` | `ab" c d` |
| `tool a "" b` | `a`, an empty argument, `b` |

### Characters

The rules apply to the text in UTF-16. Each argument changes into UTF-8 after that. A surrogate that has no partner in the argument gives the replacement character U+FFFD.

Two surrogates make one character if they are adjacent in the argument. They are not always adjacent in the command line. For example, a quotation mark can be between them.

## Join

`command_line_join` does the work of `command_line_split` in the opposite direction. It gets the name of a program and its arguments in UTF-8. It writes a command line in UTF-16, and one zero unit after it. `command_line_split` gives the name and the same arguments from that command line. The platform layer uses the join to start a child on Windows. Refer to [Platform layer](platform-layer.md#other-programs).

These rules apply:

- One space divides two arguments.
- The name gets quotation marks only if it is empty or contains white space. The name cannot contain a quotation mark.
- An argument gets quotation marks only if it is empty, or if it contains white space or a quotation mark.
- In a quoted argument, a quotation mark gets a backslash before it. The backslashes before a quotation mark double.
- In a quoted argument, the backslashes at the end double, because the closing quotation mark follows them.
- A backslash that is not before a quotation mark does not change.

| Arguments after the name `tool` | Command line |
| --- | --- |
| `abc`, `d` | `tool abc d` |
| `a b`, an empty argument | `tool "a b" ""` |
| `a"b` | `tool "a\"b"` |
| `a\\b` | `tool a\\b` |
| `a\ b\` | `tool "a\ b\\"` |

The destination must start at an address that a `u16` permits. The size includes the zero unit.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The data of the destination is `NULL`. The list has `NULL` data and strings. A text has `NULL` data and bytes, is not correct UTF-8, or contains a zero byte. The name contains a quotation mark. |
| `ERROR_CODE_SIZE_OVERFLOW` | The arguments are too large. The size of the result can be too large for a `usize`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_MISALIGNED` | The destination does not start at an address that a `u16` permits. |
| `ERROR_CODE_SPAN_OVERLAP` | The destination overlaps the name, the list, or an argument. |

Correct UTF-8 has no overlong form, no surrogate, and no value above U+10FFFF.

## Limits

- The functions give no error for a command line that has incorrect quotation marks. Each text has a result.
- An argument does not keep a surrogate that has no partner. Thus a file name that contains one cannot go through the command line.
- The C runtime library uses the file name of the program if the command line is empty. These functions give an empty name.
- The functions do not replace wildcard characters with file names.

## Tests

The program `shmo_command_line_test` examines the functions. The CMake test `command_line_functions_pass` runs it.

The tests have three groups:

- Tests of known command lines for each rule, and tests of the limits of each size of a character in UTF-8.
- Tests of each failure. They make sure that the function sets the error code and does not write to the destination.
- Fuzzer tests. They make many command lines from a sequence of random numbers. The sequence is the same in each run.

Each test examines the three functions together. It gives `command_line_split` a destination that has exactly the size from the size function. It also makes sure that a destination with one byte less fails. Then it makes sure that a zero byte follows the bytes of each argument. It also compares the result of `command_line_split_in_arena` with the same arguments. The tests of the join do the same with `command_line_join_in_arena`.

### Fuzzer tests

The first fuzzer test makes command lines from random units. Quotation marks, backslashes, and white space occur frequently. The test compares each result with the result of a reference function in the test file. The reference function reads the text in a different way, and it writes UTF-16.

The second fuzzer test makes random arguments. It writes them into a command line with the quotation rules that programs usually apply. Then it makes sure that the functions give the same arguments again.

The third fuzzer test makes a random name and random arguments in UTF-8. It joins them with `command_line_join`. Then it makes sure that `command_line_split` gives the same name and arguments.

The tests of the join also examine known command lines, characters of 2 and 4 bytes, and each failure. Incorrect UTF-8 includes an overlong form, a surrogate, a value above U+10FFFF, and a byte sequence that has no end.

The exit status of the program is zero if all tests pass. If a test fails, the exit status is the position of that test in the table `TESTS`.

Tests of the full path from the operating system to `main` are in a different program, `shmo_argument_test`. Refer to [Platform layer](platform-layer.md).
