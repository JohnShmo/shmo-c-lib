# JSON

The JSON module reads and writes text in the JSON format of RFC 8259. The parse divides a text into a list of values. Other functions find the members of an object, decode a string, and give the value of a number. The writer makes a text in an arena.

`include/shmo/json.h` declares the functions. Each function name starts with `json_`. The functions obey the [Interface rules](interface-rules.md).

The functions call no function of an operating system. Thus the build compiles them for each system, and the tests run on each system.

## Files

| File | Contents |
| --- | --- |
| `include/shmo/json.h` | The declarations of the functions and of the types |
| `src/json.c` | The functions |
| `src/escaped_text.h` | The decode of a string with escape sequences, which `json.c` and `toml.c` use |
| `tests/json_test.c` | The test program |

## Functions

| Function | Operation |
| --- | --- |
| `json_parse` | Parses a text, and writes its values into a destination |
| `json_parse_size` | Gives the size of the destination that `json_parse` needs |
| `json_parse_in_arena` | Parses a text, and takes the memory for its values from an arena |
| `json_get_kind` | Gives the kind of a value |
| `json_child_first` | Gives the first child of an array or of an object |
| `json_child_next` | Gives the next child of the same parent |
| `json_find_member` | Finds the value of a member of an object by its name |
| `json_get_text` | Gives the text of a value, as the document contains it |
| `json_string_match` | Compares the characters of a string with a text |
| `json_string_decode` | Writes the characters of a string in UTF-8 into a destination |
| `json_string_decode_size` | Gives the size of the destination that `json_string_decode` needs |
| `json_string_decode_in_arena` | Writes the characters of a string in UTF-8 into memory from an arena |
| `json_number_to_i64` | Gives the value of a number as an `i64` |
| `json_number_to_u64` | Gives the value of a number as a `u64` |
| `json_number_to_f64` | Gives the value of a number as an `f64` |
| `json_writer_start` | Starts a writer in an arena |
| `json_write_object_start`, `json_write_object_end` | Start and end an object |
| `json_write_array_start`, `json_write_array_end` | Start and end an array |
| `json_write_name` | Writes the name of a member |
| `json_write_string`, `json_write_i64`, `json_write_u64`, `json_write_f64`, `json_write_bool`, `json_write_null` | Write a value |
| `json_write_raw` | Writes a value that is already JSON text |
| `json_writer_end` | Ends a writer, and gives its text |

## Parse

`json_parse` examines the text two times with the same code. The first time, it finds the defect and counts the values. The second time, it writes the values. `json_parse_size` does only the first examination. Thus the size function gives exactly the size that `json_parse` writes.

`json_parse_in_arena` examines the text one time. It takes the memory of each value from the arena when it finds the value. If the text has a defect, the arena gets the memory back. Thus the defect is the result also when the arena is too small for the values before it.

This example parses a text in a block on the stack.

```c
json_value block[64];
json_document document = json_parse(SPAN_FROM_ARRAY(block), text);

if (document.values.data == NULL) {
    return error_code_get();
}
if (document.defect != JSON_DEFECT_NONE) {
    /* The text does not obey the grammar. */
}
```

### Document

`json_document` is the result of a parse.

| Member | Contents |
| --- | --- |
| `text` | The text. The document refers to its bytes. Thus keep the text while you use the document. |
| `values` | The values. A text that has a defect has no values. On failure, the data is `NULL`. |
| `defect` | The defect, or `JSON_DEFECT_NONE` |
| `defect_position` | The position of the first byte of the defect |

### Values

The list has one `json_value` for each value of the text, in the sequence of their start positions. The first value is the root. The first child of an array or of an object follows its parent directly in the list.

| Member | Contents |
| --- | --- |
| `start` | The position of the first byte of the value in the text |
| `size` | The number of bytes from the first byte of the value to its last byte. A string includes its quotation marks. An array and an object include their brackets. |
| `next` | The index of the next child of the same parent, or `JSON_VALUE_NONE` |
| `count` | The number of items of an array, or the number of members of an object. Zero for each other kind. |
| `kind` | The kind, a `json_kind` |

The children of an array are its items. The children of an object are its members, in pairs: the name of the member, then its value. Each name is a string value. Thus the `next` of a name is the index of its value, and the `next` of that value is the index of the next name.

| Kind | Value |
| --- | --- |
| `JSON_KIND_NONE` | No value. Only `JSON_VALUE_NONE` has this kind. |
| `JSON_KIND_NULL` | `null` |
| `JSON_KIND_FALSE` | `false` |
| `JSON_KIND_TRUE` | `true` |
| `JSON_KIND_NUMBER` | A number |
| `JSON_KIND_STRING` | A string |
| `JSON_KIND_ARRAY` | An array |
| `JSON_KIND_OBJECT` | An object |

The destination must start at an address that a `json_value` permits. An array of `json_value` objects always does. A `json_value` has 20 bytes.

### Grammar

The grammar is the grammar of RFC 8259. These rules apply:

