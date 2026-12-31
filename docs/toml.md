# TOML

The TOML module reads text in the TOML 1.0 format. The parse divides a text into a list of values. Other functions find the members of a table, decode a string, and give the value of a number or of a time. The module does not write TOML text.

`include/shmo/toml.h` declares the functions. Each function name starts with `toml_`. The functions obey the [Interface rules](interface-rules.md). They have the same form as the functions of the [JSON](json.md) module.

The functions call no function of an operating system. Thus the build compiles them for each system, and the tests run on each system.

## Files

| File | Contents |
| --- | --- |
| `include/shmo/toml.h` | The declarations of the functions and of the types |
| `src/toml.c` | The functions |
| `src/escaped_text.h` | The decode of a string with escape sequences, which `json.c` and `toml.c` use |
| `src/float_text_separated.h` | The read of a floating-point number that has `_` between its digits |
| `tests/toml_test.c` | The test program |

## Functions

| Function | Operation |
| --- | --- |
| `toml_parse` | Parses a text, and writes its values into a destination |
| `toml_parse_size` | Gives the size of the destination that `toml_parse` needs |
| `toml_parse_in_arena` | Parses a text, and takes the memory for its values from an arena |
| `toml_get_kind` | Gives the kind of a value |
| `toml_child_first` | Gives the first child of an array or of a table |
| `toml_child_next` | Gives the next child of the same parent |
| `toml_find_member` | Finds the value of a member of a table by its key |
| `toml_get_key` | Gives the key of a value |
| `toml_get_text` | Gives the text of a value, as the document contains it |
| `toml_string_match` | Compares the characters of a string or of a key with a text |
| `toml_string_decode` | Writes the characters of a string or of a key in UTF-8 into a destination |
| `toml_string_decode_size` | Gives the size of the destination that `toml_string_decode` needs |
| `toml_string_decode_in_arena` | Writes the characters of a string or of a key in UTF-8 into memory from an arena |
| `toml_number_to_i64` | Gives the value of an integer as an `i64` |
| `toml_number_to_f64` | Gives the value of a number as an `f64` |
| `toml_time_to_parts` | Gives the parts of a date and of a time |

## Parse

`toml_parse_in_arena` examines the text one time. It takes the memory of each value from the arena when it finds the value.

`toml_parse` examines the text two times with the same code. The first time, it finds a defect of the grammar and counts the values. The second time, it writes the values.

`toml_parse_size` does only the first examination. It has no memory, thus it cannot find a key or a table that comes two times. It counts each part of each header as a new table. For example, the text `[a.b]` and `[a.c]` names the table `a` two times. The size is always sufficient, but the document can have fewer values.

This example parses a text in an arena, and finds a value.

```c
toml_document document = toml_parse_in_arena(memory, text);
u32 name;

if (document.values.data == NULL) {
    return error_code_get();
}
if (document.defect != TOML_DEFECT_NONE) {
    /* The text does not obey TOML. The document has the place of the defect. */
}
name = toml_find_member(document, toml_find_member(document, 0, STRING_LITERAL("package")), STRING_LITERAL("name"));
if (toml_get_kind(document, name) != TOML_KIND_STRING) {
    /* The member is not there, or it is not a string. */
}
```

### Document

`toml_document` is the result of a parse.

| Member | Contents |
| --- | --- |
| `text` | The text. The document refers to its bytes. Thus keep the text while you use the document. |
| `values` | The values. A text that has a defect has no values. On failure, the data is `NULL`. |
| `bucket_count` | The number of buckets for the search of a key |
| `defect` | The defect, or `TOML_DEFECT_NONE` |
| `defect_position`, `defect_size` | The place of the defect |
| `first_position`, `first_size` | The place of the first key or table, if the defect is a conflict with it |

### Values

The first value of the list is the root, a table. The children of an array are its items. The children of a table are its members, in pairs: a key, then its value. The index of the value is the index of its key plus one. The sequence of the children is the sequence in the text.

| Member | Contents |
| --- | --- |
| `start`, `size` | The place of the value in the text |
| `parent` | The index of the array or of the table that has this child |
| `next` | The index of the next child of the same parent, or `TOML_VALUE_NONE` |
| `first`, `last` | The index of the first child and of the last child, or `TOML_VALUE_NONE` |
| `count` | The number of items of an array, or the number of members of a table. Zero for each other kind. |
| `hash`, `bucket`, `bucket_next` | The data for the search of a key |
| `kind` | The kind, a `toml_kind` |
| `form` | The form of a table or of an array, a `toml_form` |

The place of a value depends on its form:

