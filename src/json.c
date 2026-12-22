/**
 * @file
 * The JSON functions.
 *
 * One function examines a text. The function `json_parse_size` starts it one time to find the
 * defect and to count the values. Then `json_parse` starts it a second time to write the values.
 * Thus the two functions calculate the size with the same code. `json_parse_in_arena` starts it one time: the list of
 * the values grows in the arena. The examination keeps the open arrays and
 * objects in a stack on the C stack. It does not call itself.
 *
 * The functions that read a document trust the document: `json_parse` examined each string and
 * each number of it.
 */

#include "shmo/json.h"

/* The bytes of the character U+FFFD in UTF-8. */
static const u8 JSON_REPLACEMENT[] = {0xEFu, 0xBFu, 0xBDu};

/* The largest number of decimal digits of a `u64`. */
#define JSON_U64_DIGITS_MAX 20

/*
 * The exponent of a number stops its count at this magnitude. A larger exponent gives the same result. A text has
 * fewer digits than this number. Thus the value is then zero, or it is not an integer of 64 bits.
 */
#define JSON_EXPONENT_LIMIT ((i64)10000000000)

/* The part of the grammar that comes next. */
typedef enum json_state {
    /* A value must come. */
    JSON_STATE_VALUE,
    /* After `[`: a value or `]`. */
    JSON_STATE_ITEM_FIRST,
    /* After an item: `,` or `]`. */
    JSON_STATE_ITEM_AFTER,
    /* After `{`: a name or `}`. */
    JSON_STATE_NAME_FIRST,
    /* After a `,` in an object: a name. */
    JSON_STATE_NAME,
    /* After a name: `:`. */
    JSON_STATE_COLON,
    /* After the value of a member: `,` or `}`. */
    JSON_STATE_MEMBER_AFTER,
    /* After the root value: only white space. */
    JSON_STATE_END
} json_state;

/* An open array or object. */
typedef struct json_level {
    u32 container;
    u32 last;
    bool32 object;
} json_level;

/* The examination of a text. If `values` is NULL, the examination only counts. */
typedef struct json_parse_state {
    const u8* bytes;
    usize size;
    json_value* values;
    /* The arena that gives the memory of each value, or NULL for values that have their memory. */
    arena* memory;
    usize count;
    /* The deepest level of an array or an object of the text. */
    usize depth;
    json_defect defect;
    usize defect_position;
} json_parse_state;

static bool32 json_fail(error_code code) {
    error_code_set(code);
    return FALSE;
}

static json_document json_document_fail(string text, error_code code) {
    json_document document;

    error_code_set(code);
    document.text = text;
    document.values = json_value_list_make(NULL, 0);
    document.defect = JSON_DEFECT_NONE;
    document.defect_position = 0;
    return document;
}

static bool32 json_is_space(u8 byte) { return (byte == ' ') || (byte == '\t') || (byte == '\n') || (byte == '\r'); }

static bool32 json_is_digit(u8 byte) { return (byte >= '0') && (byte <= '9'); }

/* Gives the value of a hexadecimal digit, or 16 for a byte that is not a digit. */
static u32 json_hex_value(u8 byte) {
    if (json_is_digit(byte)) {
        return (u32)(byte - '0');
    }
    if ((byte >= 'a') && (byte <= 'f')) {
        return (u32)(byte - 'a') + 10u;
    }
    if ((byte >= 'A') && (byte <= 'F')) {
        return (u32)(byte - 'A') + 10u;
    }
    return 16u;
}

/*
 * Gives the number of bytes of the UTF-8 character at the start of `bytes`. Gives zero if the
 * bytes do not start a correct character. The rules are those of the Unicode standard: no
 * overlong form, no surrogate, and no value above U+10FFFF.
 */
static usize json_utf8_size(const u8* bytes, usize remaining) {
    u8 first = bytes[0];
    u8 low = 0x80u;
    u8 high = 0xBFu;
    usize size;

    if (first < 0x80u) {
        return 1;
    }
    if ((first >= 0xC2u) && (first <= 0xDFu)) {
        size = 2;
    } else if ((first >= 0xE0u) && (first <= 0xEFu)) {
        size = 3;
        low = (first == 0xE0u) ? 0xA0u : low;
        high = (first == 0xEDu) ? 0x9Fu : high;
    } else if ((first >= 0xF0u) && (first <= 0xF4u)) {
        size = 4;
        low = (first == 0xF0u) ? 0x90u : low;
        high = (first == 0xF4u) ? 0x8Fu : high;
    } else {
        return 0;
    }
    if ((remaining < size) || (bytes[1] < low) || (bytes[1] > high)) {
        return 0;
    }
    for (usize index = 2; index < size; index += 1) {
        if ((bytes[index] < 0x80u) || (bytes[index] > 0xBFu)) {
            return 0;
        }
    }
    return size;
}

