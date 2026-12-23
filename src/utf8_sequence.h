#ifndef SHMO_UTF8_SEQUENCE_H
#define SHMO_UTF8_SEQUENCE_H

/**
 * @file
 * The rules for the bytes of one code point in UTF-8.
 *
 * Only the source files of the library include this header. The functions are inline, because a
 * call for each character makes the examination of a text slow.
 */

#include "shmo/base.h"

/** What the first byte of a sequence tells about the other bytes. */
typedef struct utf8_lead {
    /** The number of bytes of the sequence, or zero for a byte that starts no sequence. */
    usize size;
    /** The smallest value and the largest value of the second byte. */
    u8 low;
    u8 high;
} utf8_lead;

/** Tells if a byte continues a sequence. */
static inline bool32 utf8_byte_continues(u8 byte) { return (byte & 0xC0u) == 0x80u; }

/**
 * Gives the facts of a first byte. The ranges of the second byte exclude the overlong forms, the
 * surrogates, and the values above U+10FFFF.
 */
static inline utf8_lead utf8_lead_examine(u8 first) {
    utf8_lead lead = {0, 0x80u, 0xBFu};

    if (first < 0x80u) {
        lead.size = 1;
    } else if ((first >= 0xC2u) && (first <= 0xDFu)) {
        lead.size = 2;
    } else if ((first >= 0xE0u) && (first <= 0xEFu)) {
        lead.size = 3;
        lead.low = (first == 0xE0u) ? 0xA0u : lead.low;
        lead.high = (first == 0xEDu) ? 0x9Fu : lead.high;
    } else if ((first >= 0xF0u) && (first <= 0xF4u)) {
        lead.size = 4;
        lead.low = (first == 0xF0u) ? 0x90u : lead.low;
        lead.high = (first == 0xF4u) ? 0x8Fu : lead.high;
    }
    return lead;
}

/**
 * Gives the size of the sequence at the start of some bytes, or zero if they do not start a correct
 * sequence. There is a minimum of one byte.
 */
static inline usize utf8_sequence_size(const u8* bytes, usize remaining) {
    utf8_lead lead = utf8_lead_examine(bytes[0]);

    if (lead.size <= 1) {
        return lead.size;
    }
    if ((remaining < lead.size) || (bytes[1] < lead.low) || (bytes[1] > lead.high)) {
        return 0;
    }
    for (usize index = 2; index < lead.size; index += 1) {
        if (!utf8_byte_continues(bytes[index])) {
            return 0;
        }
    }
    return lead.size;
}

#endif