| Value | Place |
| --- | --- |
| The root | The full text |
| A key | One part of a dotted key, with its quotation marks |
| A string | The string with its quotation marks |
| An array or a table with the form `TOML_FORM_INLINE` | The text from the first bracket to the last bracket |
| An array or a table with the form `TOML_FORM_HEADER` | The header with its brackets. An array of tables has the place of its first header, and each of its tables has the place of its own header. |
| A table with the form `TOML_FORM_DOTTED` or `TOML_FORM_IMPLICIT` | The key |

A program can thus report a mistake that the parse cannot know, such as a value of an incorrect kind. The place of the value is in `document.values.data[value]`. The place of its key is in `document.values.data[toml_get_key(document, value)]`.

The destination must start at an address that a `toml_value` permits. An array of `toml_value` objects always does. A `toml_value` has 44 bytes.

### Grammar

The grammar is the grammar of TOML 1.0. These rules apply where TOML permits a selection:

- A byte order mark at the start of the text has no effect. Positions count from the first byte of the text, and the mark is part of the text. At a different place between the lines, the mark is a defect. The JSON module refuses the mark also at the start. The reason for the difference: programs write JSON, but persons write TOML, and some editors add the mark.
- An integer that an `i64` cannot hold is a defect.
- The end of a line in a multi-line string is one line feed, also when the text has a carriage return and a line feed.
- The second of a time can be 60, a leap second. The year can be 0.
- A date must exist. For example, `1900-02-29` is a defect.

The root has the level 1. Each open bracket of a value adds a level, and so does each part of a key or of a header that names a table. The deepest level is `TOML_NESTING_MAX`, 256. An array of tables and its table are one level together. Thus a function that follows the children has 512 steps down at most.

### Defects

A text that does not obey TOML is not a failure. The parse gives one defect and its place, and it does not change the error code of the thread. The document then has no values. The data of the values is the address of the destination. Thus the destination must have data.

A defect of the grammar comes before a conflict of two keys or tables, at each position in the text.

