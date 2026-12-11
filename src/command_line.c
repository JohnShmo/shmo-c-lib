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
 * has a `String` and a zero byte after its bytes. */
#define COMMAND_LINE_UNITS_MAX \
    ((COMMAND_LINE_SIZE_INVALID - 2 - sizeof(String)) / (sizeof(String) + 1 + COMMAND_LINE_UNIT_BYTES_MAX))

/* The arguments that the examination found. If the two pointers are NULL, it only counts.
 * The member `pending` is the first surrogate of a pair that waits for its partner, or zero. */
typedef struct CommandLineOutput {
    String* strings;
    char* bytes;
    usize count;
    usize size;
    u32 pending;
} CommandLineOutput;

static bool32 command_line_unit_is_space(u16 unit) { return (unit == ' ') || (unit == '\t'); }

static void command_line_byte_write(CommandLineOutput* output, u32 byte) {
    if (output->bytes != NULL) {
        output->bytes[output->size] = (char)(u8)byte;
    }
    output->size += 1;
}

static void command_line_code_point_write(CommandLineOutput* output, u32 codePoint) {
    if (codePoint < 0x80u) {
        command_line_byte_write(output, codePoint);
    } else if (codePoint < 0x800u) {
        command_line_byte_write(output, 0xC0u | (codePoint >> 6));
        command_line_byte_write(output, 0x80u | (codePoint & 0x3Fu));
    } else if (codePoint < 0x10000u) {
        command_line_byte_write(output, 0xE0u | (codePoint >> 12));
        command_line_byte_write(output, 0x80u | ((codePoint >> 6) & 0x3Fu));
        command_line_byte_write(output, 0x80u | (codePoint & 0x3Fu));
    } else {
        command_line_byte_write(output, 0xF0u | (codePoint >> 18));
        command_line_byte_write(output, 0x80u | ((codePoint >> 12) & 0x3Fu));
        command_line_byte_write(output, 0x80u | ((codePoint >> 6) & 0x3Fu));
        command_line_byte_write(output, 0x80u | (codePoint & 0x3Fu));
    }
}

/* Adds one unit of UTF-16 to the argument. A surrogate that has no partner gives the
 * replacement character. */
static void command_line_unit_write(CommandLineOutput* output, u32 unit) {
    u32 pending = output->pending;
    bool32 second = (unit >= 0xDC00u) && (unit <= 0xDFFFu);

    output->pending = 0;
    if ((pending != 0) && second) {
        command_line_code_point_write(output, 0x10000u + ((pending - 0xD800u) << 10) + (unit - 0xDC00u));
        return;
    }
    if (pending != 0) {
        command_line_code_point_write(output, COMMAND_LINE_REPLACEMENT);
    }
    if ((unit >= 0xD800u) && (unit <= 0xDBFFu)) {
        output->pending = unit;
    } else {
        command_line_code_point_write(output, second ? COMMAND_LINE_REPLACEMENT : unit);
    }
}

/* Completes the argument that has its first byte at the offset `start`. A zero byte follows the
 * bytes of the argument. The size of the argument does not include it. */
static void command_line_argument_end(CommandLineOutput* output, usize start) {
    if (output->pending != 0) {
        output->pending = 0;
        command_line_code_point_write(output, COMMAND_LINE_REPLACEMENT);
    }
    if (output->strings != NULL) {
        output->strings[output->count] = string_make(output->bytes + start, output->size - start);
    }
    output->count += 1;
    command_line_byte_write(output, 0);
}

static void command_line_examine(CommandLineOutput* output, const u16* text, usize size) {
    usize position = 0;
    usize start = 0;
    bool32 quoted = FALSE;

    /* The name of the program. A backslash has no special function here. */
    while ((position < size) && (quoted || !command_line_unit_is_space(text[position]))) {
        if (text[position] == '"') {
            quoted = !quoted;
        } else {
            command_line_unit_write(output, text[position]);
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
                command_line_unit_write(output, '\\');
            }

            if ((position == size) || (!quoted && command_line_unit_is_space(text[position]))) {
                break;
            }
            if (literal) {
                command_line_unit_write(output, text[position]);
            }
            position += 1;
        }
        command_line_argument_end(output, start);
    }
}

/* Counts the arguments and their bytes. Gives FALSE if the command line is not permitted. */
static bool32 command_line_measure(CommandLineOutput* output, const u16* text, usize size) {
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

static StringList command_line_fail(ErrorCode code) {
    error_code_set(code);
    return string_list_make(NULL, 0);
}

usize command_line_split_count(const u16* text, usize size) {
    CommandLineOutput output;

    if (!command_line_measure(&output, text, size)) {
        return COMMAND_LINE_SIZE_INVALID;
    }
    return output.count;
}

usize command_line_split_size(const u16* text, usize size) {
    CommandLineOutput output;

    if (!command_line_measure(&output, text, size)) {
        return COMMAND_LINE_SIZE_INVALID;
    }
    return (output.count * sizeof(String)) + output.size;
}

StringList command_line_split(Span destination, const u16* text, usize size) {
    CommandLineOutput output;
    usize stringsSize;
    usize total;

    if (!command_line_measure(&output, text, size)) {
        return string_list_make(NULL, 0);
    }
    stringsSize = output.count * sizeof(String);
    total = stringsSize + output.size;

    if (destination.data == NULL) {
        return command_line_fail(ERROR_CODE_ARGUMENT_INVALID);
    }
    if (destination.size < total) {
        return command_line_fail(ERROR_CODE_SPAN_TOO_SMALL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(String)) != 0) {
        return command_line_fail(ERROR_CODE_SPAN_MISALIGNED);
    }
    if (memory_overlap(text, size * sizeof(text[0]), destination.data, total)) {
        return command_line_fail(ERROR_CODE_SPAN_OVERLAP);
    }

    output.strings = (String*)destination.data;
    output.bytes = (char*)destination.data + stringsSize;
    output.count = 0;
    output.size = 0;
    command_line_examine(&output, text, size);
    return string_list_make(output.strings, output.count);
}
