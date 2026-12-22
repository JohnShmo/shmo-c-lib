#ifndef SHMO_COMMAND_LINE_H
#define SHMO_COMMAND_LINE_H

/**
 * @file
 * Operations on the command line of a Windows process.
 *
 * Windows gives a process its arguments as one text in UTF-16. The process divides the text.
 * These functions divide it with the rules of the Microsoft C runtime library, and they give
 * each argument in UTF-8.
 *
 * The functions obey the interface rules. A function that fails sets the error code of the
 * thread, and it does not write to the destination. Refer to error_code.h.
 *
 * A function that has the suffix `_in_arena` does the same work, but it takes the memory for
 * its result from an arena. Refer to docs/interface-rules.md.
 */

#include "shmo/arena.h"
#include "shmo/base.h"
#include "shmo/memory_utilities.h"
#include "shmo/string_utilities.h"

/** The result of a size function or of a count function that fails. */
#define COMMAND_LINE_SIZE_INVALID USIZE_MAX

/**
 * Gives the number of arguments in a command line.
 *
 * @param text The command line in UTF-16. It can be `NULL` only if `size` is zero.
 * @param size The number of 16-bit units in the command line, without a terminator.
 * @return The number of arguments, or `COMMAND_LINE_SIZE_INVALID` on failure. The number is
 *         not smaller than 1, because the name of the program is always an argument.
 */
SHMO_API usize command_line_split_count(const u16* text, usize size);

/**
 * Gives the size of the destination that `command_line_split` needs.
 *
 * @param text The command line in UTF-16. It can be `NULL` only if `size` is zero.
 * @param size The number of 16-bit units in the command line, without a terminator.
 * @return The number of bytes, or `COMMAND_LINE_SIZE_INVALID` on failure.
 */
SHMO_API usize command_line_split_size(const u16* text, usize size);

/**
 * Divides a command line into its arguments.
 *
 * The function writes one `string` for each argument at the start of the destination. It
 * writes the bytes of the arguments after the `string` objects. A zero byte follows the bytes
 * of each argument, thus each argument is also a C string. The size of a `string` does not
 * include the zero byte. The first argument is the name of the program.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`.
 * It also shows that `text` is `NULL` and `size` is not zero.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the command line is too large. The size of
 * its result can then be too large for a `usize`.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an
 * address that a `string` permits.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the command line.
 *
 * @param destination The block that receives the `string` objects and the bytes of the arguments.
 * @param text The command line in UTF-16. It can be `NULL` only if `size` is zero.
 * @param size The number of 16-bit units in the command line, without a terminator.
 * @return The arguments, or a `string_list` that has `NULL` data on failure.
 */
SHMO_API string_list command_line_split(span destination, const u16* text, usize size);

/**
 * Divides a command line into its arguments, with memory from an arena. The result has the layout of the result of
 * `command_line_split`.
 *
 * @param memory The arena that gives the memory for the result.
 * @param text The command line in UTF-16. It can be `NULL` only if `size` is zero.
 * @param size The number of 16-bit units in the command line, without a terminator.
 * @return The arguments, or a `string_list` that has `NULL` data on failure.
 */
SHMO_API string_list command_line_split_in_arena(arena* memory, const u16* text, usize size);

/**
 * Gives the size of the destination that `command_line_join` needs.
 *
 * @param name The name of the program in UTF-8.
 * @param arguments The arguments after the name, in UTF-8.
 * @return The number of bytes, with the terminator, or `COMMAND_LINE_SIZE_INVALID` on failure.
 */
SHMO_API usize command_line_join_size(string name, string_list arguments);

/**
 * Makes a command line from the name of a program and its arguments. `command_line_split`
 * gives the name and the same arguments from it.
 *
 * The function writes the command line in UTF-16 at the start of the destination, and a zero
 * unit after it. An argument gets quotation marks only if it is empty, or if it contains white
 * space or a quotation mark. In a quoted argument, a quotation mark gets a backslash before it,
 * and the backslashes before a quotation mark double.
 *
 * The function can fail with these error codes.
 * The code `ERROR_CODE_ARGUMENT_INVALID` shows that the data of the destination is `NULL`, or
 * that the list has `NULL` data and strings. It also shows a text that has `NULL` data and
 * bytes, that is not correct UTF-8, or that contains a zero byte. A name that contains a
 * quotation mark is also not correct.
 * The code `ERROR_CODE_SIZE_OVERFLOW` shows that the arguments are too large. The size of the
 * result can then be too large for a `usize`.
 * The code `ERROR_CODE_SPAN_TOO_SMALL` shows that the destination has fewer bytes than the result.
 * The code `ERROR_CODE_SPAN_MISALIGNED` shows that the destination does not start at an
 * address that a `u16` permits.
 * The code `ERROR_CODE_SPAN_OVERLAP` shows that the destination overlaps the name, the list, or
 * an argument.
 *
 * @param destination The block that receives the command line.
 * @param name The name of the program in UTF-8.
 * @param arguments The arguments after the name, in UTF-8.
 * @return The command line, with a zero unit after it, or `NULL` on failure.
 */
SHMO_API const u16* command_line_join(span destination, string name, string_list arguments);

/**
 * Makes a command line from the name of a program and its arguments, with memory from an arena.
 *
 * @param memory The arena that gives the memory for the result.
 * @param name The name of the program in UTF-8.
 * @param arguments The arguments after the name, in UTF-8.
 * @return The command line, with a zero unit after it, or `NULL` on failure.
 */
SHMO_API const u16* command_line_join_in_arena(arena* memory, string name, string_list arguments);

#endif
