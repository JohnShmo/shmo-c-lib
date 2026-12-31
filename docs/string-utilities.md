# String utilities

The string utilities are the functions of the library that examine and make strings. `include/shmo/string_utilities.h` declares most of them, and their names start with `string_`. Three more modules are for the parts of a text: the string builder, UTF-8, and the texts of floating-point numbers.

The functions obey the [Interface rules](interface-rules.md).

## Files

| File | Contents |
| --- | --- |
| `include/shmo/string_utilities.h` | The `string` type and the declarations of the functions |
| `src/string_utilities.c` | The functions |
| `include/shmo/string_builder.h`, `src/string_builder.c` | The string builder, which makes a text part by part in an arena |
| `include/shmo/utf8.h`, `src/utf8.c` | The decoding and the encoding of code points in UTF-8 |
| `src/utf8_sequence.h` | The rules for the bytes of one code point, which `utf8.c`, `json.c`, and `toml.c` use |
| `src/string_check.h` | The examination of a string, a destination, and an arena that a function gets |
| `src/digit.h` | The values of the digits in a text |
| `include/shmo/float_text.h`, `src/float_text.c` | The change of floating-point numbers into text, and of text into floating-point numbers |
| `tests/string_test.c`, `tests/string_builder_test.c`, `tests/utf8_test.c`, `tests/float_text_test.c` | The test programs |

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

`string_cut` gives the part before the separator and the part after it. This example divides an option into its name and its value.

```c
string name;
string value;

if (string_cut(STRING_LITERAL("--output=a.txt"), STRING_LITERAL("="), &name, &value)) {
    option_set(name, value);
}
```

## Steps through a text

These functions give the pieces of a text one by one. They take no memory, and they do not fail. Each piece refers to the bytes of the text.