- The text is one value. White space can come before and after it. White space is a space, a tab, a line feed, and a carriage return.
- An array or an object is at a level of nesting. The root has the level 1. The deepest level is `JSON_NESTING_MAX`, 256.
- A string contains only correct UTF-8. A character that is not correct UTF-8 is a defect. An overlong form, a surrogate, and a value above U+10FFFF are examples.
- An escape sequence `\u` that gives a surrogate is correct, also when it has no partner.
- A byte order mark at the start of the text is a defect.
- The text cannot contain comments.
- An object can have two members with the same name.

### Defects

A text that does not obey the grammar is not a failure. The parse gives the first defect and its position, and it does not change the error code of the thread. The document then has no values, and the size function gives zero. The data of the values is the address of the destination. Thus the destination must have data, also when its size is zero.

| Defect | Cause | Position |
| --- | --- | --- |
| `JSON_DEFECT_END_UNEXPECTED` | The text ends before its value is complete. An empty text is an example. | The size of the text |
| `JSON_DEFECT_CHARACTER_UNEXPECTED` | The grammar does not permit this byte at its position. A comma before `]` and a text after the value are examples. | The byte |
| `JSON_DEFECT_NUMBER_INVALID` | A number does not have a digit where the grammar needs one, or it has a zero before a digit | The byte where the digit must be, or the digit after the zero |
| `JSON_DEFECT_CONTROL_CHARACTER` | A string contains a byte from 0x00 to 0x1F | The byte |
| `JSON_DEFECT_ESCAPE_INVALID` | A `\` in a string does not start a correct escape sequence | The `\` |
| `JSON_DEFECT_UTF8_INVALID` | A string contains bytes that are not correct UTF-8 | The first byte of the incorrect character |
| `JSON_DEFECT_NESTING_TOO_DEEP` | An array or an object is at a level deeper than `JSON_NESTING_MAX` | The bracket of that array or object |

### Failures

On failure, the data of the values is `NULL`, and the function does not write to the destination. The size function gives `JSON_SIZE_INVALID` on failure.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The data of the destination is `NULL`, or the text has bytes and `NULL` data. |
| `ERROR_CODE_INPUT_TOO_LARGE` | The text has more bytes than `JSON_TEXT_SIZE_MAX`. A position is a `u32`. |
| `ERROR_CODE_SIZE_OVERFLOW` | The size of the result is too large for a `usize`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_MISALIGNED` | The destination does not start at an address that a `json_value` permits. |
| `ERROR_CODE_SPAN_OVERLAP` | The text has bytes where the function writes. |

## Access to the values

The access functions get the document and the index of a value. Each of them accepts `JSON_VALUE_NONE` as the index. Thus a sequence of calls needs no test after each step.

```c
u32 uri = json_find_member(document, json_find_member(document, 0, STRING_LITERAL("textDocument")),
                           STRING_LITERAL("uri"));

if (json_get_kind(document, uri) != JSON_KIND_STRING) {
    /* The member is not there, or it is not a string. */
}
```

| Function | Result for `JSON_VALUE_NONE` |
| --- | --- |
| `json_get_kind` | `JSON_KIND_NONE` |
| `json_child_first`, `json_child_next`, `json_find_member` | `JSON_VALUE_NONE` |
| `json_string_match` | `FALSE` |
| `json_get_text`, `json_string_decode_size`, `json_string_decode`, `json_string_decode_in_arena`, `json_number_to_i64`, `json_number_to_u64` | A failure with `ERROR_CODE_ARGUMENT_INVALID` |

An index that is not `JSON_VALUE_NONE` must be the index of a value of the document. The functions examine this with `ASSERT`.

`json_find_member` compares the characters of each name after the escape sequences. Thus `"name"` is the name `name`. If the object has two members with the name, the function gives the value of the first. A value that is not an object has no members. A member that the object does not have is not a failure: the result is `JSON_VALUE_NONE`.

`json_get_text` gives the bytes of the value in the text, with no change. A string includes its quotation marks and its escape sequences. The writer can write this text again with `json_write_raw`.

## Strings

`json_string_decode` writes the characters of a string in UTF-8. It replaces each escape sequence with its character. Two escape sequences `\u` that give a surrogate pair give one character. A surrogate that has no partner gives the character U+FFFD. `json_string_decode_size` gives the number of bytes. The result is never larger than the text of the string.

`json_string_match` compares the characters with a text, with the same rules. It writes nothing.

| Code of `json_string_decode` | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The value is not a string, or the data of the destination is `NULL`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_OVERLAP` | The destination overlaps the text of the value. |

`json_string_decode_in_arena` takes the memory for the characters from an arena. It decodes the string one time if the arena has sufficient free bytes for the text of the value. If not, it counts the characters first. Refer to [Interface rules](interface-rules.md#the-suffix-_in_arena) for its failures.

## Numbers

`json_number_to_i64` and `json_number_to_u64` give the value of a number. The value of the number decides, and not its form. Thus `1e2`, `100.0`, and `1000e-1` give 100. A value that is not an integer, and a value that the type cannot hold, fail with `ERROR_CODE_NUMBER_OUT_OF_RANGE`. `-0` gives zero for each type.

`json_number_to_f64` gives the `f64` that is nearest to a number. Thus an integer above 2^53 can get a different value. A number that is too large for an `f64` fails with `ERROR_CODE_NUMBER_OUT_OF_RANGE`. `-0` gives a negative zero.

On failure, the function does not change the result.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The value is not a number, or the result pointer is `NULL`. |
| `ERROR_CODE_NUMBER_OUT_OF_RANGE` | The type of the result cannot hold the value. A value with a fraction is an example for an integer type. |

## Writer

A `json_writer` makes one JSON text in an arena. `json_writer_start` starts it. Each write function adds one part. `json_writer_end` gives the text.

```c
json_writer writer = json_writer_start(arena);
string text;