/* Writes a code point in UTF-8 at `output`. Gives the number of bytes. */
static usize json_write_code_point(u8* output, u32 code_point) {
    if (code_point < 0x80u) {
        output[0] = (u8)code_point;
        return 1;
    }
    if (code_point < 0x800u) {
        output[0] = (u8)(0xC0u | (code_point >> 6));
        output[1] = (u8)(0x80u | (code_point & 0x3Fu));
        return 2;
    }
    if (code_point < 0x10000u) {
        output[0] = (u8)(0xE0u | (code_point >> 12));
        output[1] = (u8)(0x80u | ((code_point >> 6) & 0x3Fu));
        output[2] = (u8)(0x80u | (code_point & 0x3Fu));
        return 3;
    }
    output[0] = (u8)(0xF0u | (code_point >> 18));
    output[1] = (u8)(0x80u | ((code_point >> 12) & 0x3Fu));
    output[2] = (u8)(0x80u | ((code_point >> 6) & 0x3Fu));
    output[3] = (u8)(0x80u | (code_point & 0x3Fu));
    return 4;
}

/*
 * Examination of a text
 */

static void json_set_defect(json_parse_state* parse, json_defect defect, usize position) {
    parse->defect = defect;
    parse->defect_position = position;
}

/*
 * Examines a string that starts with the quotation mark at `start`. Gives the position after its
 * last quotation mark, or zero for a defect.
 */
static usize json_string_scan(json_parse_state* parse, usize start) {
    const u8* bytes = parse->bytes;
    usize size = parse->size;
    usize position = start + 1;

    while (position < size) {
        u8 byte = bytes[position];

        if (byte == '"') {
            return position + 1;
        }
        if (byte == '\\') {
            if ((position + 1) == size) {
                break;
            }
            byte = bytes[position + 1];
            if (byte == 'u') {
                for (usize digit = 0; digit < 4; digit += 1) {
                    usize at = position + 2 + digit;

                    if (at == size) {
                        json_set_defect(parse, JSON_DEFECT_END_UNEXPECTED, size);
                        return 0;
                    }
                    if (json_hex_value(bytes[at]) > 15u) {
                        json_set_defect(parse, JSON_DEFECT_ESCAPE_INVALID, position);
                        return 0;
                    }
                }
                position += 6;
            } else if ((byte == '"') || (byte == '\\') || (byte == '/') || (byte == 'b') || (byte == 'f') ||
                       (byte == 'n') || (byte == 'r') || (byte == 't')) {
                position += 2;
            } else {
                json_set_defect(parse, JSON_DEFECT_ESCAPE_INVALID, position);
                return 0;
            }
        } else if (byte < 0x20u) {
            json_set_defect(parse, JSON_DEFECT_CONTROL_CHARACTER, position);
            return 0;
        } else {
            usize character_size = json_utf8_size(bytes + position, size - position);

            if (character_size == 0) {
                json_set_defect(parse, JSON_DEFECT_UTF8_INVALID, position);
                return 0;
            }
            position += character_size;
        }
    }
    json_set_defect(parse, JSON_DEFECT_END_UNEXPECTED, size);
    return 0;
}

/* Makes sure that a digit is at `position`. Records the defect if not. */
static bool32 json_digit_require(json_parse_state* parse, usize position) {
    if (position == parse->size) {
        json_set_defect(parse, JSON_DEFECT_END_UNEXPECTED, position);
        return FALSE;
    }
    if (!json_is_digit(parse->bytes[position])) {
        json_set_defect(parse, JSON_DEFECT_NUMBER_INVALID, position);
        return FALSE;
    }
    return TRUE;
}

static usize json_digits_skip(const json_parse_state* parse, usize position) {
    while ((position < parse->size) && json_is_digit(parse->bytes[position])) {
        position += 1;
    }
    return position;
}

/* Examines a number that starts at `start`. Gives the position after its last byte, or zero for a defect. */
static usize json_number_scan(json_parse_state* parse, usize start) {
    const u8* bytes = parse->bytes;
    usize position = start;

    if (bytes[position] == '-') {
        position += 1;
    }
    if (!json_digit_require(parse, position)) {
        return 0;
    }
    if (bytes[position] == '0') {
        position += 1;
        if ((position < parse->size) && json_is_digit(bytes[position])) {
            json_set_defect(parse, JSON_DEFECT_NUMBER_INVALID, position);
            return 0;
        }
    } else {
        position = json_digits_skip(parse, position);
    }
    if ((position < parse->size) && (bytes[position] == '.')) {
        position += 1;
        if (!json_digit_require(parse, position)) {
            return 0;
        }
        position = json_digits_skip(parse, position);
    }
    if ((position < parse->size) && ((bytes[position] == 'e') || (bytes[position] == 'E'))) {
        position += 1;
        if ((position < parse->size) && ((bytes[position] == '+') || (bytes[position] == '-'))) {
            position += 1;
        }
        if (!json_digit_require(parse, position)) {
            return 0;
        }
        position = json_digits_skip(parse, position);
    }
    return position;
}

/* Examines a literal that starts at `start`. Gives the position after its last byte, or zero for a defect. */
static usize json_literal_scan(json_parse_state* parse, usize start, string literal) {
    for (usize index = 0; index < literal.size; index += 1) {
        usize at = start + index;

        if (at == parse->size) {
            json_set_defect(parse, JSON_DEFECT_END_UNEXPECTED, at);
            return 0;
        }
        if (parse->bytes[at] != (u8)literal.data[index]) {
            json_set_defect(parse, JSON_DEFECT_CHARACTER_UNEXPECTED, at);
            return 0;
        }
    }
    return start + literal.size;
}

/*
 * Takes the memory of the next value from the arena. The size of a value is a multiple of its alignment, thus the
 * values are adjacent. After a failure, the examination only counts: the text can still have a defect.
 */
