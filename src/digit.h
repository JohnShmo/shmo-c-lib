#ifndef SHMO_DIGIT_H
#define SHMO_DIGIT_H

/**
 * @file
 * The digits of numbers in a text.
 *
 * Only the source files of the library include this header.
 */

#include "shmo/base.h"

/** The value of a byte that is not a digit. It is not smaller than each base from 2 to 36. */
#define DIGIT_VALUE_NONE 36u

/** Tells if a byte is a decimal digit. */
static inline bool32 digit_is_decimal(u8 byte) { return (byte >= '0') && (byte <= '9'); }

/** Gives the value of a digit, from 0 to 35, or `DIGIT_VALUE_NONE`. The letters can be uppercase or lowercase. */
static inline u32 digit_get_value(u8 byte) {
    if (digit_is_decimal(byte)) {
        return (u32)byte - '0';
    }
    if ((byte >= 'a') && (byte <= 'z')) {
        return ((u32)byte - 'a') + 10u;
    }
    if ((byte >= 'A') && (byte <= 'Z')) {
        return ((u32)byte - 'A') + 10u;
    }
    return DIGIT_VALUE_NONE;
}

#endif