json_write_object_start(&writer);
json_write_name(&writer, STRING_LITERAL("count"));
json_write_u64(&writer, 3);
json_write_object_end(&writer);
text = json_writer_end(&writer);
if (text.data == NULL) {
    return error_code_get();
}
```

The text is `{"count":3}`. The writer writes no white space.

The writer adds the bytes at the end of the arena. Thus the text is one block. Do not take memory from the arena between `json_writer_start` and `json_writer_end`. If a different part of the arena comes between two parts of the text, the writer fails.

These rules apply to the sequence of the writes:

- The text has exactly one root value.
- In an array, each write of a value adds an item. The writer writes the commas.
- In an object, a name comes before each value. `json_write_name` writes the name, and the next write gives its value.
- `json_write_object_end` ends an object, and `json_write_array_end` ends an array. Each ends the innermost open level.
- The deepest level is `JSON_NESTING_MAX`.

`json_write_string` and `json_write_name` write an escape sequence for a quotation mark and for a backslash. A control character from U+0000 to U+001F also gets an escape sequence: `\b`, `\f`, `\n`, `\r`, `\t`, or `\u00` and two hexadecimal digits. Each byte that does not start a correct UTF-8 character gives the character U+FFFD. Thus the text is always correct JSON.

`json_write_f64` writes the shortest decimal text that gives the number again. The text has a fraction or an exponent, such as `3.0` and `1e30`. JSON has no text for an infinity or a NaN, thus the writer fails for these.

`json_write_raw` writes a value that is already JSON text, with no change. It parses the value first. A text that is not exactly one correct value fails. The levels of the value come after the open levels of the writer. A value that goes deeper than `JSON_NESTING_MAX` in the text fails.

### Failures of the writer

The first failure stops the writer. The writer sets the error code, and it resets the arena to the mark of `json_writer_start`. It then ignores each subsequent write. `json_writer_end` gives a `NULL` result and sets the code of the first failure again. Thus one examination after `json_writer_end` is sufficient.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The arena is `NULL`. A write that the rules of the sequence do not permit. A text with bytes and `NULL` data. A raw value that is not one correct value. A different part of the arena between two parts of the text. At `json_writer_end`: an open array or object, or no root value. |
| `ERROR_CODE_ARENA_FULL` | The arena has too few free bytes for the text. |
| `ERROR_CODE_SIZE_OVERFLOW` | The escape sequences of a string make its size too large for a `usize`. |
| `ERROR_CODE_NUMBER_OUT_OF_RANGE` | An `f64` is an infinity or a NaN. |

## Limits

- A text has `JSON_TEXT_SIZE_MAX` bytes at most, because a position is a `u32`.
- The writer does not examine the names of an object. Two members can get the same name.

## Tests

The program `shmo_json_test` examines the functions. The CMake test `json_functions_pass` runs it.

The tests have these groups:

- Tests of the values of known texts: the kinds, the positions, the links between the children, and the numbers of items and members
- Tests of the access functions with `JSON_VALUE_NONE`, with escape sequences in names, and with two members of the same name
- Tests of the decode of each escape sequence, of surrogate pairs, and of surrogates with no partner
- Tests of numbers at the limits of `i64` and `u64`, and of numbers with a fraction or an exponent
- Tests of `f64` numbers in both directions, and of the numbers that JSON cannot hold
- Tests of each defect and of its position, and of the deepest nesting
- Tests of each failure. They make sure that the function sets the error code and does not write to the destination.
- Tests of the writer: each kind of value, the escape sequences, and the replacement of bytes that are not correct UTF-8
- Tests of each rule of the sequence of the writes, and of an arena that is one byte too small
- Tests of the functions with the suffix `_in_arena`. Each correct parse and each decode of the other tests also runs in an arena. Each text that has a defect gives the same defect in an arena that is too small.
- Fuzzer tests. They use a sequence of random numbers that is the same in each run.

The first fuzzer test makes texts from random parts of the grammar and from random bytes. It compares the defect, its position, and the number of values with the result of a reference parse in the test file. The reference parse is recursive, and its code is different. The test also makes sure that the size function agrees with the parse, and that a destination with one value less fails.

The second fuzzer test writes random values with the writer: numbers, strings, truth values, `null`, arrays, and objects. It then parses the text. It makes sure that each value has the kind, the characters, the number, or the number of children that the test wrote.

The exit status of the program is zero if all tests pass. If a test fails, the exit status is the position of that test in the table `TESTS`.