| Functions | Pieces |
| --- | --- |
| `string_parts_start`, `string_parts_next` | The parts between the occurrences of a separator |
| `string_lines_start`, `string_lines_next` | The lines |
| `utf8_code_points_start`, `utf8_code_points_next` | The code points. Refer to [UTF-8](#utf-8). |

The start function gives an object that holds the position in the text. The next function gives one piece. It gives `FALSE` after the last piece, and it then does not change its result.

```c
string_lines lines = string_lines_start(text);
string line;

while (string_lines_next(&lines, &line)) {
    line_use(line);
}
```

These rules apply to the parts:

- A text has one part more than it has separators. Thus `a,,b` has three parts, and `a,` has two parts.
- An empty text has one empty part.
- A separator that has no bytes does not occur. The text is then one part.

These rules apply to the lines:

- An LF ends a line, and also a CR and an LF together. The line does not include these bytes.
- A CR alone is a byte of its line.
- A line end that is the last bytes of the text does not start one more line. Thus an empty text has no line, and a text with only an LF has one empty line.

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

### Integers

These functions write an integer as text. The suffix `_size` gives the size, and the suffix `_in_arena` gives the function that takes the memory from an arena.

| Function | Result |
| --- | --- |
| `string_from_u64(destination, value, base)` | The text of an unsigned integer |
| `string_from_i64(destination, value, base)` | The text of a signed integer |

The base is from `STRING_BASE_MIN`, which is 2, to `STRING_BASE_MAX`, which is 36. These rules apply to the text:

- The text has a minus sign before a negative number.
- The digits above 9 are lowercase letters: `a` is 10, and `z` is 35.
- The text has no zeros before the first digit that is not zero. The number zero gives the text `0`.
- The text has no prefix for the base, and no terminator.

The text has 1 to `STRING_NUMBER_SIZE_MAX` bytes. `STRING_NUMBER_SIZE_MAX` is 65: 64 binary digits and a sign. Thus a destination of `STRING_NUMBER_SIZE_MAX` bytes is always sufficient.

```c
char digits[STRING_NUMBER_SIZE_MAX];
string count = string_from_u64(SPAN_FROM_ARRAY(digits), args.size, 10);
```

These functions read an integer from a text.

| Function | Result |
| --- | --- |
| `string_to_u64(text, base, &value)` | An unsigned integer |
| `string_to_i64(text, base, &value)` | A signed integer. The text can start with a minus sign. |

A function that reads an integer reads all bytes of the text. The letters can be uppercase or lowercase, and zeros before the number are correct. White space, a plus sign, a prefix for the base, and a separator between the digits are not correct.

### Floating-point numbers

| Function | Operation |
| --- | --- |
| `string_from_f64(destination, value)`, `string_from_f32(destination, value)` | Write the shortest decimal text that gives the number again |
| `string_to_f64(text, &value)`, `string_to_f32(text, &value)` | Give the number of the type that is nearest to the number of a text |

`string_from_f64` and `string_from_f32` also have the forms with the suffixes `_size` and `_in_arena`. The text has 3 to `STRING_FLOAT_SIZE_MAX` bytes, and `STRING_FLOAT_SIZE_MAX` is 24.

These rules apply to the text of a number:

- The text has a fraction or an exponent. Examples are `3.0`, `0.1`, `1e30`, and `-2.5e-8`.
- A number whose decimal exponent is from -4 to 15 has no exponent in its text.
- An infinity gives `inf` or `-inf`, and each NaN gives `nan`. A negative zero gives `-0.0`.
- An `f32` and an `f64` can have different texts for one number. The `f32` that is nearest to 1/3 gives `0.33333334`, and the `f64` gives `0.3333333333333333`.

A text to read has one of these forms, after an optional minus sign:

| Form | Examples |
| --- | --- |
| Decimal digits, with an optional fraction and an optional exponent | `15`, `0.1`, `2.5e-8` |
| `0x` and hexadecimal digits, with an optional fraction, then `p` and a power of two in decimal digits | `0x1.8p1`, `0xffp-4` |
| A word | `inf`, `nan` |

A `.` must have a digit on each side. The letters of a digit, `x`, `e`, and `p` can be uppercase or lowercase.

The result is exact: no other number of the type is nearer to the number of the text. If two numbers are equally near, the result is the number whose last bit is zero. A number that is too small for the type gives zero.

`float_text.h` has the functions below these. They use the bits of a number, and thus no operation on floating-point numbers. A program for a different processor can use them.

| Function | Operation |
| --- | --- |
| `float_text_decode(text, format, &value)` | Gives the bits. It also tells if the function rounded the number, and if the number is too large for the format. |
| `float_text_encode(destination, bits, format)` | Writes the text of the bits |

`float_text_decode` gives an infinity for a number that is too large. `string_to_f64` and `string_to_f32` fail for such a number.

A text of 19 digits or fewer with a decimal exponent from -27 to 27 needs one product or one quotient of integers. All other texts, and each text that a function writes, need calculations with decimal digits. The number of these calculations increases with the magnitude of the exponent. Thus a number near the limits of an `f64` takes approximately 100 times the time of a number near 1.

### Failures of the numbers

On failure, the data of a text is `NULL`, and the function does not write to the destination. A function that reads a number then gives `FALSE`, and it does not change the result. A size function gives `STRING_SIZE_INVALID`.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The base is not correct. The data of the destination or the result pointer is `NULL`. The text has bytes and `NULL` data. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the text. |
| `ERROR_CODE_NUMBER_INVALID` | The text is not a number of the form that the function reads. |
| `ERROR_CODE_NUMBER_OUT_OF_RANGE` | The type cannot hold the number. |

The functions with the suffix `_in_arena` have the failures of [Failures](#failures).

## String builder

A `string_builder` makes one text in an arena, part by part. `string_builder_start` starts it, each add function adds one part, and `string_builder_end` gives the text.

```c
string_builder text = string_builder_start(memory);
string result;

string_builder_add(&text, STRING_LITERAL("address 0x"));
string_builder_add_u64(&text, address, 16);
string_builder_add_code_point(&text, '\n');
result = string_builder_end(&text);
if (result.data == NULL) {
    return error_code_get();
}
```

| Function | Part |
| --- | --- |
| `string_builder_add(&text, part)` | A string |
| `string_builder_add_repeat(&text, part, count)` | A string many times |
| `string_builder_add_aligned(&text, part, width, alignment, fill)` | A string in a field |
| `string_builder_add_code_point(&text, code_point)` | A code point in UTF-8, such as `','` |
| `string_builder_add_u64(&text, value, base)`, `string_builder_add_i64(&text, value, base)` | An integer |
| `string_builder_add_f64(&text, value)`, `string_builder_add_f32(&text, value)` | A floating-point number |

`string_builder_add_aligned` makes a string as wide as a field. The width counts code points. `STRING_ALIGNMENT_LEFT` puts the fill characters after the string, and `STRING_ALIGNMENT_RIGHT` puts them before it. `STRING_ALIGNMENT_CENTER` puts them on the two sides. A string that is wider than the field gets no fill characters, and it keeps all of its bytes.

The member `size` is the number of bytes of the text until now. A part can be a piece of the text itself. After `string_builder_end`, the builder is ready for the first part of a new text.

### Memory of the builder

While the text has the last bytes of the arena, each part goes directly after it. The caller can also take other memory from the arena between two parts. The next part then moves the text into a new block, which has room for two times the text. Thus the bytes that the builder copies increase only as the size of the text. The old blocks stay in the arena until the caller resets it. All blocks together have less than four times the size of the text.

`string_builder_end` gives the room that is left back to the arena, if no other memory comes after it. Do not reset the arena to a mark before the text while the builder is in use.

### Failures of the builder

The first failure stops the builder. It sets the error code, and the builder then ignores each subsequent part. `string_builder_end` gives a `NULL` result and sets the code of the first failure again. Thus one examination after `string_builder_end` is sufficient.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The arena is `NULL`, or it has no block. A string has bytes and `NULL` data. A base, an alignment, or a code point is not correct. |
| `ERROR_CODE_SPAN_OVERLAP` | A string has bytes in the free bytes of the arena. |
| `ERROR_CODE_ARENA_FULL` | The arena has too few free bytes for the text. |
| `ERROR_CODE_SIZE_OVERFLOW` | The size of the text is too large for a `usize`. |

## UTF-8

Correct UTF-8 is the form that RFC 3629 defines. An overlong form, the form of a surrogate, and a code point above U+10FFFF are not correct.

| Function | Operation |
| --- | --- |
| `utf8_decode_code_point(text, position, &code_point)` | Decodes the code point at a position, and gives its number of bytes |
| `utf8_code_points_start(text)`, `utf8_code_points_next(&points, &code_point)` | Give each code point of a text |
| `utf8_find_invalid(text)` | Gives the position of the first bytes that are not correct, or `UTF8_INDEX_NONE` |
| `utf8_code_point_encode(destination, code_point)` | Writes the bytes of a code point. The function also has the forms with the suffixes `_size` and `_in_arena`. |

Bytes that are not correct are a result, and not a failure. They give the value `UTF8_CODE_POINT_INVALID`. The number of bytes is then the size of the longest start of a correct sequence, and a minimum of one byte. This is the "maximal subpart" of the Unicode standard. Thus a caller can continue after these bytes.

`utf8_decode_code_point` fails with `ERROR_CODE_RANGE_INVALID` for a position that is not in the text. `utf8_code_point_encode` fails with `ERROR_CODE_ARGUMENT_INVALID` for a surrogate and for a value above U+10FFFF.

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
- The width of a field counts code points. It does not count the cells that a terminal shows.

## Tests

| Program | CMake test | Subject |
| --- | --- | --- |
| `shmo_string_test` | `string_functions_pass` | The functions of `string_utilities.h` |
| `shmo_string_builder_test` | `string_builder_functions_pass` | The string builder |
| `shmo_utf8_test` | `utf8_functions_pass` | UTF-8 |
| `shmo_float_text_test` | `float_text_functions_pass` | The texts of floating-point numbers |

### Strings

The tests have five groups:

- Tests of the result of each function for usual inputs and for limits.
- Tests of each failure. They make sure that the function sets the error code and does not write to the destination.
- Tests of overlap. They put the inputs and the destination at each possible position in a small area of memory.
- Tests of the collection types and of `string_list_from_terminated`. One test makes lists from random positions in an area of random bytes.
- Tests of the functions with the suffix `_in_arena`. They compare each result with the result of the function that has a destination. They also put each input at each position near the free bytes of an arena.

Each overlap test calculates the correct result from a copy of the area. It also calculates if the function must fail. Then it compares these values with the result of the function.

The tests of the integers use each base. They add one to the text of the largest number of each type, and make sure that the function refuses the new text. The tests of the steps use each text of a few letters up to a size. One test compares `string_find` and `string_find_last` with a search that examines each position. It uses each pattern and each text of two letters up to a size, and random texts that hold parts of their pattern.

### String builder, UTF-8, and floating-point numbers

- The random test of the builder writes each text a second time with simple code. It takes other memory from the arena between the parts, and makes sure that this memory stays the same.
- The tests of UTF-8 use each code point. For random bytes, they compare the results with the table of correct sequences of the Unicode standard.
- The tests of the floating-point numbers use numbers that are halfway between two values, and texts of one million digits. One test compares the two calculations that read a text.

The exit status of a program is zero if all tests pass. If a test fails, the exit status is the position of that test in the table `TESTS`.
