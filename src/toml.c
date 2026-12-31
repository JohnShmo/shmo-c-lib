/**
 * @file
 * The TOML functions.
 *
 * One examination reads a text from its start to its end. It has two parts. The first part reads the grammar: lines,
 * keys, strings, and words. The second part puts the values into the tables, and finds a key or a table that is in
 * conflict with a different one. The second part needs the values, thus it does nothing if the examination only counts.
 *
 * `toml_parse_size` starts an examination that only counts. After that examination, `toml_parse` starts a second
 * one, which writes the values. `toml_parse_in_arena` starts one examination. The list of the values grows in the
 * arena.
 *
 * A table finds a key through buckets. Each value has room for the start of one bucket. Thus the list of the values is
 * also the table of the buckets, and the number of buckets grows with the number of values.
 *
 * The examination keeps the open arrays and inline tables in a stack on the C stack. It does not call itself. The
 * functions that read a document trust the document: the parse examined each string, each number, and each time of it.
 */

#include "shmo/toml.h"

#include "digit.h"
#include "escaped_text.h"
#include "float_text_separated.h"
#include "shmo/hash.h"
#include "shmo/utf8.h"
#include "string_check.h"
#include "utf8_sequence.h"

/* The largest number of adjacent quotation marks at the end of a multi-line string. Two of them are characters, and
 * three close the string. */
#define TOML_CLOSING_QUOTES_MAX 5

/* The bytes of the character U+FEFF in UTF-8. Many editors write them at the start of a file. */
static const string TOML_BYTE_ORDER_MARK = STRING_INITIALIZER("\xEF\xBB\xBF");

/* A part of the text. */
typedef struct toml_place {
    u32 start;
    u32 size;
} toml_place;

/* A defect, its place, and the place of the first key or table for a conflict. */
typedef struct toml_report {
    toml_defect defect;
    toml_place place;
    toml_place first;
} toml_report;

/* The use of a part of a key. */
typedef enum toml_use {
    /* The key of a value: `b` in `a.b = 1`. */
    TOML_USE_MEMBER,
    /* A part before the last part of the key of a value: `a` in `a.b = 1`. */
    TOML_USE_MEMBER_PATH,
    /* The last part of a header: `b` in `[a.b]`. */
    TOML_USE_TABLE,
    /* The last part of a header of an array: `b` in `[[a.b]]`. */
    TOML_USE_TABLE_ARRAY,
    /* A part before the last part of a header: `a` in `[a.b]`. */
    TOML_USE_HEADER_PATH
} toml_use;

/* The table or the array that receives the next value, and its level of nesting. */
typedef struct toml_target {
    u32 container;
    usize level;
} toml_target;

/* An open array or inline table. */
typedef struct toml_open_value {
    toml_target target;
    usize start;
    bool32 table;
} toml_open_value;

/* The examination of a text. If `values` is NULL, the examination only counts. */
typedef struct toml_parse_state {
    const u8* bytes;
    usize size;
    usize position;
    toml_value* values;
    /* The arena that gives the memory of each value, or NULL for values that have their memory. */
    arena* memory;
    usize count;
    usize bucket_count;
    /* The defect of the grammar. It ends the examination. */
    toml_report grammar;
    /* The conflict of two keys or tables. The examination then only counts, because the grammar can have a defect. */
    toml_report conflict;
} toml_parse_state;

static bool32 toml_fail(error_code code) {
    error_code_set(code);
    return FALSE;
}

static toml_document toml_document_fail(string text) {
    toml_document document;

    memory_zero(&document, sizeof(document));
    document.text = text;
    return document;
}

/* ---------------------------------------------------------------------------------------------
 * Strings and keys
 * ------------------------------------------------------------------------------------------ */

static bool32 toml_is_blank(u8 byte) { return (byte == ' ') || (byte == '\t'); }

/* Gives the number of bytes of the end of a line at a position, or zero. */
static usize toml_get_line_end_size(const u8* bytes, usize size, usize position) {
    if ((position < size) && (bytes[position] == '\n')) {
        return 1;
    }
    return (((position + 1) < size) && (bytes[position] == '\r') && (bytes[position + 1] == '\n')) ? 2 : 0;
}

/* Gives the number of digits of an escape sequence with a code point, or zero for a different letter. */
static usize toml_escape_get_digit_count(u8 letter) { return (letter == 'u') ? 4 : ((letter == 'U') ? 8 : 0); }

/* Reads the next character of a string with no escape sequences. Refer to `escaped_text_next`. */
static usize toml_literal_next(const u8* bytes, usize size, usize* position, u8* character) {
    if (bytes[*position] == '\r') {
        /* A string has a carriage return only at the end of a line. */
        *position += 1;
    }
    return escaped_text_next_plain(bytes, size, position, character);
}

/* Reads the next character of a string that can have escape sequences. Refer to `escaped_text_next`. */
static usize toml_basic_next(const u8* bytes, usize size, usize* position, u8* character) {
    usize at = *position;
    usize digit_count;

    if (bytes[at] != '\\') {
        return toml_literal_next(bytes, size, position, character);
    }
    character[0] = escaped_text_get_letter(bytes[at + 1]);
    if (character[0] != 0) {
        *position = at + 2;
        return 1;
    }
    digit_count = toml_escape_get_digit_count(bytes[at + 1]);
    if (digit_count != 0) {
        u32 code_point = escaped_text_get_code_point(bytes + at + 2, digit_count);

        *position = at + 2 + digit_count;
        return utf8_code_point_encode(memory_make_span(character, ESCAPED_TEXT_CHARACTER_SIZE_MAX), code_point).size;
    }
    /* The end of the line, and all white space after it, give no character. */
    at += 1;
    while ((at < size) && (toml_is_blank(bytes[at]) || (bytes[at] == '\r') || (bytes[at] == '\n'))) {
        at += 1;
    }
    *position = at;
    return 0;
}

/* Tells if a text starts with three quotation marks of one kind. */
static bool32 toml_is_multi_line(const u8* bytes, usize size) {
    return (size >= 3) && (bytes[1] == bytes[0]) && (bytes[2] == bytes[0]);
}

