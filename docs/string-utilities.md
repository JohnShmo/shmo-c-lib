# String utilities

The string utilities are the functions of the library that examine and make strings. `include/shmo/string_utilities.h` declares them. Each function name starts with `string_`.

The functions obey the [Interface rules](interface-rules.md).

## Files

| File | Contents |
| --- | --- |
| `include/shmo/string_utilities.h` | The `string` type and the declarations of the functions |
| `src/string_utilities.c` | The functions |
| `tests/string_test.c` | The test program |

## The `string` type

A `string` is a sequence of bytes that a function can read but cannot change.

| Member | Type | Contents |
| --- | --- | --- |
| `data` | `const char *` | The first byte |
| `size` | `usize` | The number of bytes |

- A `string` has no terminator. A zero byte in the sequence is a byte of the string.
- A `string` does not own its bytes. It is correct only while the bytes stay in memory.
- No function changes the bytes of a `string` that it gets as an input.
- The member `data` can be `NULL` only if `size` is zero.
- To pass a `string` to a function, copy the struct. Do not use a pointer.

## Collections of strings

`string_utilities.h` defines the two collection types of strings with `COLLECTION_TYPEDEF`. Refer to [Base layer](base-layer.md).

| Type | Contents |
| --- | --- |
| `string_list` | A sequence of strings that a function can read but cannot change |
| `string_array` | A sequence of strings that a function can change |

Each type has the members `data` and `size`. The member `size` is the number of strings.

| Function | Result |
| --- | --- |
| `string_list_make(data, size)` | A `string_list` for a pointer and a number of strings |
| `string_array_make(data, size)` | A `string_array` for a pointer and a number of strings |
| `string_list_from_array(array)` | The strings of a `string_array` as a `string_list` |

A function that changes a `string_array` changes which bytes each string refers to. It does not change the bytes.

## How to make a `string`

| Macro or function | Use |
| --- | --- |
| `STRING_LITERAL(literal)` | Gives a `string` for a string literal. It is an expression. |
| `STRING_INITIALIZER(literal)` | Gives the initial value of a `string` object for a string literal |
| `string_make(data, size)` | Makes a `string` from a pointer and a size |
| `string_from_terminated(text)` | Makes a `string` from a C string. The result does not include the zero byte. |

```c
static const string OPTION_HELP = STRING_INITIALIZER("--help");

bool32 option_is_help(string option) {
    return string_match(option, OPTION_HELP) || string_match(option, STRING_LITERAL("-h"));
}
```

## Functions that use the bytes of their inputs

These functions have no destination. A `string` result refers to the bytes of an input.

| Function | Operation |
| --- | --- |
| `string_is_empty` | Tells if a string has no bytes |
| `string_match` | Tells if two strings contain the same bytes |
| `string_compare` | Compares two strings byte by byte, and gives their sequence |
| `string_starts_with` | Tells if a string starts with a different string |
| `string_ends_with` | Tells if a string ends with a different string |
| `string_find` | Gives the position of the first occurrence of a pattern, or `STRING_INDEX_NONE` |
| `string_find_last` | Gives the position of the last occurrence of a pattern, or `STRING_INDEX_NONE` |
| `string_slice` | Gives the part of a string between two positions |
| `string_trim` | Removes the white space at the start and at the end |
| `string_trim_start` | Removes the white space at the start |
| `string_trim_end` | Removes the white space at the end |
| `string_cut` | Divides a string at the first occurrence of a separator |

`string_find` and `string_find_last` do not compare the pattern at each position of the string. A pattern of more than 4 bytes gets the Two-Way search, which needs no memory. Thus the work of a search does not grow faster than the sum of the two sizes. `string_cut` and `string_replace` find their patterns with `string_find`.

Only `string_slice` can fail. It sets `ERROR_CODE_RANGE_INVALID` for a range that is not in the string. The empty part of a string that has `NULL` data has `NULL` data also. That result is not a failure, thus `NULL` data shows a failure only for a string that has data.

White space is a space, a tab, a line feed, a vertical tab, a form feed, or a carriage return.

`string_cut` gives the part before the separator and the part after it. This example reads each item of a list.

