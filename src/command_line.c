/**
 * @file
 * The command line functions.
 *
 * One function examines the command line. Each public function starts it one time to count
 * the arguments and their bytes. `command_line_split` then starts it a second time to write.
 * Thus all the functions calculate the size with the same code.
 *
 * The rules divide the text in UTF-16, and each argument changes into UTF-8 after that. Thus
 * two surrogates make one character if they are adjacent in the argument. They are not
 * always adjacent in the command line: a quotation mark can be between them.
 */

#include "shmo/command_line.h"

#include "shmo/error_code.h"

/* The code point that replaces a surrogate that has no partner. */
#define COMMAND_LINE_REPLACEMENT 0xFFFDu

/* The largest number of bytes that one 16-bit unit can give in UTF-8. */
#define COMMAND_LINE_UNIT_BYTES_MAX 3

/* The largest number of units for which the size of the result is always a valid size.
 * A command line cannot have more arguments than its number of units plus 1. Each argument
 * has a `string` and a zero byte after its bytes. */
#define COMMAND_LINE_UNITS_MAX \
    ((COMMAND_LINE_SIZE_INVALID - 2 - sizeof(string)) / (sizeof(string) + 1 + COMMAND_LINE_UNIT_BYTES_MAX))

/* The arguments that the examination found. If the two pointers are NULL, it only counts.
 * The member `pending` is the first surrogate of a pair that waits for its partner, or zero. */
typedef struct command_line_output {
    string* strings;
    char* bytes;
    usize count;
    usize size;
    u32 pending;
} command_line_output;

static bool32 command_line_unit_is_space(u16 unit) { return (unit == ' ') || (unit == '\t'); }

static void command_line_write_byte(command_line_output* output, u32 byte) {
    if (output->bytes != NULL) {
        output->bytes[output->size] = (char)(u8)byte;
    }
    output->size += 1;
}

static void command_line_write_code_point(command_line_output* output, u32 code_point) {
    if (code_point < 0x80u) {
        command_line_write_byte(output, code_point);
    } else if (code_point < 0x800u) {
        command_line_write_byte(output, 0xC0u | (code_point >> 6));
        command_line_write_byte(output, 0x80u | (code_point & 0x3Fu));
    } else if (code_point < 0x10000u) {
        command_line_write_byte(output, 0xE0u | (code_point >> 12));
        command_line_write_byte(output, 0x80u | ((code_point >> 6) & 0x3Fu));
        command_line_write_byte(output, 0x80u | (code_point & 0x3Fu));
    } else {
        command_line_write_byte(output, 0xF0u | (code_point >> 18));
        command_line_write_byte(output, 0x80u | ((code_point >> 12) & 0x3Fu));
        command_line_write_byte(output, 0x80u | ((code_point >> 6) & 0x3Fu));
        command_line_write_byte(output, 0x80u | (code_point & 0x3Fu));
    }
}

/* Adds one unit of UTF-16 to the argument. A surrogate that has no partner gives the
 * replacement character. */
static void command_line_write_unit(command_line_output* output, u32 unit) {
    u32 pending = output->pending;
    bool32 second = (unit >= 0xDC00u) && (unit <= 0xDFFFu);

    output->pending = 0;
    if ((pending != 0) && second) {
        command_line_write_code_point(output, 0x10000u + ((pending - 0xD800u) << 10) + (unit - 0xDC00u));
        return;
    }
    if (pending != 0) {
        command_line_write_code_point(output, COMMAND_LINE_REPLACEMENT);
    }
    if ((unit >= 0xD800u) && (unit <= 0xDBFFu)) {
        output->pending = unit;
    } else {
        command_line_write_code_point(output, second ? COMMAND_LINE_REPLACEMENT : unit);
    }
}

/* Completes the argument that has its first byte at the offset `start`. A zero byte follows the
 * bytes of the argument. The size of the argument does not include it. */
static void command_line_argument_end(command_line_output* output, usize start) {
    if (output->pending != 0) {
        output->pending = 0;
        command_line_write_code_point(output, COMMAND_LINE_REPLACEMENT);
    }
    if (output->strings != NULL) {
        output->strings[output->count] = string_make(output->bytes + start, output->size - start);
    }
    output->count += 1;
    command_line_write_byte(output, 0);
}