/* Gives the characters of a key or of a string from its bytes in the text. */
static escaped_text toml_get_characters(string source) {
    escaped_text text = {source, toml_literal_next};
    const u8* bytes = (const u8*)source.data;
    usize quotes = 1;
    usize start;

    if ((bytes[0] != '"') && (bytes[0] != '\'')) {
        return text;
    }
    if (bytes[0] == '"') {
        text.next = toml_basic_next;
    }
    start = 1;
    if (toml_is_multi_line(bytes, source.size)) {
        quotes = 3;
        start = 3 + toml_get_line_end_size(bytes, source.size, 3);
    }
    text.content = string_make(source.data + start, source.size - start - quotes);
    return text;
}

/* ---------------------------------------------------------------------------------------------
 * Numbers and times
 * ------------------------------------------------------------------------------------------ */

/* Gives the byte at a position of a word, or zero after its end. */
static u8 toml_word_get_byte(string word, usize position) {
    return (position < word.size) ? (u8)word.data[position] : (u8)0;
}

static bool32 toml_is_sign(u8 byte) { return (byte == '+') || (byte == '-'); }

/* Gives the base of an integer from its prefix, and the position of its first digit after the sign. */
static u32 toml_integer_get_base(string word, usize* start) {
    *start = 2;
    if (toml_word_get_byte(word, 0) == '0') {
        switch (toml_word_get_byte(word, 1)) {
            case 'x':
                return 16;
            case 'o':
                return 8;
            case 'b':
                return 2;
            default:
                break;
        }
    }
    *start = toml_is_sign(toml_word_get_byte(word, 0)) ? 1 : 0;
    return 10;
}

/* Gives the position after digits that can have one `_` between two of them, or zero if the digits are not correct. */
static usize toml_word_skip_digits(string word, usize position, u32 base) {
    for (;;) {
        if (digit_get_value(toml_word_get_byte(word, position)) >= base) {
            return 0;
        }
        while (digit_get_value(toml_word_get_byte(word, position)) < base) {
            position += 1;
        }
        if (toml_word_get_byte(word, position) != '_') {
            return position;
        }
        position += 1;
    }
}

/* Gives the kind of a number, or `TOML_KIND_NONE` for a word that is not a number. */
static toml_kind toml_number_examine(string word) {
    usize start;
    u32 base = toml_integer_get_base(word, &start);
    usize position = toml_word_skip_digits(word, start, base);

    if ((position == 0) || ((base == 10) && (word.data[start] == '0') && (position > (start + 1)))) {
        return TOML_KIND_NONE;
    }
    if (position == word.size) {
        return TOML_KIND_INTEGER;
    }
    if ((base == 10) && (word.data[position] == '.')) {
        position = toml_word_skip_digits(word, position + 1, base);
    }
    if ((base == 10) && (position != 0) && ((toml_word_get_byte(word, position) | 0x20) == 'e')) {
        position += toml_is_sign(toml_word_get_byte(word, position + 1)) ? 2 : 1;
        position = toml_word_skip_digits(word, position, base);
    }
    return (position == word.size) ? TOML_KIND_FLOAT : TOML_KIND_NONE;
}

/* Gives the value of an integer that has a correct form. Gives FALSE, and sets the error code, for one that an `i64`
 * cannot hold. */
static bool32 toml_integer_read(string word, i64* result) {
    char digits[STRING_NUMBER_SIZE_MAX];
    usize position;
    usize count = 0;
    u32 base = toml_integer_get_base(word, &position);

    if (word.data[0] == '-') {
        digits[0] = '-';
        count = 1;
    }
    while ((position < (word.size - 1)) && ((word.data[position] == '0') || (word.data[position] == '_'))) {
        position += 1;
    }
    for (; position < word.size; position += 1) {
        if (word.data[position] == '_') {
            continue;
        }
        if (count == sizeof(digits)) {
            return toml_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
        }
        digits[count] = word.data[position];
        count += 1;
    }
    return string_to_i64(string_make(digits, count), base, result);
}