```c
string rest = STRING_LITERAL("a,b,c");

while (rest.size > 0) {
    string item;

    string_cut(rest, STRING_LITERAL(","), &item, &rest);
    item_use(item);
}
```

## Functions that write into a destination

Each of these functions writes its result at the start of the destination. The result refers to those bytes.

| Function | Size function | Result |
| --- | --- | --- |
| `string_copy` | `string_copy_size` | A copy of a string |
| `string_concatenate` | `string_concatenate_size` | Two strings, one after the other |
| `string_join` | `string_join_size` | A sequence of strings, with a separator between each two strings |
| `string_repeat` | `string_repeat_size` | A number of copies of a string, one after the other |
| `string_replace` | `string_replace_size` | A string with each occurrence of a pattern replaced |
| `string_to_upper` | `string_to_upper_size` | A string with each ASCII letter in upper case |
| `string_to_lower` | `string_to_lower_size` | A string with each ASCII letter in lower case |
| `string_to_terminated` | `string_to_terminated_size` | A C string. The result is a `char *`. |

`string_to_terminated` writes a zero byte after the last byte of the string. Its size function includes that byte.

Each function also has a function with the suffix `_in_arena`, for example `string_join_in_arena`. It gets an arena in the place of the destination. Refer to [Interface rules](interface-rules.md#the-suffix-_in_arena).

### Failures

On failure, the data of the result is `NULL`, and the function does not write to the destination. A size function gives `STRING_SIZE_INVALID` on failure.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The data of the destination is `NULL`, or a string that has bytes has `NULL` data. For `string_replace`, the pattern is empty. |
| `ERROR_CODE_SIZE_OVERFLOW` | The size of the result is too large for a `usize`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_OVERLAP` | The destination overlaps the inputs, and the function cannot keep the inputs. |

A function with the suffix `_in_arena` has no destination. The other causes are the same, and these causes also apply:

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The arena is `NULL`, or it has no block. |
| `ERROR_CODE_ARENA_FULL` | The arena has too few free bytes for the result. |
| `ERROR_CODE_SPAN_OVERLAP` | A string has bytes in the free bytes of the arena. For `string_join_in_arena`, the cause can also be the array of strings. |

## Numbers as text

These functions write an integer as decimal digits into a destination. `string_from_u64_in_arena` and `string_from_i64_in_arena` take the memory from an arena.

| Function | Size function | Result |
| --- | --- | --- |
| `string_from_u64` | `string_from_u64_size` | The text of an unsigned integer |
| `string_from_i64` | `string_from_i64_size` | The text of a signed integer |

These rules apply to the text:

- The text has a minus sign before a negative number.
- The text has no zeros before the first digit that is not zero.
- The number zero gives the text `0`.
- The text has no terminator.

The text has 1 to `STRING_NUMBER_SIZE_MAX` bytes. `STRING_NUMBER_SIZE_MAX` is 20. Thus a destination of `STRING_NUMBER_SIZE_MAX` bytes is always sufficient. The size functions do not fail.

```c
char digits[STRING_NUMBER_SIZE_MAX];
string count = string_from_u64(SPAN_FROM_ARRAY(digits), args.size);
```

On failure, the data of the result is `NULL`, and the function does not write to the destination.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The data of the destination is `NULL`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the text. |

## Lists that the function writes into a destination

| Function | Size function | Result |
| --- | --- | --- |
| `string_list_from_terminated` | `string_list_from_terminated_size` | A `string_list` for an array of C strings |

`string_list_from_terminated` writes one `string` for each C string into the destination. `string_list_from_terminated_in_arena` writes them into memory from an arena. The functions do not copy the bytes of the C strings. Thus the list is correct only while the C strings stay in memory. An element that is `NULL` gives an empty string.

On failure, the data of the list is `NULL`. A list that has no strings is not a failure. Such a list has the data of the destination.

The function can fail with the codes of the functions that write into a destination. Refer to [Failures](#failures). For this function, `ERROR_CODE_ARGUMENT_INVALID` also shows that the array is `NULL` and the count is not zero. The function can also fail with these codes:

| Code | Cause |
| --- | --- |
| `ERROR_CODE_SPAN_MISALIGNED` | The destination does not start at an address that a `string` permits. |
| `ERROR_CODE_SPAN_OVERLAP` | The array of C strings or one of the C strings has bytes where the function writes. |

The platform layer for Linux makes the arguments of `main` with this function. Refer to [Platform layer](platform-layer.md).

## Inputs that overlap the destination

The destination can contain the bytes of an input string. The function then keeps the bytes of each input until it copies them.

A function writes to the destination only. Thus it changes the bytes of an input only where the caller put that input in the destination. After such a call, use the result and not the input.

| Functions | Rule |
| --- | --- |
| `string_copy`, `string_repeat`, `string_to_upper`, `string_to_lower`, `string_to_terminated` | The input can have each possible position. |
| `string_concatenate`, `string_join` | The function writes the strings from the first to the last, or from the last to the first. It fails if each sequence changes a string before its copy. |
| `string_replace` | The string to examine can overlap the destination. The pattern and the replacement must not be in the bytes that the function writes. |

`string_from_u64` and `string_from_i64` have no input bytes. Thus their destination can be at each position.

A function with the suffix `_in_arena` writes only into free bytes, and no input can be there. Thus it does not change an input, and it writes from the first byte to the last.

### `string_concatenate` and `string_join`

Each string has a position in the result. These rules tell which sequence is safe:

- The sequence from the first to the last is safe if no string has bytes in the result before its position.
- The sequence from the last to the first is safe if no string has bytes in the result after its end.
- The separator obeys the same rules for each of its positions in the result.

Thus a string at the start of the destination can get a suffix or a prefix. This example adds the two.

```c
string name = string_copy(destination, STRING_LITERAL("module"));

name = string_concatenate(destination, name, STRING_LITERAL(".c"));
name = string_concatenate(destination, STRING_LITERAL("src/"), name);
```

The function fails with `ERROR_CODE_SPAN_OVERLAP` if the two sequences are not safe. For example, two strings in the destination cannot change places.

The array of strings that `string_join` gets must not overlap the destination.

### `string_replace`

If it is necessary, the function moves the string to a different position in the destination before it reads the string. Thus the function can use all the bytes of the destination, not only the bytes of the result.

The function fails with `ERROR_CODE_SPAN_OVERLAP` in two conditions:

- The pattern or the replacement has bytes where the function writes.
- The string starts before the destination, overlaps the destination, and is larger than the destination.

This example replaces text in its position.

```c
string path = string_copy(destination, STRING_LITERAL("a/b/c"));

path = string_replace(destination, path, STRING_LITERAL("/"), STRING_LITERAL("::"));
```

## Limits

- `string_to_upper` and `string_to_lower` change only the ASCII letters. All other bytes stay the same.
- `string_compare` uses the values of the bytes. It does not use the rules of a language.
- `string_from_u64` and `string_from_i64` write only decimal digits. The module has no functions for a different base.
- The module has no functions that change a string into a number.

## Tests

The program `shmo_string_test` examines the functions. The CMake test `string_functions_pass` runs it.

The tests have five groups:

- Tests of the result of each function for usual inputs and for limits.
- Tests of each failure. They make sure that the function sets the error code and does not write to the destination.
- Tests of overlap. They put the inputs and the destination at each possible position in a small area of memory.
- Tests of the collection types and of `string_list_from_terminated`. One test makes lists from random positions in an area of random bytes.
- Tests of the functions with the suffix `_in_arena`. They compare each result with the result of the function that has a destination. They also put each input at each position near the free bytes of an arena.

Each overlap test calculates the correct result from a copy of the area. It also calculates if the function must fail. Then it compares these values with the result of the function.

One test examines `string_from_u64` and `string_from_i64`: the limits of each type, the size functions, and the failures. A second test compares `string_find` and `string_find_last` with a search that examines each position. It uses each pattern and each text of two letters up to a size, and random texts that hold parts of their pattern.

The exit status of the program is zero if all tests pass. If a test fails, the exit status is the position of that test in the table `TESTS`.