static void command_line_examine(command_line_output* output, const u16* text, usize size) {
    usize position = 0;
    usize start = 0;
    bool32 quoted = FALSE;

    /* The name of the program. A backslash has no special function here. */
    while ((position < size) && (quoted || !command_line_unit_is_space(text[position]))) {
        if (text[position] == '"') {
            quoted = !quoted;
        } else {
            command_line_write_unit(output, text[position]);
        }
        position += 1;
    }
    command_line_argument_end(output, start);
    quoted = FALSE;

    for (;;) {
        while ((position < size) && command_line_unit_is_space(text[position])) {
            position += 1;
        }
        if (position == size) {
            break;
        }

        start = output->size;
        for (;;) {
            usize backslashes = 0;
            bool32 literal = TRUE;

            while ((position < size) && (text[position] == '\\')) {
                position += 1;
                backslashes += 1;
            }
            /* Before a quotation mark, each two backslashes give one backslash. A backslash
             * that stays makes the quotation mark a character of the argument. */
            if ((position < size) && (text[position] == '"')) {
                if ((backslashes % 2) == 0) {
                    if (quoted && ((position + 1) < size) && (text[position + 1] == '"')) {
                        position += 1;
                    } else {
                        literal = FALSE;
                        quoted = !quoted;
                    }
                }
                backslashes /= 2;
            }
            for (usize index = 0; index < backslashes; index += 1) {
                command_line_write_unit(output, '\\');
            }

            if ((position == size) || (!quoted && command_line_unit_is_space(text[position]))) {
                break;
            }
            if (literal) {
                command_line_write_unit(output, text[position]);
            }
            position += 1;
        }
        command_line_argument_end(output, start);
    }
}