static bool32 toml_float_read(string word, f64* result) {
    usize sign = (word.data[0] == '+') ? 1 : 0;
    string digits = string_make(word.data + sign, word.size - sign);
    float_text_value value;

    if (!float_text_decode_separated(digits, '_', FLOAT_TEXT_FORMAT_F64, &value)) {
        return FALSE;
    }
    if (value.too_large) {
        return toml_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    memory_copy(result, &value.bits, sizeof(*result));
    return TRUE;
}

static i32 toml_month_get_day_count(i32 year, i32 month) {
    static const u8 DAY_COUNTS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool32 leap = ((year % 4) == 0) && (((year % 100) != 0) || ((year % 400) == 0));

    return DAY_COUNTS[month - 1] + (((month == 2) && leap) ? 1 : 0);
}

/* Reads a number that has exactly `count` digits. Gives FALSE for other digits, and for a number that is not from
 * `low` to `high`. */
static bool32 toml_time_read_number(string word, usize* position, usize count, i32 low, i32 high, i32* result) {
    i32 number = 0;

    for (usize index = 0; index < count; index += 1) {
        u8 byte = toml_word_get_byte(word, *position);

        if (!digit_is_decimal(byte)) {
            return FALSE;
        }
        number = (number * 10) + (byte - '0');
        *position += 1;
    }
    *result = number;
    return (number >= low) && (number <= high);
}

static bool32 toml_time_skip_byte(string word, usize* position, u8 byte) {
    if (toml_word_get_byte(word, *position) != byte) {
        return FALSE;
    }
    *position += 1;
    return TRUE;
}

static bool32 toml_time_read_date(string word, usize* position, toml_time_parts* parts) {
    return toml_time_read_number(word, position, 4, 0, 9999, &parts->year) &&
           toml_time_skip_byte(word, position, '-') && toml_time_read_number(word, position, 2, 1, 12, &parts->month) &&
           toml_time_skip_byte(word, position, '-') &&
           toml_time_read_number(word, position, 2, 1, toml_month_get_day_count(parts->year, parts->month),
                                 &parts->day);
}

static bool32 toml_time_read_clock(string word, usize* position, toml_time_parts* parts) {
    i32 unit = 100000000;

    if (!toml_time_read_number(word, position, 2, 0, 23, &parts->hour) || !toml_time_skip_byte(word, position, ':') ||
        !toml_time_read_number(word, position, 2, 0, 59, &parts->minute) || !toml_time_skip_byte(word, position, ':') ||
        !toml_time_read_number(word, position, 2, 0, 60, &parts->second)) {
        return FALSE;
    }
    if (!toml_time_skip_byte(word, position, '.')) {
        return TRUE;
    }
    if (!digit_is_decimal(toml_word_get_byte(word, *position))) {
        return FALSE;
    }
    while (digit_is_decimal(toml_word_get_byte(word, *position))) {
        parts->nanosecond += unit * (word.data[*position] - '0');
        unit /= 10;
        *position += 1;
    }
    return TRUE;
}

/* Reads the offset of a time from UTC: the rest of the word. */
static bool32 toml_time_read_offset(string word, usize position, toml_time_parts* parts) {
    bool32 behind = toml_word_get_byte(word, position) == '-';
    i32 hours;
    i32 minutes;

    if ((toml_word_get_byte(word, position) | 0x20) == 'z') {
        return (position + 1) == word.size;
    }
    if (!toml_is_sign(toml_word_get_byte(word, position))) {
        return FALSE;
    }
    position += 1;
    if (!toml_time_read_number(word, &position, 2, 0, 23, &hours) || !toml_time_skip_byte(word, &position, ':') ||
        !toml_time_read_number(word, &position, 2, 0, 59, &minutes)) {
        return FALSE;
    }
    parts->offset_minutes = ((hours * 60) + minutes) * (behind ? -1 : 1);
    return position == word.size;
}

/* Tells if a word starts as a date does: four digits and a `-`. */
static bool32 toml_word_starts_date(string word) {
    for (usize index = 0; index < 4; index += 1) {
        if (!digit_is_decimal(toml_word_get_byte(word, index))) {
            return FALSE;
        }
    }
    return toml_word_get_byte(word, 4) == '-';
}

/* Reads a date, a time, or the two. Gives its kind, or `TOML_KIND_NONE` for a word that is not correct. */
static toml_kind toml_time_read(string word, toml_time_parts* parts) {
    bool32 date = toml_word_starts_date(word);
    usize position = 0;

    memory_zero(parts, sizeof(*parts));
    if (date) {
        if (!toml_time_read_date(word, &position, parts)) {
            return TOML_KIND_NONE;
        }
        if (position == word.size) {
            return TOML_KIND_LOCAL_DATE;
        }
        if ((word.data[position] != ' ') && ((word.data[position] | 0x20) != 't')) {
            return TOML_KIND_NONE;
        }
        position += 1;
    }
    if (!toml_time_read_clock(word, &position, parts)) {
        return TOML_KIND_NONE;
    }
    if (position == word.size) {
        return date ? TOML_KIND_LOCAL_DATE_TIME : TOML_KIND_LOCAL_TIME;
    }
    return (date && toml_time_read_offset(word, position, parts)) ? TOML_KIND_OFFSET_DATE_TIME : TOML_KIND_NONE;
}

/* Gives the kind of a value that is one word. For a word that is not a value, gives `TOML_KIND_NONE` and the defect. */
static toml_kind toml_word_examine(string word, toml_defect* defect) {
    usize sign = toml_is_sign((u8)word.data[0]) ? 1 : 0;
    string number = string_make(word.data + sign, word.size - sign);
    toml_kind kind;

    if (string_match(word, STRING_LITERAL("true"))) {
        return TOML_KIND_TRUE;
    }
    if (string_match(word, STRING_LITERAL("false"))) {
        return TOML_KIND_FALSE;
    }
    if (string_match(number, STRING_LITERAL("inf")) || string_match(number, STRING_LITERAL("nan"))) {
        return TOML_KIND_FLOAT;
    }
    if (!digit_is_decimal(toml_word_get_byte(number, 0))) {
        /* A sign or a point tells that the person wants a number. */
        *defect = ((sign != 0) || (word.data[0] == '.')) ? TOML_DEFECT_NUMBER_INVALID : TOML_DEFECT_VALUE_INVALID;
        return TOML_KIND_NONE;
    }
    if (toml_word_starts_date(word) || (string_find(word, STRING_LITERAL(":")) != STRING_INDEX_NONE)) {
        toml_time_parts parts;

        *defect = TOML_DEFECT_TIME_INVALID;
        return toml_time_read(word, &parts);
    }
    *defect = TOML_DEFECT_NUMBER_INVALID;
    kind = toml_number_examine(word);
    if (kind == TOML_KIND_INTEGER) {
        error_code code = error_code_get();
        i64 value;

        if (!toml_integer_read(word, &value)) {
            error_code_set(code);
            *defect = TOML_DEFECT_INTEGER_OUT_OF_RANGE;
            return TOML_KIND_NONE;
        }
    }
    return kind;
}

/* ---------------------------------------------------------------------------------------------
 * The tables
 * ------------------------------------------------------------------------------------------ */

/*
 * Gives the conflict of a part of a key with the value that the table has for it. Gives `TOML_DEFECT_NONE` if
 * there is no conflict.
 */
static toml_defect toml_use_examine(toml_use use, toml_kind kind, toml_form form) {
    bool32 array = kind == TOML_KIND_ARRAY;
    bool32 scalar = !array && (kind != TOML_KIND_TABLE);

    switch (use) {
        case TOML_USE_MEMBER:
            return TOML_DEFECT_KEY_REPEATED;
        case TOML_USE_MEMBER_PATH:
            if (scalar || (array && (form == TOML_FORM_INLINE))) {
                return TOML_DEFECT_KEY_NOT_TABLE;
            }
            /* The lines after a header add only to tables that have no header of their own. */
            return ((form == TOML_FORM_DOTTED) || (form == TOML_FORM_IMPLICIT)) ? TOML_DEFECT_NONE
                                                                                : TOML_DEFECT_TABLE_CLOSED;
        case TOML_USE_TABLE:
            if (scalar) {
                return TOML_DEFECT_KEY_REPEATED;
            }
            return (form == TOML_FORM_IMPLICIT) ? TOML_DEFECT_NONE : TOML_DEFECT_TABLE_REPEATED;
        case TOML_USE_TABLE_ARRAY:
            if (scalar) {
                return TOML_DEFECT_KEY_REPEATED;
            }
            if (!array) {
                return TOML_DEFECT_TABLE_REPEATED;
            }
            return (form == TOML_FORM_INLINE) ? TOML_DEFECT_TABLE_CLOSED : TOML_DEFECT_NONE;
        case TOML_USE_HEADER_PATH:
        default:
            if (scalar) {
                return TOML_DEFECT_KEY_NOT_TABLE;
            }
            return (form == TOML_FORM_INLINE) ? TOML_DEFECT_TABLE_CLOSED : TOML_DEFECT_NONE;
    }
}

/* Gives the hash value of a key of a table from the hash value of its characters. */
static u32 toml_key_get_hash(u32 table, u64 characters) {
    u64 hash = hash_add_u64(characters, table);

    return (u32)(hash ^ (hash >> 32));
}

/* Finds a key of a table. The number of buckets is a power of two. */
static u32 toml_table_find_key(const u8* bytes, const toml_value* values, usize bucket_count, u32 table, u32 hash,
                               escaped_text name) {
    u32 key = values[hash & (bucket_count - 1)].bucket;

    while (key != TOML_VALUE_NONE) {
        const toml_value* item = &values[key];

        if ((item->hash == hash) && (item->parent == table) &&
            escaped_text_match(toml_get_characters(string_make((const char*)bytes + item->start, item->size)), name)) {
            return key;
        }
        key = item->bucket_next;
    }
    return TOML_VALUE_NONE;
}

static void toml_bucket_add_key(toml_value* values, usize bucket_count, u32 key) {
    toml_value* bucket = &values[values[key].hash & (bucket_count - 1)];

    values[key].bucket_next = bucket->bucket;
    bucket->bucket = key;
}

/* Gives each bucket about one key at most. The number of buckets doubles, thus the work for all keys is linear. */
static void toml_buckets_grow(toml_parse_state* parse) {
    if (parse->count < (2 * parse->bucket_count)) {
        return;
    }
    while (parse->count >= (2 * parse->bucket_count)) {
        parse->bucket_count *= 2;
    }
    for (usize index = 0; index < parse->count; index += 1) {
        parse->values[index].bucket = TOML_VALUE_NONE;
    }
    for (usize index = 0; index < parse->count; index += 1) {
        if (parse->values[index].kind == TOML_KIND_KEY) {
            toml_bucket_add_key(parse->values, parse->bucket_count, (u32)index);
        }
    }
}

/*
 * Adds a value at the end of the list, as the last child of a container. Gives its index. If the arena is full, the
 * examination then only counts: the text can still have a defect.
 */
static u32 toml_value_add(toml_parse_state* parse, u32 container, toml_kind kind, toml_form form, toml_place place) {
    u32 index = (u32)parse->count;
    toml_value* value;

    /* The size of a value is a multiple of its alignment, thus the values are adjacent. */
    if ((parse->memory != NULL) &&
        (arena_allocate_uninitialized(parse->memory, sizeof(toml_value), COMPILER_ALIGN_OF(toml_value)) == NULL)) {
        parse->memory = NULL;
        parse->values = NULL;
    }
    parse->count += 1;
    if (parse->values == NULL) {
        return index;
    }
    value = &parse->values[index];
    value->start = place.start;
    value->size = place.size;
    value->parent = container;
    value->next = TOML_VALUE_NONE;
    value->first = TOML_VALUE_NONE;
    value->last = TOML_VALUE_NONE;
    value->count = 0;
    value->hash = 0;
    value->bucket = TOML_VALUE_NONE;
    value->bucket_next = TOML_VALUE_NONE;
    value->kind = (u8)kind;
    value->form = (u8)form;
    if (container != TOML_VALUE_NONE) {
        toml_value* parent = &parse->values[container];

        if (parent->last == TOML_VALUE_NONE) {
            parent->first = index;
        } else {
            parse->values[parent->last].next = index;
        }
        parent->last = index;
        /* A table counts its keys, and not their values. */
        parent->count += ((parent->kind == TOML_KIND_ARRAY) || (kind == TOML_KIND_KEY)) ? 1u : 0u;
    }
    return index;
}

static string toml_place_get_text(const toml_parse_state* parse, toml_place place) {
    return string_make((const char*)parse->bytes + place.start, place.size);
}

/* Records the conflict of a place with a key of the document. The document then has no values. */
static void toml_conflict_set(toml_parse_state* parse, toml_defect defect, toml_place place, u32 key) {
    /* A table from a header has the place of the header. Each other value is easier to find by its key. */
    const toml_value* first = &parse->values[(parse->values[key + 1].form == TOML_FORM_HEADER) ? (key + 1) : key];

    parse->conflict.defect = defect;
    parse->conflict.place = place;
    parse->conflict.first.start = first->start;
    parse->conflict.first.size = first->size;
    parse->values = NULL;
    parse->memory = NULL;
}

/*
 * Finds the value for a part of a key in a table, or adds the key. The value of a new key is the next value that the
 * caller adds. `place` is the place of a conflict. Gives `TOML_VALUE_NONE` for a new key, and also if the examination
 * only counts.
 */
static u32 toml_table_use_key(toml_parse_state* parse, u32 table, toml_place part, toml_use use, toml_place place) {
    escaped_text name = toml_get_characters(toml_place_get_text(parse, part));
    u64 characters = HASH_START;
    usize position = 0;
    toml_defect defect;
    u32 hash;
    u32 key;

    if (parse->values == NULL) {
        toml_value_add(parse, table, TOML_KIND_KEY, TOML_FORM_NONE, part);
        return TOML_VALUE_NONE;
    }
    while (position < name.content.size) {
        u8 character[ESCAPED_TEXT_CHARACTER_SIZE_MAX];
        usize size = name.next((const u8*)name.content.data, name.content.size, &position, character);

        characters = hash_add_bytes(characters, character, size);
    }
    hash = toml_key_get_hash(table, characters);
    key = toml_table_find_key(parse->bytes, parse->values, parse->bucket_count, table, hash, name);
    if (key == TOML_VALUE_NONE) {
        key = toml_value_add(parse, table, TOML_KIND_KEY, TOML_FORM_NONE, part);
        if (parse->values != NULL) {
            parse->values[key].hash = hash;
            toml_bucket_add_key(parse->values, parse->bucket_count, key);
            toml_buckets_grow(parse);
        }
        return TOML_VALUE_NONE;
    }
    defect = toml_use_examine(use, (toml_kind)parse->values[key + 1].kind, (toml_form)parse->values[key + 1].form);
    if (defect != TOML_DEFECT_NONE) {
        toml_conflict_set(parse, defect, place, key);
        return TOML_VALUE_NONE;
    }
    return key + 1;
}

/* Gives the table that a part before the last part of a key names. Adds the table if it is new. */
static u32 toml_table_enter(toml_parse_state* parse, u32 table, toml_place part, toml_use use) {
    toml_form form = (use == TOML_USE_MEMBER_PATH) ? TOML_FORM_DOTTED : TOML_FORM_IMPLICIT;
    u32 value = toml_table_use_key(parse, table, part, use, part);

    if (value == TOML_VALUE_NONE) {
        return toml_value_add(parse, table, TOML_KIND_TABLE, form, part);
    }
    if (parse->values[value].kind == TOML_KIND_ARRAY) {
        return parse->values[value].last;
    }
    if (use == TOML_USE_MEMBER_PATH) {
        parse->values[value].form = (u8)TOML_FORM_DOTTED;
    }
    return value;
}

/* Gives the table that a header defines: a new table, or a table that only the headers of its members named. */
static u32 toml_table_define(toml_parse_state* parse, u32 table, toml_place part, toml_use use, toml_place header) {
    u32 value = toml_table_use_key(parse, table, part, use, header);

    if (use == TOML_USE_TABLE_ARRAY) {
        if (value == TOML_VALUE_NONE) {
            value = toml_value_add(parse, table, TOML_KIND_ARRAY, TOML_FORM_HEADER, header);
        }
        return toml_value_add(parse, value, TOML_KIND_TABLE, TOML_FORM_HEADER, header);
    }
    if (value == TOML_VALUE_NONE) {
        return toml_value_add(parse, table, TOML_KIND_TABLE, TOML_FORM_HEADER, header);
    }
    parse->values[value].form = (u8)TOML_FORM_HEADER;
    parse->values[value].start = header.start;
    parse->values[value].size = header.size;
    return value;
}

/* ---------------------------------------------------------------------------------------------
 * The grammar
 * ------------------------------------------------------------------------------------------ */

static toml_place toml_place_make(usize start, usize end) {
    toml_place place;

    place.start = (u32)start;
    place.size = (u32)(end - start);
    return place;
}

/* Records the defect of the grammar. Gives FALSE. */
static bool32 toml_set_defect(toml_parse_state* parse, toml_defect defect, usize start, usize end) {
    parse->grammar.defect = defect;
    parse->grammar.place = toml_place_make(start, end);
    return FALSE;
}

/* Gives the byte at the position, or zero at the end of the text. */
static u8 toml_get_byte(const toml_parse_state* parse) {
    return (parse->position < parse->size) ? parse->bytes[parse->position] : (u8)0;
}

static usize toml_line_end_at(const toml_parse_state* parse) {
    return toml_get_line_end_size(parse->bytes, parse->size, parse->position);
}

/* Moves after one character. A control character and incorrect UTF-8 are defects at each place of a text. */
static bool32 toml_character_skip(toml_parse_state* parse) {
    usize start = parse->position;
    u8 byte = parse->bytes[start];
    usize size = 1;

    if (((byte < 0x20u) && (byte != '\t')) || (byte == 0x7Fu)) {
        return toml_set_defect(parse, TOML_DEFECT_CONTROL_CHARACTER, start, start + 1);
    }
    if (byte >= 0x80u) {
        size = utf8_sequence_size(parse->bytes + start, parse->size - start);
        if (size == 0) {
            return toml_set_defect(parse, TOML_DEFECT_UTF8_INVALID, start, start + 1);
        }
    }
    parse->position += size;
    return TRUE;
}

/* Records the defect of a character that cannot be at the position. Gives FALSE. */
static bool32 toml_character_refuse(toml_parse_state* parse, toml_defect defect) {
    usize start = parse->position;
    usize line_end = toml_line_end_at(parse);

    if (start == parse->size) {
        return toml_set_defect(parse, TOML_DEFECT_END_UNEXPECTED, start, start);
    }
    if (line_end != 0) {
        return toml_set_defect(parse, defect, start, start + line_end);
    }
    return toml_character_skip(parse) && toml_set_defect(parse, defect, start, parse->position);
}

static void toml_blanks_skip(toml_parse_state* parse) {
    while (toml_is_blank(toml_get_byte(parse))) {
        parse->position += 1;
    }
}

/* Moves after spaces and after a comment, up to the end of the line. */
static bool32 toml_line_rest_skip(toml_parse_state* parse) {
    toml_blanks_skip(parse);
    if (toml_get_byte(parse) != '#') {
        return TRUE;
    }
    while ((parse->position < parse->size) && (toml_line_end_at(parse) == 0)) {
        if (!toml_character_skip(parse)) {
            return FALSE;
        }
    }
    return TRUE;
}

/* Moves to the next byte that is not in white space and not in a comment, also on a different line. */
static bool32 toml_lines_skip(toml_parse_state* parse) {
    for (;;) {
        usize line_end;

        if (!toml_line_rest_skip(parse)) {
            return FALSE;
        }
        line_end = toml_line_end_at(parse);
        if (line_end == 0) {
            return TRUE;
        }
        parse->position += line_end;
    }
}

/* Moves after the escape sequence at the position. */
static bool32 toml_escape_skip(toml_parse_state* parse, bool32 multi_line) {
    const u8* bytes = parse->bytes;
    usize start = parse->position;
    usize digits = start + 2;
    u8 letter;
    usize digit_count;

    parse->position += 1;
    if (multi_line) {
        toml_blanks_skip(parse);
        if (toml_line_end_at(parse) != 0) {
            return TRUE;
        }
        parse->position = start + 1;
    }
    letter = toml_get_byte(parse);
    digit_count = toml_escape_get_digit_count(letter);
    if (digit_count != 0) {
        usize count = escaped_text_count_digits(bytes, parse->size, digits, digit_count);
        u32 code_point = escaped_text_get_code_point(bytes + digits, count);

        if ((count < digit_count) || (code_point > 0x10FFFFu) || ((code_point >= 0xD800u) && (code_point <= 0xDFFFu))) {
            return toml_set_defect(parse, TOML_DEFECT_ESCAPE_INVALID, start, digits + count);
        }
    } else if (escaped_text_get_letter(letter) == 0) {
        if ((parse->position == parse->size) || (toml_line_end_at(parse) != 0)) {
            /* The string has no end. Its scan finds this. */
            return TRUE;
        }
        return toml_character_skip(parse) && toml_set_defect(parse, TOML_DEFECT_ESCAPE_INVALID, start, parse->position);
    }
    parse->position = digits + digit_count;
    return TRUE;
}

/* Moves after the string at the position. A key is a string of one line. */
static bool32 toml_string_skip(toml_parse_state* parse, bool32 key) {
    usize start = parse->position;
    u8 quote = parse->bytes[start];
    bool32 multi_line = !key && toml_is_multi_line(parse->bytes + start, parse->size - start);

    parse->position += multi_line ? 3 : 1;
    while (parse->position < parse->size) {
        u8 byte = parse->bytes[parse->position];
        usize line_end = toml_line_end_at(parse);

        if (byte == quote) {
            usize count = 0;

            if (!multi_line) {
                parse->position += 1;
                return TRUE;
            }
            while ((count < TOML_CLOSING_QUOTES_MAX) && (toml_get_byte(parse) == quote)) {
                parse->position += 1;
                count += 1;
            }
            if (count >= 3) {
                return TRUE;
            }
        } else if (line_end != 0) {
            if (!multi_line) {
                break;
            }
            parse->position += line_end;
        } else if ((byte == '\\') && (quote == '"')) {
            if (!toml_escape_skip(parse, multi_line)) {
                return FALSE;
            }
        } else if (!toml_character_skip(parse)) {
            return FALSE;
        }
    }
    /* The place of a multi-line string that has no end is only its start: its end can be far away. */
    return toml_set_defect(parse, TOML_DEFECT_STRING_NOT_CLOSED, start, multi_line ? (start + 3) : parse->position);
}

static bool32 toml_is_bare_key(u8 byte) {
    return (digit_get_value(byte) != DIGIT_VALUE_NONE) || (byte == '_') || (byte == '-');
}

/* Reads one part of a key. */
static bool32 toml_key_part_scan(toml_parse_state* parse, toml_place* part) {
    usize start = parse->position;
    u8 byte = toml_get_byte(parse);

    if ((byte == '"') || (byte == '\'')) {
        if (!toml_string_skip(parse, TRUE)) {
            return FALSE;
        }
    } else {
        while (toml_is_bare_key(toml_get_byte(parse))) {
            parse->position += 1;
        }
        if (parse->position == start) {
            return toml_character_refuse(parse, TOML_DEFECT_KEY_MISSING);
        }
    }
    *part = toml_place_make(start, parse->position);
    return TRUE;
}

/*
 * Reads a key, and moves to the first byte after it that is not white space. The target starts as the table of the key.
 * It becomes the table that the parts before the last part name. Gives the last part.
 */
static bool32 toml_key_scan(toml_parse_state* parse, toml_use path_use, toml_target* target, toml_place* last) {
    for (;;) {
        if (!toml_key_part_scan(parse, last)) {
            return FALSE;
        }
        toml_blanks_skip(parse);
        if (toml_get_byte(parse) != '.') {
            return TRUE;
        }
        if (target->level == TOML_NESTING_MAX) {
            return toml_set_defect(parse, TOML_DEFECT_NESTING_TOO_DEEP, last->start, last->start + last->size);
        }
        target->container = toml_table_enter(parse, target->container, *last, path_use);
        target->level += 1;
        parse->position += 1;
        toml_blanks_skip(parse);
    }
}

/* Reads the key of a member and its `=`, and moves to the value. The target becomes the table of the value. */
static bool32 toml_member_scan(toml_parse_state* parse, toml_target* target) {
    usize start = parse->position;
    usize equals;
    toml_place last;
    u8 byte;

    if (!toml_key_scan(parse, TOML_USE_MEMBER_PATH, target, &last)) {
        return FALSE;
    }
    if (toml_get_byte(parse) != '=') {
        return toml_set_defect(parse, TOML_DEFECT_EQUALS_MISSING, start, (usize)last.start + last.size);
    }
    (void)toml_table_use_key(parse, target->container, last, TOML_USE_MEMBER, last);
    equals = parse->position;
    parse->position += 1;
    toml_blanks_skip(parse);
    byte = toml_get_byte(parse);
    if ((parse->position == parse->size) || (toml_line_end_at(parse) != 0) || (byte == '#') || (byte == ',') ||
        (byte == '}')) {
        return toml_set_defect(parse, TOML_DEFECT_VALUE_MISSING, equals, equals + 1);
    }
    return TRUE;
}

static bool32 toml_is_word(u8 byte) {
    return toml_is_bare_key(byte) || (byte == '+') || (byte == '.') || (byte == ':');
}

/* Reads a value that is not an array and not an inline table. */
static bool32 toml_scalar_scan(toml_parse_state* parse, u32 container) {
    usize start = parse->position;
    u8 byte = toml_get_byte(parse);
    toml_kind kind = TOML_KIND_STRING;

    if ((byte == '"') || (byte == '\'')) {
        if (!toml_string_skip(parse, FALSE)) {
            return FALSE;
        }
    } else {
        toml_defect defect = TOML_DEFECT_NONE;

        while (toml_is_word(toml_get_byte(parse))) {
            parse->position += 1;
        }
        if (parse->position == start) {
            return toml_character_refuse(parse, TOML_DEFECT_CHARACTER_UNEXPECTED);
        }
        /* One space can divide a date from its time. */
        if (((parse->position - start) == 10) && ((parse->position + 1) < parse->size) &&
            (toml_get_byte(parse) == ' ') && digit_is_decimal(parse->bytes[parse->position + 1]) &&
            toml_word_starts_date(toml_place_get_text(parse, toml_place_make(start, parse->position)))) {
            parse->position += 1;
            while (toml_is_word(toml_get_byte(parse))) {
                parse->position += 1;
            }
        }
        kind = toml_word_examine(toml_place_get_text(parse, toml_place_make(start, parse->position)), &defect);
        if (kind == TOML_KIND_NONE) {
            return toml_set_defect(parse, defect, start, parse->position);
        }
    }
    toml_value_add(parse, container, kind, TOML_FORM_NONE, toml_place_make(start, parse->position));
    return TRUE;
}

/* Reads a value, with all values in it. */
static bool32 toml_value_scan(toml_parse_state* parse, toml_target target) {
    toml_open_value stack[TOML_NESTING_MAX];
    usize depth = 0;

    for (;;) {
        u8 byte = toml_get_byte(parse);
        bool32 first = (byte == '[') || (byte == '{');

        if (first) {
            toml_open_value* open = &stack[depth];
            toml_place place = toml_place_make(parse->position, parse->position + 1);

            if (target.level == TOML_NESTING_MAX) {
                return toml_set_defect(parse, TOML_DEFECT_NESTING_TOO_DEEP, place.start, place.start + 1u);
            }
            open->table = byte == '{';
            open->start = parse->position;
            open->target.container = toml_value_add(
                parse, target.container, open->table ? TOML_KIND_TABLE : TOML_KIND_ARRAY, TOML_FORM_INLINE, place);
            open->target.level = target.level + 1;
            depth += 1;
            parse->position += 1;
        } else if (!toml_scalar_scan(parse, target.container)) {
            return FALSE;
        }

        /* Closes each level that ends here, and moves to the next value. */
        for (;;) {
            toml_open_value* open;
            u8 close;

            if (depth == 0) {
                return TRUE;
            }
            open = &stack[depth - 1];
            close = open->table ? (u8)'}' : (u8)']';
            /* An inline table is on one line, and it has no comma before its end. */
            if (open->table) {
                toml_blanks_skip(parse);
            } else if (!toml_lines_skip(parse)) {
                return FALSE;
            }
            if (!first && (toml_get_byte(parse) == ',')) {
                parse->position += 1;
                first = TRUE;
                if (open->table) {
                    toml_blanks_skip(parse);
                    break;
                }
                continue;
            }
            if (toml_get_byte(parse) == close) {
                parse->position += 1;
                depth -= 1;
                first = FALSE;
                if (parse->values != NULL) {
                    parse->values[open->target.container].size = (u32)(parse->position - open->start);
                }
                continue;
            }
            if (!first) {
                return toml_character_refuse(parse, TOML_DEFECT_CHARACTER_UNEXPECTED);
            }
            break;
        }
        target = stack[depth - 1].target;
        if (stack[depth - 1].table && !toml_member_scan(parse, &target)) {
            return FALSE;
        }
    }
}

/* Reads a header. Gives the table for the lines after it. */
static bool32 toml_header_scan(toml_parse_state* parse, toml_target* target) {
    usize start = parse->position;
    usize brackets = (((start + 1) < parse->size) && (parse->bytes[start + 1] == '[')) ? 2 : 1;
    toml_place last;

    target->container = 0;
    target->level = 1;
    parse->position += brackets;
    toml_blanks_skip(parse);
    if (!toml_key_scan(parse, TOML_USE_HEADER_PATH, target, &last)) {
        return FALSE;
    }
    for (usize index = 0; index < brackets; index += 1) {
        if (toml_get_byte(parse) != ']') {
            return toml_character_refuse(parse, TOML_DEFECT_CHARACTER_UNEXPECTED);
        }
        parse->position += 1;
    }
    if (target->level == TOML_NESTING_MAX) {
        return toml_set_defect(parse, TOML_DEFECT_NESTING_TOO_DEEP, last.start, (usize)last.start + last.size);
    }
    target->container =
        toml_table_define(parse, target->container, last, (brackets == 2) ? TOML_USE_TABLE_ARRAY : TOML_USE_TABLE,
                          toml_place_make(start, parse->position));
    target->level += 1;
    return TRUE;
}

/* Examines a text. Records the defect of the grammar and the conflict, or counts and writes each value. */
static void toml_examine(toml_parse_state* parse) {
    toml_target table = {0, 1};

    parse->position = 0;
    parse->count = 0;
    parse->bucket_count = 1;
    toml_value_add(parse, TOML_VALUE_NONE, TOML_KIND_TABLE, TOML_FORM_HEADER, toml_place_make(0, parse->size));
    if ((parse->size >= TOML_BYTE_ORDER_MARK.size) &&
        memory_match(parse->bytes, TOML_BYTE_ORDER_MARK.data, TOML_BYTE_ORDER_MARK.size)) {
        parse->position = TOML_BYTE_ORDER_MARK.size;
    }
    for (;;) {
        if (!toml_lines_skip(parse) || (parse->position == parse->size)) {
            return;
        }
        if (toml_get_byte(parse) == '[') {
            if (!toml_header_scan(parse, &table)) {
                return;
            }
        } else {
            toml_target target = table;

            if (!toml_member_scan(parse, &target) || !toml_value_scan(parse, target)) {
                return;
            }
        }
        if (!toml_line_rest_skip(parse)) {
            return;
        }
        if ((parse->position < parse->size) && (toml_line_end_at(parse) == 0)) {
            toml_character_refuse(parse, TOML_DEFECT_LINE_END_MISSING);
            return;
        }
    }
}

/* ---------------------------------------------------------------------------------------------
 * The parse
 * ------------------------------------------------------------------------------------------ */

/* Examines the text argument, and prepares an examination that only counts. */
static bool32 toml_parse_prepare(toml_parse_state* parse, string text) {
    memory_zero(parse, sizeof(*parse));
    parse->bytes = (const u8*)text.data;
    parse->size = text.size;
    return string_positions_check(text);
}

/* Examines the text without memory for the values. Gives the size of the destination. */
static usize toml_measure(toml_parse_state* parse, string text) {
    if (!toml_parse_prepare(parse, text)) {
        return TOML_SIZE_INVALID;
    }
    toml_examine(parse);
    if (parse->grammar.defect != TOML_DEFECT_NONE) {
        return 0;
    }
    if (parse->count > ((USIZE_MAX - 1) / sizeof(toml_value))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return TOML_SIZE_INVALID;
    }
    return parse->count * sizeof(toml_value);
}

/* Makes the document of a text from its examination. `values` is the start of the list. */
static toml_document toml_document_make(const toml_parse_state* parse, string text, const toml_value* values) {
    const toml_report* report = (parse->grammar.defect != TOML_DEFECT_NONE) ? &parse->grammar : &parse->conflict;
    bool32 correct = report->defect == TOML_DEFECT_NONE;
    toml_document document;

    document.text = text;
    document.values = toml_value_list_make(values, correct ? parse->count : 0);
    document.bucket_count = correct ? (u32)parse->bucket_count : 0;
    document.defect = report->defect;
    document.defect_position = report->place.start;
    document.defect_size = report->place.size;
    document.first_position = report->first.start;
    document.first_size = report->first.size;
    return document;
}

usize toml_parse_size(string text) {
    toml_parse_state parse;

    return toml_measure(&parse, text);
}

toml_document toml_parse(span destination, string text) {
    toml_parse_state parse;
    usize size = toml_measure(&parse, text);

    if ((size == TOML_SIZE_INVALID) || !string_result_check(destination, size, COMPILER_ALIGN_OF(toml_value), text)) {
        return toml_document_fail(text);
    }
    if (parse.grammar.defect == TOML_DEFECT_NONE) {
        parse.values = (toml_value*)destination.data;
        toml_examine(&parse);
    }
    return toml_document_make(&parse, text, (const toml_value*)destination.data);
}

toml_document toml_parse_in_arena(arena* memory, string text) {
    error_code code = error_code_get();
    toml_document document;
    toml_parse_state parse;
    toml_value* values;
    usize mark = (memory != NULL) ? arena_get_mark(memory) : 0;

    if (!toml_parse_prepare(&parse, text) || !string_arena_check(memory, text)) {
        return toml_document_fail(text);
    }
    values = (toml_value*)arena_allocate_uninitialized(memory, 0, COMPILER_ALIGN_OF(toml_value));
    if (values == NULL) {
        return toml_document_fail(text);
    }
    parse.values = values;
    parse.memory = memory;
    toml_examine(&parse);
    document = toml_document_make(&parse, text, values);
    if (document.defect != TOML_DEFECT_NONE) {
        /* A text that has a defect has no values. A full arena is then not a failure. */
        arena_reset(memory, mark);
    } else if (parse.values == NULL) {
        arena_reset(memory, mark);
        return toml_document_fail(text);
    }
    error_code_set(code);
    return document;
}

/* ---------------------------------------------------------------------------------------------
 * Access to the values
 * ------------------------------------------------------------------------------------------ */

static const toml_value* toml_value_at(toml_document document, u32 value) {
    ASSERT((document.values.data != NULL) && (value < document.values.size));
    return &document.values.data[value];
}

toml_kind toml_get_kind(toml_document document, u32 value) {
    return (value == TOML_VALUE_NONE) ? TOML_KIND_NONE : (toml_kind)toml_value_at(document, value)->kind;
}

u32 toml_child_first(toml_document document, u32 value) {
    return (value == TOML_VALUE_NONE) ? TOML_VALUE_NONE : toml_value_at(document, value)->first;
}

u32 toml_child_next(toml_document document, u32 value) {
    return (value == TOML_VALUE_NONE) ? TOML_VALUE_NONE : toml_value_at(document, value)->next;
}

u32 toml_find_member(toml_document document, u32 table, string name) {
    escaped_text text = {name, escaped_text_next_plain};
    u32 key;

    ASSERT(string_is_valid(name));
    if (toml_get_kind(document, table) != TOML_KIND_TABLE) {
        return TOML_VALUE_NONE;
    }
    key = toml_table_find_key((const u8*)document.text.data, document.values.data, document.bucket_count, table,
                              toml_key_get_hash(table, hash_string(name)), text);
    return (key == TOML_VALUE_NONE) ? TOML_VALUE_NONE : (key + 1);
}

u32 toml_get_key(toml_document document, u32 value) {
    if ((toml_get_kind(document, value) == TOML_KIND_KEY) ||
        (toml_get_kind(document, (value == TOML_VALUE_NONE) ? value : toml_value_at(document, value)->parent) !=
         TOML_KIND_TABLE)) {
        return TOML_VALUE_NONE;
    }
    return value - 1;
}

string toml_get_text(toml_document document, u32 value) {
    const toml_value* item;

    if (value == TOML_VALUE_NONE) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    item = toml_value_at(document, value);
    return string_make(document.text.data + item->start, item->size);
}

/* Gives the characters of a string value or of a key. The data is `NULL` for a different value. */
static escaped_text toml_string_get_characters(toml_document document, u32 value) {
    escaped_text none = {{NULL, 0}, escaped_text_next_plain};
    toml_kind kind = toml_get_kind(document, value);

    if ((kind != TOML_KIND_STRING) && (kind != TOML_KIND_KEY)) {
        return none;
    }
    return toml_get_characters(toml_get_text(document, value));
}

bool32 toml_string_match(toml_document document, u32 value, string expected) {
    escaped_text text = toml_string_get_characters(document, value);
    escaped_text other = {expected, escaped_text_next_plain};

    ASSERT(string_is_valid(expected));
    return (text.content.data != NULL) && escaped_text_match(text, other);
}

usize toml_string_decode_size(toml_document document, u32 value) {
    return escaped_text_decode_size(toml_string_get_characters(document, value));
}

string toml_string_decode(span destination, toml_document document, u32 value) {
    return escaped_text_decode(destination, toml_string_get_characters(document, value));
}

string toml_string_decode_in_arena(arena* memory, toml_document document, u32 value) {
    return escaped_text_decode_in_arena(memory, toml_string_get_characters(document, value));
}

bool32 toml_number_to_i64(toml_document document, u32 value, i64* result) {
    if ((result == NULL) || (toml_get_kind(document, value) != TOML_KIND_INTEGER)) {
        return toml_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    return toml_integer_read(toml_get_text(document, value), result);
}

bool32 toml_number_to_f64(toml_document document, u32 value, f64* result) {
    i64 integer;

    if ((result != NULL) && (toml_get_kind(document, value) == TOML_KIND_FLOAT)) {
        return toml_float_read(toml_get_text(document, value), result);
    }
    if ((result == NULL) || !toml_number_to_i64(document, value, &integer)) {
        return toml_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    *result = (f64)integer;
    return TRUE;
}

bool32 toml_time_to_parts(toml_document document, u32 value, toml_time_parts* result) {
    switch (toml_get_kind(document, value)) {
        case TOML_KIND_OFFSET_DATE_TIME:
        case TOML_KIND_LOCAL_DATE_TIME:
        case TOML_KIND_LOCAL_DATE:
        case TOML_KIND_LOCAL_TIME:
            if (result == NULL) {
                return toml_fail(ERROR_CODE_ARGUMENT_INVALID);
            }
            (void)toml_time_read(toml_get_text(document, value), result);
            return TRUE;
        case TOML_KIND_NONE:
        case TOML_KIND_KEY:
        case TOML_KIND_FALSE:
        case TOML_KIND_TRUE:
        case TOML_KIND_INTEGER:
        case TOML_KIND_FLOAT:
        case TOML_KIND_STRING:
        case TOML_KIND_ARRAY:
        case TOML_KIND_TABLE:
        default:
            return toml_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
}