static void json_take_value(json_parse_state* parse) {
    if ((parse->memory != NULL) &&
        (arena_allocate_uninitialized(parse->memory, sizeof(json_value), COMPILER_ALIGN_OF(json_value)) == NULL)) {
        parse->memory = NULL;
        parse->values = NULL;
    }
}

/*
 * Adds a value at the end of the list. The value becomes the last child of the open level. If
 * `counted` is true, the number of items or members of the level increases by one. Gives the
 * index of the value.
 */
static u32 json_add_value(json_parse_state* parse, json_level* level, json_kind kind, usize start, usize size,
                          bool32 counted) {
    u32 index = (u32)parse->count;

    json_take_value(parse);
    if (parse->values != NULL) {
        json_value* value = &parse->values[index];

        value->start = (u32)start;
        value->size = (u32)size;
        value->next = JSON_VALUE_NONE;
        value->count = 0;
        value->kind = (u8)kind;
        if (level != NULL) {
            if (level->last != JSON_VALUE_NONE) {
                parse->values[level->last].next = index;
            }
            if (counted) {
                parse->values[level->container].count += 1;
            }
        }
    }
    if (level != NULL) {
        level->last = index;
    }
    parse->count += 1;
    return index;
}

/* Gives the state after a complete value at the given depth. */
static json_state json_state_after(const json_level* levels, usize depth) {
    if (depth == 0) {
        return JSON_STATE_END;
    }
    return levels[depth - 1].object ? JSON_STATE_MEMBER_AFTER : JSON_STATE_ITEM_AFTER;
}

/* Gives the closing bracket of the level a state waits for, or zero. */
static u8 json_state_get_close(json_state state) {
    if ((state == JSON_STATE_ITEM_FIRST) || (state == JSON_STATE_ITEM_AFTER)) {
        return ']';
    }
    if ((state == JSON_STATE_NAME_FIRST) || (state == JSON_STATE_MEMBER_AFTER)) {
        return '}';
    }
    return 0;
}

/* Examines a text. Records the first defect, or counts and writes each value. */
static void json_examine(json_parse_state* parse) {
    static const string LITERAL_TRUE = STRING_INITIALIZER("true");
    static const string LITERAL_FALSE = STRING_INITIALIZER("false");
    static const string LITERAL_NULL = STRING_INITIALIZER("null");
    json_level levels[JSON_NESTING_MAX];
    json_state state = JSON_STATE_VALUE;
    usize position = 0;
    usize depth = 0;

    for (;;) {
        json_level* level = (depth > 0) ? &levels[depth - 1] : NULL;
        json_kind kind;
        usize end;
        u8 close;
        u8 byte;

        while ((position < parse->size) && json_is_space(parse->bytes[position])) {
            position += 1;
        }
        if (position == parse->size) {
            if (state != JSON_STATE_END) {
                json_set_defect(parse, JSON_DEFECT_END_UNEXPECTED, position);
            }
            return;
        }
        byte = parse->bytes[position];
        close = json_state_get_close(state);

        if ((close != 0) && (byte == close)) {
            if (parse->values != NULL) {
                json_value* container = &parse->values[level->container];

                container->size = (u32)((position + 1) - container->start);
            }
            depth -= 1;
            position += 1;
            state = json_state_after(levels, depth);
            continue;
        }
        if (state == JSON_STATE_END) {
            json_set_defect(parse, JSON_DEFECT_CHARACTER_UNEXPECTED, position);
            return;
        }
        if ((state == JSON_STATE_ITEM_AFTER) || (state == JSON_STATE_MEMBER_AFTER) || (state == JSON_STATE_COLON)) {
            u8 expected = (state == JSON_STATE_COLON) ? (u8)':' : (u8)',';

            if (byte != expected) {
                json_set_defect(parse, JSON_DEFECT_CHARACTER_UNEXPECTED, position);
                return;
            }
            position += 1;
            state = (state == JSON_STATE_MEMBER_AFTER) ? JSON_STATE_NAME : JSON_STATE_VALUE;
            continue;
        }
        if ((state == JSON_STATE_NAME_FIRST) || (state == JSON_STATE_NAME)) {
            if (byte != '"') {
                json_set_defect(parse, JSON_DEFECT_CHARACTER_UNEXPECTED, position);
                return;
            }
            end = json_string_scan(parse, position);
            if (end == 0) {
                return;
            }
            json_add_value(parse, level, JSON_KIND_STRING, position, end - position, TRUE);
            position = end;
            state = JSON_STATE_COLON;
            continue;
        }

        /* A value comes. Only the items of an array count as items: an object counts its names. */
        if ((byte == '[') || (byte == '{')) {
            if (depth == JSON_NESTING_MAX) {
                json_set_defect(parse, JSON_DEFECT_NESTING_TOO_DEEP, position);
                return;
            }
            kind = (byte == '[') ? JSON_KIND_ARRAY : JSON_KIND_OBJECT;
            levels[depth].container =
                json_add_value(parse, level, kind, position, 1, (level != NULL) && !level->object);
            levels[depth].last = JSON_VALUE_NONE;
            levels[depth].object = (byte == '{');
            depth += 1;
            parse->depth = MAX(parse->depth, depth);
            position += 1;
            state = (byte == '[') ? JSON_STATE_ITEM_FIRST : JSON_STATE_NAME_FIRST;
            continue;
        }
        if (byte == '"') {
            kind = JSON_KIND_STRING;
            end = json_string_scan(parse, position);
        } else if ((byte == '-') || json_is_digit(byte)) {
            kind = JSON_KIND_NUMBER;
            end = json_number_scan(parse, position);
        } else if (byte == 't') {
            kind = JSON_KIND_TRUE;
            end = json_literal_scan(parse, position, LITERAL_TRUE);
        } else if (byte == 'f') {
            kind = JSON_KIND_FALSE;
            end = json_literal_scan(parse, position, LITERAL_FALSE);
        } else if (byte == 'n') {
            kind = JSON_KIND_NULL;
            end = json_literal_scan(parse, position, LITERAL_NULL);
        } else {
            json_set_defect(parse, JSON_DEFECT_CHARACTER_UNEXPECTED, position);
            return;
        }
        if (end == 0) {
            return;
        }
        json_add_value(parse, level, kind, position, end - position, (level != NULL) && !level->object);
        position = end;
        state = json_state_after(levels, depth);
    }
}