| Defect of the grammar | Cause | Place |
| --- | --- | --- |
| `TOML_DEFECT_END_UNEXPECTED` | The text ends in a header, a key, an array, or an inline table | The end of the text, with the size zero |
| `TOML_DEFECT_CHARACTER_UNEXPECTED` | The grammar does not permit this character here | The character |
| `TOML_DEFECT_CONTROL_CHARACTER` | A control character that is not a tab or the end of a line, also in a comment | The byte |
| `TOML_DEFECT_UTF8_INVALID` | Bytes that are not correct UTF-8 | The first byte |
| `TOML_DEFECT_KEY_MISSING` | A key, or a part of it, must be here | The character that is here |
| `TOML_DEFECT_EQUALS_MISSING` | A key has no `=` after it | The key |
| `TOML_DEFECT_VALUE_MISSING` | An `=` has no value after it | The `=` |
| `TOML_DEFECT_VALUE_INVALID` | A word is not a value. `True` is an example. | The word |
| `TOML_DEFECT_NUMBER_INVALID` | A number has an incorrect form | The word |
| `TOML_DEFECT_INTEGER_OUT_OF_RANGE` | An `i64` cannot hold the integer | The word |
| `TOML_DEFECT_TIME_INVALID` | A date or a time has an incorrect form, or it does not exist | The date and the time |
| `TOML_DEFECT_STRING_NOT_CLOSED` | A string has no quotation marks at its end | The string to the end of its line. For a multi-line string, its first three quotation marks. |
| `TOML_DEFECT_ESCAPE_INVALID` | A `\` does not start a correct escape sequence | The escape sequence |
| `TOML_DEFECT_LINE_END_MISSING` | A line has more text after its header or its value | The first character of that text |
| `TOML_DEFECT_NESTING_TOO_DEEP` | A value is at a level deeper than `TOML_NESTING_MAX` | The bracket, or the part of the key |

| Conflict | Cause | Place |
| --- | --- | --- |
| `TOML_DEFECT_KEY_REPEATED` | A table has two members with the same key | The second key or header |
| `TOML_DEFECT_TABLE_REPEATED` | A header defines a table that the text defined before | The second header |
| `TOML_DEFECT_KEY_NOT_TABLE` | A part of a key names a value that is not a table | The part of the key |
| `TOML_DEFECT_TABLE_CLOSED` | A key or a header adds to a table or an array that it cannot extend | The part of the key, or the header |

For a conflict, `first_position` and `first_size` give the place of the first key. If a header defined the first table, they give the place of that header.

### Failures

On failure, the data of the values is `NULL`, and `toml_parse` does not write to the destination. The size function gives `TOML_SIZE_INVALID` on failure.

| Code | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The data of the destination is `NULL`, the arena is `NULL`, or the text has bytes and `NULL` data. |
| `ERROR_CODE_INPUT_TOO_LARGE` | The text has more bytes than `TOML_TEXT_SIZE_MAX`. A position is a `u32`. |
| `ERROR_CODE_SIZE_OVERFLOW` | The size of the result is too large for a `usize`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than `toml_parse_size` gives. |
| `ERROR_CODE_SPAN_MISALIGNED` | The destination does not start at an address that a `toml_value` permits. |
| `ERROR_CODE_SPAN_OVERLAP` | The text has bytes where the function writes. |
| `ERROR_CODE_ARENA_FULL` | The arena has too few free bytes for the values. |

An arena that is too small still gives a defect of the grammar. It gives a conflict only if it has sufficient bytes for the values before the conflict.

### Time and memory

The time for a parse is linear in the size of the text, also for many keys in one table and for many tables. The values are also a hash table: each value has room for the start of one bucket. When the number of values doubles, the parse puts the keys into more buckets. `toml_find_member` uses the same buckets, thus its time does not depend on the number of members.

A person who selects the keys can make many keys with one hash value. The parse of such a text is slower. Refer to `include/shmo/hash.h`.

## Access to the values

The access functions get the document and the index of a value. Each of them accepts `TOML_VALUE_NONE` as the index. Thus a sequence of calls needs no test after each step.

| Function | Result for `TOML_VALUE_NONE` |
| --- | --- |
| `toml_get_kind` | `TOML_KIND_NONE` |
| `toml_child_first`, `toml_child_next`, `toml_find_member`, `toml_get_key` | `TOML_VALUE_NONE` |
| `toml_string_match` | `FALSE` |
| All other functions | A failure with `ERROR_CODE_ARGUMENT_INVALID` |

An index that is not `TOML_VALUE_NONE` must be the index of a value of the document. The functions examine this with `ASSERT`.

`toml_find_member` gets one key, and not a dotted key. It compares the characters after the escape sequences. Thus `"name"` and `name` are the same key.

## Strings

`toml_string_decode` writes the characters of a string or of a key in UTF-8. It replaces each escape sequence with its character. It leaves out the first end of a line of a multi-line string. A `\` at the end of a line gives no character, and the white space after it gives none. The result is never larger than the text of the string.

| Code of `toml_string_decode` | Cause |
| --- | --- |
| `ERROR_CODE_ARGUMENT_INVALID` | The value is not a string and not a key, or the data of the destination is `NULL`. |
| `ERROR_CODE_SPAN_TOO_SMALL` | The destination has fewer bytes than the result. |
| `ERROR_CODE_SPAN_OVERLAP` | The destination overlaps the text of the value. |

## Numbers

`toml_number_to_i64` gives the value of an integer. The value `1.0` is not an integer.

`toml_number_to_f64` gives the `f64` that is nearest to a floating-point number or to an integer. A number that is too large for an `f64`, such as `1e400`, is not a defect. The function fails for it with `ERROR_CODE_NUMBER_OUT_OF_RANGE`.

## Dates and times

`toml_time_to_parts` gives the parts of a value as numbers. The kind tells which parts the value has. Each other part is zero.

| Kind | Example | Parts |
| --- | --- | --- |
| `TOML_KIND_OFFSET_DATE_TIME` | `1979-05-27T07:32:00-07:00` | All parts |
| `TOML_KIND_LOCAL_DATE_TIME` | `1979-05-27 07:32:00` | All parts but `offset_minutes` |
| `TOML_KIND_LOCAL_DATE` | `1979-05-27` | `year`, `month`, `day` |
| `TOML_KIND_LOCAL_TIME` | `07:32:00.5` | `hour`, `minute`, `second`, `nanosecond` |

The digits after the ninth digit of a fraction have no effect. The module has no functions that calculate with dates.

## Tests

The program `shmo_toml_test` examines the functions. The CMake test `toml_functions_pass` runs it.

The tests have these groups:

- A table of texts and their values, with each form of a key, of a value, and of a table
- A table of the places of keys and values
- A table of defects with their places, and with the place of the first key or table
- Tests of the deepest nesting, and of one level more
- Tests of each failure, and of the access functions with `TOML_VALUE_NONE`
- A test of many keys in one table and of many tables
- A test of a text that stops at each byte. The bytes after the text change, and the result must stay the same.
- A fuzzer test, which changes bytes of a correct text

Each correct parse also runs in arenas of different sizes. The exit status of the program is zero if all tests pass. If a test fails, the exit status is the position of that test in the table `TESTS`.
