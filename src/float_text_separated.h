#ifndef SHMO_FLOAT_TEXT_SEPARATED_H
#define SHMO_FLOAT_TEXT_SEPARATED_H

/**
 * @file
 * Floating-point numbers as text, with a separator between the digits.
 *
 * Only the source files of the library include this header.
 */

#include "shmo/base.h"
#include "shmo/float_text.h"
#include "shmo/string_utilities.h"

/**
 * Reads a floating-point number from a text, as `float_text_decode` does. The digits of the text can have a separator
 * between them, such as `1_000.5`. The function skips each separator. It does not examine the places of the
 * separators.
 *
 * @param text The text. The function reads all of its bytes.
 * @param separator The separator, or zero for a text that has none.
 * @param format The format of the value.
 * @param value Receives the value. It does not change on failure.
 * @return `TRUE` on success, or `FALSE` on failure.
 */
bool32 float_text_decode_separated(string text, u8 separator, float_text_format format, float_text_value* value);

#endif