/* Examines the arguments, and prepares an examination that only counts. */
static bool32 json_parse_prepare(json_parse_state* parse, string text) {
    if ((text.data == NULL) && (text.size != 0)) {
        return json_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
#if PLATFORM_POINTER_BITS > 32
    if (text.size > JSON_TEXT_SIZE_MAX) {
        return json_fail(ERROR_CODE_INPUT_TOO_LARGE);
    }
#endif
    parse->bytes = (const u8*)text.data;
    parse->size = text.size;
    parse->values = NULL;
    parse->memory = NULL;
    parse->count = 0;
    parse->depth = 0;
    parse->defect = JSON_DEFECT_NONE;
    parse->defect_position = 0;
    return TRUE;
}

/* Examines the arguments and the text, and counts the values. */
static bool32 json_measure(json_parse_state* parse, string text) {
    if (!json_parse_prepare(parse, text)) {
        return FALSE;
    }
    json_examine(parse);
    if (parse->defect != JSON_DEFECT_NONE) {
        parse->count = 0;
    }
    if (parse->count > (USIZE_MAX / sizeof(json_value))) {
        return json_fail(ERROR_CODE_SIZE_OVERFLOW);
    }
    return TRUE;
}

usize json_parse_size(string text) {
    json_parse_state parse;

    if (!json_measure(&parse, text)) {
        return JSON_SIZE_INVALID;
    }
    return parse.count * sizeof(json_value);
}

json_document json_parse(span destination, string text) {
    json_document document;
    json_parse_state parse;
    usize size;

    if (!json_measure(&parse, text)) {
        return json_document_fail(text, error_code_get());
    }
    size = parse.count * sizeof(json_value);
    if (destination.data == NULL) {
        return json_document_fail(text, ERROR_CODE_ARGUMENT_INVALID);
    }
    if (destination.size < size) {
        return json_document_fail(text, ERROR_CODE_SPAN_TOO_SMALL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(json_value)) != 0) {
        return json_document_fail(text, ERROR_CODE_SPAN_MISALIGNED);
    }
    if (memory_overlap(text.data, text.size, destination.data, size)) {
        return json_document_fail(text, ERROR_CODE_SPAN_OVERLAP);
    }

    if (parse.defect == JSON_DEFECT_NONE) {
        parse.values = (json_value*)destination.data;
        parse.count = 0;
        json_examine(&parse);
    }
    document.text = text;
    document.values = json_value_list_make((const json_value*)destination.data, parse.count);
    document.defect = parse.defect;
    document.defect_position = parse.defect_position;
    return document;
}

json_document json_parse_in_arena(arena* memory, string text) {
    error_code code = error_code_get();
    span rest = arena_get_free(memory);
    json_document document;
    json_parse_state parse;
    json_value* values;
    usize mark;

    if (memory == NULL) {
        return json_document_fail(text, ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!json_parse_prepare(&parse, text)) {
        return json_document_fail(text, error_code_get());
    }
    if (memory_overlap(text.data, text.size, rest.data, rest.size)) {
        return json_document_fail(text, ERROR_CODE_SPAN_OVERLAP);
    }
    mark = arena_get_mark(memory);
    values = (json_value*)arena_allocate_uninitialized(memory, 0, COMPILER_ALIGN_OF(json_value));
    if (values == NULL) {
        return json_document_fail(text, error_code_get());
    }
    parse.values = values;
    parse.memory = memory;
    json_examine(&parse);
    if (parse.defect != JSON_DEFECT_NONE) {
        /* A text that has a defect has no values. A full arena is then not a failure. */
        arena_reset(memory, mark);
        parse.count = 0;
        error_code_set(code);
    } else if (parse.values == NULL) {
        arena_reset(memory, mark);
        return json_document_fail(text, ERROR_CODE_ARENA_FULL);
    }
    document.text = text;
    document.values = json_value_list_make(values, parse.count);
    document.defect = parse.defect;
    document.defect_position = parse.defect_position;
    return document;
}

/*
 * Access to the values
 */

static const json_value* json_value_at(json_document document, u32 value) {
    ASSERT((document.values.data != NULL) && (value < document.values.size));
    return &document.values.data[value];
}

json_kind json_get_kind(json_document document, u32 value) {
    if (value == JSON_VALUE_NONE) {
        return JSON_KIND_NONE;
    }
    return (json_kind)json_value_at(document, value)->kind;
}

u32 json_child_first(json_document document, u32 value) {
    const json_value* item;

    if (value == JSON_VALUE_NONE) {
        return JSON_VALUE_NONE;
    }
    item = json_value_at(document, value);
    if (((item->kind != JSON_KIND_ARRAY) && (item->kind != JSON_KIND_OBJECT)) || (item->count == 0)) {
        return JSON_VALUE_NONE;
    }
    return value + 1;
}

u32 json_child_next(json_document document, u32 value) {
    if (value == JSON_VALUE_NONE) {
        return JSON_VALUE_NONE;
    }
    return json_value_at(document, value)->next;
}

u32 json_find_member(json_document document, u32 object, string name) {
    u32 key;

    if (json_get_kind(document, object) != JSON_KIND_OBJECT) {
        return JSON_VALUE_NONE;
    }
    key = json_child_first(document, object);
    while (key != JSON_VALUE_NONE) {
        u32 member = json_child_next(document, key);

        if (json_string_match(document, key, name)) {
            return member;
        }
        key = json_child_next(document, member);
    }
    return JSON_VALUE_NONE;
}

string json_get_text(json_document document, u32 value) {
    const json_value* item;

    if (value == JSON_VALUE_NONE) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    item = json_value_at(document, value);
    return string_make(document.text.data + item->start, item->size);
}

/*
 * Gives the next character of the characters of a string, from `*position` in the bytes between
 * the quotation marks. Writes the character in UTF-8 into `character`, moves `*position` after
 * it, and gives the number of bytes. A byte that is not part of an escape sequence is one
 * character: the bytes of a character in UTF-8 come one by one.
 */
static usize json_character_next(const u8* bytes, usize size, usize* position, u8* character) {
    usize at = *position;
    u32 code_point;

    if (bytes[at] != '\\') {
        character[0] = bytes[at];
        *position = at + 1;
        return 1;
    }
    switch (bytes[at + 1]) {
        case 'b':
            character[0] = '\b';
            break;
        case 'f':
            character[0] = '\f';
            break;
        case 'n':
            character[0] = '\n';
            break;
        case 'r':
            character[0] = '\r';
            break;
        case 't':
            character[0] = '\t';
            break;
        case 'u':
            code_point = 0;
            for (usize digit = 0; digit < 4; digit += 1) {
                code_point = (code_point << 4) | json_hex_value(bytes[at + 2 + digit]);
            }
            at += 6;
            if ((code_point >= 0xD800u) && (code_point <= 0xDBFFu) && ((at + 6) <= size) && (bytes[at] == '\\') &&
                (bytes[at + 1] == 'u')) {
                u32 low = 0;

                for (usize digit = 0; digit < 4; digit += 1) {
                    low = (low << 4) | json_hex_value(bytes[at + 2 + digit]);
                }
                if ((low >= 0xDC00u) && (low <= 0xDFFFu)) {
                    code_point = 0x10000u + ((code_point - 0xD800u) << 10) + (low - 0xDC00u);
                    at += 6;
                }
            }
            *position = at;
            if ((code_point >= 0xD800u) && (code_point <= 0xDFFFu)) {
                memory_copy(character, JSON_REPLACEMENT, sizeof(JSON_REPLACEMENT));
                return sizeof(JSON_REPLACEMENT);
            }
            return json_write_code_point(character, code_point);
        default:
            character[0] = bytes[at + 1];
            break;
    }
    *position = at + 2;
    return 1;
}

/* Gives the bytes between the quotation marks of a string value, or `NULL` data if the value is not a string. */
static string json_string_get_content(json_document document, u32 value) {
    const json_value* item;

    if (json_get_kind(document, value) != JSON_KIND_STRING) {
        return string_make(NULL, 0);
    }
    item = json_value_at(document, value);
    return string_make(document.text.data + item->start + 1, item->size - 2);
}

/* Decodes the characters of a string. Writes them if `output` is not NULL. Gives the number of bytes. */
static usize json_string_characters(string content, u8* output) {
    const u8* bytes = (const u8*)content.data;
    usize position = 0;
    usize total = 0;

    while (position < content.size) {
        u8 character[4];
        usize size = json_character_next(bytes, content.size, &position, character);

        if (output != NULL) {
            memory_copy(output + total, character, size);
        }
        total += size;
    }
    return total;
}

bool32 json_string_match(json_document document, u32 value, string expected) {
    string content = json_string_get_content(document, value);
    const u8* bytes = (const u8*)content.data;
    usize position = 0;
    usize matched = 0;

    if (content.data == NULL) {
        return FALSE;
    }
    while (position < content.size) {
        u8 character[4];
        usize size = json_character_next(bytes, content.size, &position, character);

        if ((size > (expected.size - matched)) || !memory_match(character, expected.data + matched, size)) {
            return FALSE;
        }
        matched += size;
    }
    return matched == expected.size;
}

usize json_string_decode_size(json_document document, u32 value) {
    string content = json_string_get_content(document, value);

    if (content.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return JSON_SIZE_INVALID;
    }
    return json_string_characters(content, NULL);
}

string json_string_decode(span destination, json_document document, u32 value) {
    string content = json_string_get_content(document, value);
    usize size;

    if (content.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    size = json_string_characters(content, NULL);
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return string_make(NULL, 0);
    }
    if (memory_overlap(content.data, content.size, destination.data, size)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return string_make(NULL, 0);
    }
    json_string_characters(content, (u8*)destination.data);
    return string_make((const char*)destination.data, size);
}

string json_string_decode_in_arena(arena* memory, json_document document, u32 value) {
    string content = json_string_get_content(document, value);
    span rest = arena_get_free(memory);
    error_code code = error_code_get();
    usize size = content.size;
    usize mark;
    u8* output;

    if ((memory == NULL) || (content.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (memory_overlap(content.data, content.size, rest.data, rest.size)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return string_make(NULL, 0);
    }
    mark = arena_get_mark(memory);
    /* An escape sequence has more bytes than its character. Thus the bytes of the value are sufficient, and the arena
     * gets back the bytes that stay. The function counts the characters only for an arena with fewer free bytes. */
    output = (u8*)arena_allocate_uninitialized(memory, size, 1);
    if (output == NULL) {
        output = (u8*)arena_allocate_uninitialized(memory, json_string_characters(content, NULL), 1);
        if (output == NULL) {
            return string_make(NULL, 0);
        }
        error_code_set(code);
    }
    size = json_string_characters(content, output);
    arena_reset(memory, mark + size);
    return string_make((const char*)output, size);
}

/*
 * Gives the digit at a position of the significant digits of a number: the digits of the integer
 * part, then the digits of the fraction.
 */
static u32 json_get_significant_digit(const u8* bytes, usize integer_start, usize integer_count, usize fraction_start,
                                      usize index) {
    usize at = (index < integer_count) ? (integer_start + index) : (fraction_start + (index - integer_count));

    return (u32)(bytes[at] - '0');
}

/*
 * Calculates the magnitude of an integer number. The number is the significant digits times a
 * power of ten. The function removes the zeros at the start and at the end of the digits. If a
 * negative power then stays, the number is not an integer.
 */
static bool32 json_number_get_magnitude(json_document document, u32 value, bool32* negative, u64* magnitude) {
    const json_value* item;
    const u8* bytes;
    usize integer_start;
    usize integer_count;
    usize fraction_start;
    usize fraction_count = 0;
    usize position = 0;
    usize first;
    usize last;
    i64 exponent = 0;
    i64 scale;
    u64 result = 0;

    if (json_get_kind(document, value) != JSON_KIND_NUMBER) {
        return json_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    item = json_value_at(document, value);
    bytes = (const u8*)document.text.data + item->start;

    *negative = (bytes[0] == '-');
    position = *negative ? 1 : 0;
    integer_start = position;
    while ((position < item->size) && json_is_digit(bytes[position])) {
        position += 1;
    }
    integer_count = position - integer_start;
    fraction_start = position;
    if ((position < item->size) && (bytes[position] == '.')) {
        position += 1;
        fraction_start = position;
        while ((position < item->size) && json_is_digit(bytes[position])) {
            position += 1;
        }
        fraction_count = position - fraction_start;
    }
    if (position < item->size) {
        bool32 exponent_negative;

        position += 1;
        exponent_negative = (bytes[position] == '-');
        if ((bytes[position] == '-') || (bytes[position] == '+')) {
            position += 1;
        }
        while (position < item->size) {
            if (exponent < JSON_EXPONENT_LIMIT) {
                exponent = (exponent * 10) + (i64)(bytes[position] - '0');
            }
            position += 1;
        }
        exponent = exponent_negative ? -exponent : exponent;
    }

    first = 0;
    last = integer_count + fraction_count;
    while ((first < last) &&
           (json_get_significant_digit(bytes, integer_start, integer_count, fraction_start, first) == 0)) {
        first += 1;
    }
    if (first == last) {
        *magnitude = 0;
        return TRUE;
    }
    scale = exponent - (i64)fraction_count;
    while (json_get_significant_digit(bytes, integer_start, integer_count, fraction_start, last - 1) == 0) {
        last -= 1;
        scale += 1;
    }
    if ((scale < 0) || (((i64)(last - first) + scale) > JSON_U64_DIGITS_MAX)) {
        return json_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    for (usize index = first; index < last; index += 1) {
        u32 digit = json_get_significant_digit(bytes, integer_start, integer_count, fraction_start, index);

        if (result > ((U64_MAX - digit) / 10u)) {
            return json_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
        }
        result = (result * 10u) + digit;
    }
    for (i64 step = 0; step < scale; step += 1) {
        if (result > (U64_MAX / 10u)) {
            return json_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
        }
        result *= 10u;
    }
    *magnitude = result;
    return TRUE;
}

bool32 json_number_to_i64(json_document document, u32 value, i64* result) {
    bool32 negative;
    u64 magnitude;

    if (result == NULL) {
        return json_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!json_number_get_magnitude(document, value, &negative, &magnitude)) {
        return FALSE;
    }
    if (negative) {
        if (magnitude > ((u64)I64_MAX + 1u)) {
            return json_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
        }
        *result = (magnitude == ((u64)I64_MAX + 1u)) ? I64_MIN : -(i64)magnitude;
        return TRUE;
    }
    if (magnitude > (u64)I64_MAX) {
        return json_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    *result = (i64)magnitude;
    return TRUE;
}

bool32 json_number_to_u64(json_document document, u32 value, u64* result) {
    bool32 negative;
    u64 magnitude;

    if (result == NULL) {
        return json_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (!json_number_get_magnitude(document, value, &negative, &magnitude)) {
        return FALSE;
    }
    if (negative && (magnitude != 0)) {
        return json_fail(ERROR_CODE_NUMBER_OUT_OF_RANGE);
    }
    *result = magnitude;
    return TRUE;
}

/*
 * The writer
 */

static bool32 json_get_bit(const u8* bits, u32 level) { return ((bits[level >> 3] >> (level & 7u)) & 1u) != 0; }

static void json_set_bit(u8* bits, u32 level, bool32 on) {
    u32 mask = 1u << (level & 7u);

    bits[level >> 3] = (u8)(on ? (bits[level >> 3] | mask) : (bits[level >> 3] & (0xFFu ^ mask)));
}

/* Records the first failure, sets the error code, and gives back the memory of the text. */
static void json_writer_fail(json_writer* writer, error_code code) {
    if (writer->failure != ERROR_CODE_NONE) {
        return;
    }
    writer->failure = code;
    if (writer->arena != NULL) {
        arena_reset(writer->arena, writer->mark);
    }
    writer->data = NULL;
    writer->size = 0;
    error_code_set(code);
}

/* Takes the next bytes of the text from the arena. Gives NULL after a failure. */
static u8* json_writer_reserve(json_writer* writer, usize size) {
    u8* part;

    if (writer->failure != ERROR_CODE_NONE) {
        return NULL;
    }
    part = (u8*)arena_allocate(writer->arena, size, 1);
    if (part == NULL) {
        json_writer_fail(writer, error_code_get());
        return NULL;
    }
    if (writer->data == NULL) {
        writer->data = part;
    } else if (part != (writer->data + writer->size)) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return NULL;
    }
    writer->size += size;
    return part;
}

static void json_writer_append(json_writer* writer, string bytes) {
    u8* part = json_writer_reserve(writer, bytes.size);

    if (part != NULL) {
        memory_copy(part, bytes.data, bytes.size);
    }
}

/*
 * Prepares the position of a value: a comma before an item that is not the first item. Gives
 * FALSE if the writer failed, or if the position does not permit a value.
 */
static bool32 json_value_begin(json_writer* writer) {
    u32 level;

    if (writer->failure != ERROR_CODE_NONE) {
        return FALSE;
    }
    if (writer->depth == 0) {
        if (writer->pending) {
            json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
            return FALSE;
        }
        return TRUE;
    }
    level = writer->depth - 1;
    if (json_get_bit(writer->objects, level)) {
        if (!writer->pending) {
            json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
            return FALSE;
        }
        writer->pending = FALSE;
        return TRUE;
    }
    if (json_get_bit(writer->children, level)) {
        json_writer_append(writer, STRING_LITERAL(","));
    }
    json_set_bit(writer->children, level, TRUE);
    return writer->failure == ERROR_CODE_NONE;
}

/* Marks a complete value. At depth zero, the root value is then complete. */
static void json_value_finish(json_writer* writer) {
    if ((writer->failure == ERROR_CODE_NONE) && (writer->depth == 0)) {
        writer->pending = TRUE;
    }
}

/* Gives the number of bytes of the escape sequence or of the character at `position`, and of its replacement. */
static usize json_escaped_character_size(const u8* bytes, usize size, usize position, usize* consumed) {
    u8 byte = bytes[position];
    usize character_size;

    *consumed = 1;
    if ((byte == '"') || (byte == '\\') || (byte == '\b') || (byte == '\f') || (byte == '\n') || (byte == '\r') ||
        (byte == '\t')) {
        return 2;
    }
    if (byte < 0x20u) {
        return 6;
    }
    character_size = json_utf8_size(bytes + position, size - position);
    if (character_size == 0) {
        return sizeof(JSON_REPLACEMENT);
    }
    *consumed = character_size;
    return character_size;
}

/* Writes a text as a JSON string with its quotation marks. */
static void json_writer_append_string(json_writer* writer, string text) {
    static const char HEX[] = "0123456789abcdef";
    const u8* bytes = (const u8*)text.data;
    usize total = 2;
    usize position = 0;
    u8* output;

    while (position < text.size) {
        usize consumed;
        usize escaped = json_escaped_character_size(bytes, text.size, position, &consumed);

        if (escaped > (USIZE_MAX - total)) {
            json_writer_fail(writer, ERROR_CODE_SIZE_OVERFLOW);
            return;
        }
        total += escaped;
        position += consumed;
    }
    output = json_writer_reserve(writer, total);
    if (output == NULL) {
        return;
    }

    *output++ = '"';
    position = 0;
    while (position < text.size) {
        u8 byte = bytes[position];
        usize consumed;
        usize escaped = json_escaped_character_size(bytes, text.size, position, &consumed);

        if ((consumed == 1) && (escaped == 2)) {
            u8 letter = byte;

            switch (byte) {
                case '\b':
                    letter = 'b';
                    break;
                case '\f':
                    letter = 'f';
                    break;
                case '\n':
                    letter = 'n';
                    break;
                case '\r':
                    letter = 'r';
                    break;
                case '\t':
                    letter = 't';
                    break;
                default:
                    break;
            }
            output[0] = '\\';
            output[1] = letter;
        } else if (escaped == 6) {
            output[0] = '\\';
            output[1] = 'u';
            output[2] = '0';
            output[3] = '0';
            output[4] = (u8)HEX[byte >> 4];
            output[5] = (u8)HEX[byte & 0x0Fu];
        } else if ((consumed == 1) && (escaped == sizeof(JSON_REPLACEMENT))) {
            memory_copy(output, JSON_REPLACEMENT, sizeof(JSON_REPLACEMENT));
        } else {
            memory_copy(output, bytes + position, escaped);
        }
        output += escaped;
        position += consumed;
    }
    *output = '"';
}

json_writer json_writer_start(arena* memory) {
    json_writer writer;

    memory_zero(&writer, sizeof(writer));
    writer.arena = memory;
    writer.failure = ERROR_CODE_NONE;
    if (memory == NULL) {
        json_writer_fail(&writer, ERROR_CODE_ARGUMENT_INVALID);
        return writer;
    }
    writer.mark = arena_get_mark(memory);
    return writer;
}

/* Starts an array or an object. */
static void json_level_open(json_writer* writer, bool32 object) {
    if (writer->failure != ERROR_CODE_NONE) {
        return;
    }
    if (writer->depth == JSON_NESTING_MAX) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return;
    }
    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append(writer, object ? STRING_LITERAL("{") : STRING_LITERAL("["));
    json_set_bit(writer->objects, writer->depth, object);
    json_set_bit(writer->children, writer->depth, FALSE);
    writer->depth += 1;
    writer->pending = FALSE;
}

/* Ends the innermost array or object. */
static void json_level_close(json_writer* writer, bool32 object) {
    if (writer->failure != ERROR_CODE_NONE) {
        return;
    }
    if ((writer->depth == 0) || (json_get_bit(writer->objects, writer->depth - 1) != object) ||
        (object && writer->pending)) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return;
    }
    json_writer_append(writer, object ? STRING_LITERAL("}") : STRING_LITERAL("]"));
    writer->depth -= 1;
    json_value_finish(writer);
}

void json_write_object_start(json_writer* writer) { json_level_open(writer, TRUE); }

void json_write_object_end(json_writer* writer) { json_level_close(writer, TRUE); }

void json_write_array_start(json_writer* writer) { json_level_open(writer, FALSE); }

void json_write_array_end(json_writer* writer) { json_level_close(writer, FALSE); }

void json_write_name(json_writer* writer, string name) {
    u32 level;

    if (writer->failure != ERROR_CODE_NONE) {
        return;
    }
    if (((name.data == NULL) && (name.size != 0)) || (writer->depth == 0) ||
        !json_get_bit(writer->objects, writer->depth - 1) || writer->pending) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return;
    }
    level = writer->depth - 1;
    if (json_get_bit(writer->children, level)) {
        json_writer_append(writer, STRING_LITERAL(","));
    }
    json_set_bit(writer->children, level, TRUE);
    json_writer_append_string(writer, name);
    json_writer_append(writer, STRING_LITERAL(":"));
    writer->pending = (writer->failure == ERROR_CODE_NONE);
}

void json_write_string(json_writer* writer, string text) {
    if (writer->failure != ERROR_CODE_NONE) {
        return;
    }
    if ((text.data == NULL) && (text.size != 0)) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return;
    }
    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append_string(writer, text);
    json_value_finish(writer);
}

void json_write_i64(json_writer* writer, i64 value) {
    char digits[STRING_NUMBER_SIZE_MAX];

    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append(writer, string_from_i64(SPAN_FROM_ARRAY(digits), value));
    json_value_finish(writer);
}

void json_write_u64(json_writer* writer, u64 value) {
    char digits[STRING_NUMBER_SIZE_MAX];

    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append(writer, string_from_u64(SPAN_FROM_ARRAY(digits), value));
    json_value_finish(writer);
}

void json_write_bool(json_writer* writer, bool32 value) {
    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append(writer, value ? STRING_LITERAL("true") : STRING_LITERAL("false"));
    json_value_finish(writer);
}

void json_write_null(json_writer* writer) {
    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append(writer, STRING_LITERAL("null"));
    json_value_finish(writer);
}

void json_write_raw(json_writer* writer, string value) {
    json_parse_state parse;

    if (writer->failure != ERROR_CODE_NONE) {
        return;
    }
    if (!json_measure(&parse, value)) {
        json_writer_fail(writer, error_code_get());
        return;
    }
    /* A text with a defect has no value. The levels of the value come after the levels of the writer. */
    if ((parse.count == 0) || (parse.depth > (JSON_NESTING_MAX - writer->depth))) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return;
    }
    if (!json_value_begin(writer)) {
        return;
    }
    json_writer_append(writer, value);
    json_value_finish(writer);
}

string json_writer_end(json_writer* writer) {
    if (writer == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (writer->failure != ERROR_CODE_NONE) {
        error_code_set(writer->failure);
        return string_make(NULL, 0);
    }
    if ((writer->depth != 0) || !writer->pending) {
        json_writer_fail(writer, ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    return string_make((const char*)writer->data, writer->size);
}