/* Counts the arguments and their bytes. Gives FALSE if the command line is not permitted. */
static bool32 command_line_measure(command_line_output* output, const u16* text, usize size) {
    output->strings = NULL;
    output->bytes = NULL;
    output->count = 0;
    output->size = 0;
    output->pending = 0;

    if ((text == NULL) && (size > 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (size > COMMAND_LINE_UNITS_MAX) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return FALSE;
    }
    command_line_examine(output, text, size);
    return TRUE;
}

static string_list command_line_fail(error_code code) {
    error_code_set(code);
    return string_list_make(NULL, 0);
}

usize command_line_split_count(const u16* text, usize size) {
    command_line_output output;

    if (!command_line_measure(&output, text, size)) {
        return COMMAND_LINE_SIZE_INVALID;
    }
    return output.count;
}

usize command_line_split_size(const u16* text, usize size) {
    command_line_output output;

    if (!command_line_measure(&output, text, size)) {
        return COMMAND_LINE_SIZE_INVALID;
    }
    return (output.count * sizeof(string)) + output.size;
}

/* Writes the arguments into a block. `measured` has the counts of `command_line_measure`. */
static string_list command_line_split_write(void* block, const command_line_output* measured, const u16* text,
                                            usize size) {
    command_line_output output;

    output.strings = (string*)block;
    output.bytes = (char*)block + (measured->count * sizeof(string));
    output.count = 0;
    output.size = 0;
    output.pending = 0;
    command_line_examine(&output, text, size);
    return string_list_make(output.strings, output.count);
}

string_list command_line_split(span destination, const u16* text, usize size) {
    command_line_output output;
    usize total;

    if (!command_line_measure(&output, text, size)) {
        return string_list_make(NULL, 0);
    }
    total = (output.count * sizeof(string)) + output.size;

    if (destination.data == NULL) {
        return command_line_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (destination.size < total) {
        return command_line_fail(ERROR_CODE_SPAN_TOO_SMALL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(string)) != 0) {
        return command_line_fail(ERROR_CODE_SPAN_MISALIGNED);
    }
    if (memory_overlap(text, size * sizeof(text[0]), destination.data, total)) {
        return command_line_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    return command_line_split_write(destination.data, &output, text, size);
}

string_list command_line_split_in_arena(arena* memory, const u16* text, usize size) {
    command_line_output output;
    span rest = arena_get_free(memory);
    void* block;

    if (!command_line_measure(&output, text, size)) {
        return string_list_make(NULL, 0);
    }
    if (memory_overlap(text, size * sizeof(text[0]), rest.data, rest.size)) {
        return command_line_fail(ERROR_CODE_SPAN_OVERLAP);
    }
    block =
        arena_allocate_uninitialized(memory, (output.count * sizeof(string)) + output.size, COMPILER_ALIGN_OF(string));
    return (block != NULL) ? command_line_split_write(block, &output, text, size) : string_list_make(NULL, 0);
}

/* ---------------------------------------------------------------------------------------------
 * Join
 * ------------------------------------------------------------------------------------------ */

/* The units of a command line that the join writes. If `units` is NULL, it only counts. */
typedef struct command_line_join_output {
    u16* units;
    usize count;
} command_line_join_output;

static void command_line_join_unit(command_line_join_output* join, u32 unit) {
    if (join->units != NULL) {
        join->units[join->count] = (u16)unit;
    }
    join->count += 1;
}

static void command_line_join_repeat(command_line_join_output* join, u32 unit, usize count) {
    for (usize index = 0; index < count; index += 1) {
        command_line_join_unit(join, unit);
    }
}

static bool32 command_line_byte_is_continuation(u8 byte) { return (byte & 0xC0u) == 0x80u; }

/* Reads the code point of UTF-8 at the position, and moves the position after it. Gives FALSE
 * for bytes that are not correct UTF-8: an overlong form, a surrogate, or a value above U+10FFFF. */
static bool32 command_line_read_code_point(string text, usize* position, u32* code_point) {
    const u8* bytes = (const u8*)text.data + *position;
    usize left = text.size - *position;
    u8 first = bytes[0];
    u8 low = 0x80u;
    u8 high = 0xBFu;
    usize count;
    u32 value;

    if (first < 0x80u) {
        *code_point = first;
        *position += 1;
        return TRUE;
    }
    if ((first >= 0xC2u) && (first <= 0xDFu)) {
        count = 2;
        value = first & 0x1Fu;
    } else if ((first >= 0xE0u) && (first <= 0xEFu)) {
        count = 3;
        value = first & 0x0Fu;
        low = (first == 0xE0u) ? 0xA0u : 0x80u;
        high = (first == 0xEDu) ? 0x9Fu : 0xBFu;
    } else if ((first >= 0xF0u) && (first <= 0xF4u)) {
        count = 4;
        value = first & 0x07u;
        low = (first == 0xF0u) ? 0x90u : 0x80u;
        high = (first == 0xF4u) ? 0x8Fu : 0xBFu;
    } else {
        return FALSE;
    }
    if (left < count) {
        return FALSE;
    }
    if ((bytes[1] < low) || (bytes[1] > high)) {
        return FALSE;
    }
    for (usize index = 1; index < count; index += 1) {
        if (!command_line_byte_is_continuation(bytes[index])) {
            return FALSE;
        }
        value = (value << 6) | (bytes[index] & 0x3Fu);
    }
    *code_point = value;
    *position += count;
    return TRUE;
}

/* Writes one code point in UTF-16. */
static void command_line_join_code_point(command_line_join_output* join, u32 code_point) {
    if (code_point >= 0x10000u) {
        command_line_join_unit(join, 0xD800u + ((code_point - 0x10000u) >> 10));
        command_line_join_unit(join, 0xDC00u + ((code_point - 0x10000u) & 0x3FFu));
    } else {
        command_line_join_unit(join, code_point);
    }
}

/* Tells if an argument needs quotation marks. The name of the program cannot contain a
 * quotation mark, thus the same test applies to it. */
static bool32 command_line_argument_needs_quotes(string argument) {
    if (argument.size == 0) {
        return TRUE;
    }
    for (usize index = 0; index < argument.size; index += 1) {
        char byte = argument.data[index];

        if ((byte == ' ') || (byte == '\t') || (byte == '"')) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Writes the name of the program. A backslash is a usual character in the name, and the name
 * cannot hold a quotation mark. Gives FALSE if the name is not permitted. */
static bool32 command_line_join_name(command_line_join_output* join, string name) {
    bool32 quoted = command_line_argument_needs_quotes(name);
    usize position = 0;

    if (quoted) {
        command_line_join_unit(join, '"');
    }
    while (position < name.size) {
        u32 code_point;

        if (!command_line_read_code_point(name, &position, &code_point) || (code_point == 0) || (code_point == '"')) {
            return FALSE;
        }
        command_line_join_code_point(join, code_point);
    }
    if (quoted) {
        command_line_join_unit(join, '"');
    }
    return TRUE;
}

/* Writes one argument after the name. In a quoted argument, each backslash before a quotation
 * mark or before the closing quotation mark doubles, and a quotation mark gets a backslash.
 * Gives FALSE if the argument is not permitted. */
static bool32 command_line_join_argument(command_line_join_output* join, string argument) {
    bool32 quoted = command_line_argument_needs_quotes(argument);
    usize position = 0;
    usize backslashes = 0;

    if (quoted) {
        command_line_join_unit(join, '"');
    }
    while (position < argument.size) {
        u32 code_point;

        if (!command_line_read_code_point(argument, &position, &code_point) || (code_point == 0)) {
            return FALSE;
        }
        if (code_point == '\\') {
            backslashes += 1;
            continue;
        }
        if (quoted && (code_point == '"')) {
            command_line_join_repeat(join, '\\', (backslashes * 2) + 1);
        } else {
            command_line_join_repeat(join, '\\', backslashes);
        }
        backslashes = 0;
        command_line_join_code_point(join, code_point);
    }
    command_line_join_repeat(join, '\\', quoted ? (backslashes * 2) : backslashes);
    if (quoted) {
        command_line_join_unit(join, '"');
    }
    return TRUE;
}

/* Adds the bound of one argument to the bound. Gives FALSE with the error code if the argument
 * is not permitted or if the bound is too large. The bound stays at `USIZE_MAX / 4` or below, thus
 * the size of the units in bytes fits in a `usize`. */
static bool32 command_line_join_bound_add(usize* bound, string argument) {
    usize limit = (USIZE_MAX / 4) - 3;

    if ((argument.data == NULL) && (argument.size > 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if ((argument.size > (limit / 2)) || (*bound > (limit - (argument.size * 2)))) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return FALSE;
    }
    *bound += (argument.size * 2) + 3;
    return TRUE;
}

/* Examines the arguments, and makes sure that the number of units fits in a `usize`. One byte of
 * UTF-8 gives no more than one unit. A backslash can double, and each argument gets a space and
 * two quotation marks. Gives FALSE with the error code if the arguments are not permitted. */
static bool32 command_line_join_examine(string name, string_list arguments) {
    usize bound = 1;

    if ((arguments.data == NULL) && (arguments.size > 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (!command_line_join_bound_add(&bound, name)) {
        return FALSE;
    }
    for (usize index = 0; index < arguments.size; index += 1) {
        if (!command_line_join_bound_add(&bound, arguments.data[index])) {
            return FALSE;
        }
    }
    return TRUE;
}

/* Writes or counts the command line. Gives FALSE with the error code if an argument is not
 * permitted. */
static bool32 command_line_join_write(command_line_join_output* join, string name, string_list arguments) {
    if (!command_line_join_name(join, name)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    for (usize index = 0; index < arguments.size; index += 1) {
        command_line_join_unit(join, ' ');
        if (!command_line_join_argument(join, arguments.data[index])) {
            error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            return FALSE;
        }
    }
    command_line_join_unit(join, 0);
    return TRUE;
}

usize command_line_join_size(string name, string_list arguments) {
    command_line_join_output join;

    if (!command_line_join_examine(name, arguments)) {
        return COMMAND_LINE_SIZE_INVALID;
    }
    join.units = NULL;
    join.count = 0;
    if (!command_line_join_write(&join, name, arguments)) {
        return COMMAND_LINE_SIZE_INVALID;
    }
    return join.count * sizeof(u16);
}

/* Tells if the first bytes of a block overlap the name, the list, or an argument. */
static bool32 command_line_join_overlaps(span block, usize size, string name, string_list arguments) {
    if (memory_overlap(name.data, name.size, block.data, size) ||
        memory_overlap(arguments.data, arguments.size * sizeof(string), block.data, size)) {
        return TRUE;
    }
    for (usize index = 0; index < arguments.size; index += 1) {
        if (memory_overlap(arguments.data[index].data, arguments.data[index].size, block.data, size)) {
            return TRUE;
        }
    }
    return FALSE;
}

const u16* command_line_join(span destination, string name, string_list arguments) {
    command_line_join_output join;
    usize size;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return NULL;
    }
    size = command_line_join_size(name, arguments);
    if (size == COMMAND_LINE_SIZE_INVALID) {
        return NULL;
    }
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return NULL;
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(u16)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return NULL;
    }
    if (command_line_join_overlaps(destination, size, name, arguments)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return NULL;
    }
    join.units = (u16*)destination.data;
    join.count = 0;
    command_line_join_write(&join, name, arguments);
    return join.units;
}

const u16* command_line_join_in_arena(arena* memory, string name, string_list arguments) {
    usize size = command_line_join_size(name, arguments);
    span rest = arena_get_free(memory);
    command_line_join_output join;

    if (size == COMMAND_LINE_SIZE_INVALID) {
        return NULL;
    }
    if (command_line_join_overlaps(rest, rest.size, name, arguments)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return NULL;
    }
    join.units = (u16*)arena_allocate_uninitialized(memory, size, COMPILER_ALIGN_OF(u16));
    join.count = 0;
    if (join.units != NULL) {
        command_line_join_write(&join, name, arguments);
    }
    return join.units;
}
