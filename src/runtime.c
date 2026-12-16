/**
 * @file
 * The functions that the output of the C compiler needs at link time. The library exports them,
 * thus the code of each image that uses the library calls these copies.
 *
 * The size parameters have the size type of the compiler and not `usize`. On some 32-bit
 * platforms the two are different types that have the same size.
 *
 * The functions of runtime.h use only operations that need no helper function on a 32-bit
 * processor. These operations are 32-bit integer arithmetic without division, and
 * floating-point arithmetic with 32-bit integers. Thus a helper function cannot call itself.
 */

#include "shmo/runtime.h"

/* ---------------------------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------------------------ */

#if PLATFORM_OS_MACOS
COMPILER_HELPER_EXPORT void bzero(void* destination, COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_GNU(bzero)(void* destination, COMPILER_SIZE_TYPE size);
#endif

#if COMPILER_HELPERS_ARM
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memcpy)(void* destination, const void* source, COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memcpy4)(void* destination, const void* source,
                                                         COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memcpy8)(void* destination, const void* source,
                                                         COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memmove)(void* destination, const void* source,
                                                         COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memmove4)(void* destination, const void* source,
                                                          COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memmove8)(void* destination, const void* source,
                                                          COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memset)(void* destination, COMPILER_SIZE_TYPE size, int value);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memset4)(void* destination, COMPILER_SIZE_TYPE size, int value);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memset8)(void* destination, COMPILER_SIZE_TYPE size, int value);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memclr)(void* destination, COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memclr4)(void* destination, COMPILER_SIZE_TYPE size);
COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memclr8)(void* destination, COMPILER_SIZE_TYPE size);
#endif

COMPILER_RUNTIME_BEGIN

/*
 * Some compilers cannot optimize the loops of this region. Such a compiler has processor instructions for the
 * fill, and for the copy from the first byte to the last byte. Refer to `COMPILER_HAS_BYTE_INSTRUCTIONS`.
 */

void* memcpy(void* destination, const void* source, COMPILER_SIZE_TYPE size) {
#if COMPILER_HAS_BYTE_INSTRUCTIONS
    COMPILER_BYTES_COPY(destination, source, size);
#else
    u8* to = (u8*)destination;
    const u8* from = (const u8*)source;

    for (usize index = 0; index < size; index += 1) {
        to[index] = from[index];
    }
#endif
    return destination;
}

void* memmove(void* destination, const void* source, COMPILER_SIZE_TYPE size) {
    u8* to = (u8*)destination;
    const u8* from = (const u8*)source;

    if ((uptr)to <= (uptr)from) {
#if COMPILER_HAS_BYTE_INSTRUCTIONS
        COMPILER_BYTES_COPY(to, from, size);
#else
        for (usize index = 0; index < size; index += 1) {
            to[index] = from[index];
        }
#endif
    } else {
        for (usize index = size; index > 0; index -= 1) {
            to[index - 1] = from[index - 1];
        }
    }
    return destination;
}

void* memset(void* destination, int value, COMPILER_SIZE_TYPE size) {
#if COMPILER_HAS_BYTE_INSTRUCTIONS
    COMPILER_BYTES_FILL(destination, value, size);
#else
    u8* to = (u8*)destination;

    for (usize index = 0; index < size; index += 1) {
        to[index] = (u8)value;
    }
#endif
    return destination;
}

int memcmp(const void* left, const void* right, COMPILER_SIZE_TYPE size) {
    const u8* first = (const u8*)left;
    const u8* second = (const u8*)right;

    for (usize index = 0; index < size; index += 1) {
        if (first[index] != second[index]) {
            return (first[index] < second[index]) ? -1 : 1;
        }
    }
    return 0;
}

#if PLATFORM_OS_MACOS

COMPILER_HELPER_EXPORT void bzero(void* destination, COMPILER_SIZE_TYPE size) { memset(destination, 0, size); }

COMPILER_HELPER_EXPORT void COMPILER_HELPER_GNU(bzero)(void* destination, COMPILER_SIZE_TYPE size) {
    memset(destination, 0, size);
}

#endif

#if COMPILER_HELPERS_ARM

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memcpy)(void* destination, const void* source,
                                                        COMPILER_SIZE_TYPE size) {
    memcpy(destination, source, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memcpy4)(void* destination, const void* source,
                                                         COMPILER_SIZE_TYPE size) {
    memcpy(destination, source, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memcpy8)(void* destination, const void* source,
                                                         COMPILER_SIZE_TYPE size) {
    memcpy(destination, source, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memmove)(void* destination, const void* source,
                                                         COMPILER_SIZE_TYPE size) {
    memmove(destination, source, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memmove4)(void* destination, const void* source,
                                                          COMPILER_SIZE_TYPE size) {
    memmove(destination, source, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memmove8)(void* destination, const void* source,
                                                          COMPILER_SIZE_TYPE size) {
    memmove(destination, source, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memset)(void* destination, COMPILER_SIZE_TYPE size, int value) {
    memset(destination, value, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memset4)(void* destination, COMPILER_SIZE_TYPE size, int value) {
    memset(destination, value, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memset8)(void* destination, COMPILER_SIZE_TYPE size, int value) {
    memset(destination, value, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memclr)(void* destination, COMPILER_SIZE_TYPE size) {
    memset(destination, 0, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memclr4)(void* destination, COMPILER_SIZE_TYPE size) {
    memset(destination, 0, size);
}

COMPILER_HELPER_EXPORT void COMPILER_HELPER_ARM(memclr8)(void* destination, COMPILER_SIZE_TYPE size) {
    memset(destination, 0, size);
}

#endif

COMPILER_RUNTIME_END

/* ---------------------------------------------------------------------------------------------
 * 64-bit integers as two 32-bit words
 * ------------------------------------------------------------------------------------------ */

#define RUNTIME_WORD_FIRST 0
#define RUNTIME_WORD_SECOND 1

#if PLATFORM_ENDIAN_LITTLE
#define RUNTIME_WORD_LOW RUNTIME_WORD_FIRST
#define RUNTIME_WORD_HIGH RUNTIME_WORD_SECOND
#else
#define RUNTIME_WORD_LOW RUNTIME_WORD_SECOND
#define RUNTIME_WORD_HIGH RUNTIME_WORD_FIRST
#endif

#define RUNTIME_HALF_MASK 0xFFFFu
#define RUNTIME_TWO_POWER_16 65536.0
#define RUNTIME_TWO_POWER_32 4294967296.0
#define RUNTIME_TWO_POWER_64 18446744073709551616.0

/* A union gives the two words without a 64-bit shift. Some compilers call a helper function
 * for each 64-bit shift. */
typedef union RuntimeWords {
    u64 value;
    u32 words[2];
} RuntimeWords;

static u32 runtime_word_low_read(u64 value) {
    RuntimeWords parts;

    parts.value = value;
    return parts.words[RUNTIME_WORD_LOW];
}

static u32 runtime_word_high_read(u64 value) {
    RuntimeWords parts;

    parts.value = value;
    return parts.words[RUNTIME_WORD_HIGH];
}

static u64 runtime_words_join(u32 high, u32 low) {
    RuntimeWords parts;

    parts.words[RUNTIME_WORD_LOW] = low;
    parts.words[RUNTIME_WORD_HIGH] = high;
    return parts.value;
}

static u32 runtime_i32_magnitude(i32 value) { return (value < 0) ? (0u - (u32)value) : (u32)value; }

static u64 runtime_i64_magnitude(i64 value) { return (value < 0) ? (0u - (u64)value) : (u64)value; }

/* ---------------------------------------------------------------------------------------------
 * Division
 * ------------------------------------------------------------------------------------------ */

u32 runtime_u32_divide(u32 dividend, u32 divisor, u32* remainder) {
    u32 quotient = 0;
    u32 rest = 0;

    ASSERT_ALWAYS(divisor != 0);
    for (u32 index = 0; index < 32; index += 1) {
        rest = (rest << 1) | (dividend >> 31);
        dividend <<= 1;
        quotient <<= 1;
        if (rest >= divisor) {
            rest -= divisor;
            quotient |= 1;
        }
    }
    if (remainder != NULL) {
        *remainder = rest;
    }
    return quotient;
}

i32 runtime_i32_divide(i32 dividend, i32 divisor, i32* remainder) {
    u32 rest;
    u32 quotient = runtime_u32_divide(runtime_i32_magnitude(dividend), runtime_i32_magnitude(divisor), &rest);

    if (remainder != NULL) {
        *remainder = (dividend < 0) ? (i32)(0u - rest) : (i32)rest;
    }
    return ((dividend < 0) != (divisor < 0)) ? (i32)(0u - quotient) : (i32)quotient;
}

u64 runtime_u64_divide(u64 dividend, u64 divisor, u64* remainder) {
    u32 dividendHigh = runtime_word_high_read(dividend);
    u32 dividendLow = runtime_word_low_read(dividend);
    u32 divisorHigh = runtime_word_high_read(divisor);
    u32 divisorLow = runtime_word_low_read(divisor);
    u32 quotientHigh = 0;
    u32 quotientLow = 0;
    u32 restHigh = 0;
    u32 restLow = 0;

    ASSERT_ALWAYS((divisorHigh | divisorLow) != 0);
    if ((dividendHigh | divisorHigh) == 0) {
        quotientLow = runtime_u32_divide(dividendLow, divisorLow, &restLow);
    } else {
        for (u32 index = 0; index < 64; index += 1) {
            restHigh = (restHigh << 1) | (restLow >> 31);
            restLow = (restLow << 1) | (dividendHigh >> 31);
            dividendHigh = (dividendHigh << 1) | (dividendLow >> 31);
            dividendLow <<= 1;
            quotientHigh = (quotientHigh << 1) | (quotientLow >> 31);
            quotientLow <<= 1;
            if ((restHigh > divisorHigh) || ((restHigh == divisorHigh) && (restLow >= divisorLow))) {
                u32 borrow = (restLow < divisorLow) ? 1u : 0u;

                restLow -= divisorLow;
                restHigh -= divisorHigh + borrow;
                quotientLow |= 1;
            }
        }
    }
    if (remainder != NULL) {
        *remainder = runtime_words_join(restHigh, restLow);
    }
    return runtime_words_join(quotientHigh, quotientLow);
}

i64 runtime_i64_divide(i64 dividend, i64 divisor, i64* remainder) {
    u64 rest;
    u64 quotient = runtime_u64_divide(runtime_i64_magnitude(dividend), runtime_i64_magnitude(divisor), &rest);

    if (remainder != NULL) {
        *remainder = (dividend < 0) ? (i64)(0u - rest) : (i64)rest;
    }
    return ((dividend < 0) != (divisor < 0)) ? (i64)(0u - quotient) : (i64)quotient;
}

/* ---------------------------------------------------------------------------------------------
 * Multiplication
 * ------------------------------------------------------------------------------------------ */

/* Each factor has two 16-bit halves. Thus each product of two halves is not larger than 32 bits. */
static u64 runtime_u32_multiply_wide(u32 left, u32 right) {
    u32 leftLow = left & RUNTIME_HALF_MASK;
    u32 leftHigh = left >> 16;
    u32 rightLow = right & RUNTIME_HALF_MASK;
    u32 rightHigh = right >> 16;
    u32 lowLow = leftLow * rightLow;
    u32 lowHigh = leftLow * rightHigh;
    u32 highLow = leftHigh * rightLow;
    u32 highHigh = leftHigh * rightHigh;
    u32 middle = (lowLow >> 16) + (lowHigh & RUNTIME_HALF_MASK) + (highLow & RUNTIME_HALF_MASK);
    u32 low = (lowLow & RUNTIME_HALF_MASK) | (middle << 16);
    u32 high = highHigh + (lowHigh >> 16) + (highLow >> 16) + (middle >> 16);

    return runtime_words_join(high, low);
}

u64 runtime_u64_multiply(u64 left, u64 right) {
    u32 leftHigh = runtime_word_high_read(left);
    u32 leftLow = runtime_word_low_read(left);
    u32 rightHigh = runtime_word_high_read(right);
    u32 rightLow = runtime_word_low_read(right);
    u64 product = runtime_u32_multiply_wide(leftLow, rightLow);
    u32 high = runtime_word_high_read(product) + leftLow * rightHigh + leftHigh * rightLow;

    return runtime_words_join(high, runtime_word_low_read(product));
}

/* ---------------------------------------------------------------------------------------------
 * Shifts
 * ------------------------------------------------------------------------------------------ */

u64 runtime_u64_shift_left(u64 value, u32 count) {
    u32 high = runtime_word_high_read(value);
    u32 low = runtime_word_low_read(value);

    if (count >= 64) {
        return 0;
    }
    if (count >= 32) {
        high = low << (count - 32);
        low = 0;
    } else if (count > 0) {
        high = (high << count) | (low >> (32 - count));
        low <<= count;
    }
    return runtime_words_join(high, low);
}

u64 runtime_u64_shift_right(u64 value, u32 count) {
    u32 high = runtime_word_high_read(value);
    u32 low = runtime_word_low_read(value);

    if (count >= 64) {
        return 0;
    }
    if (count >= 32) {
        low = high >> (count - 32);
        high = 0;
    } else if (count > 0) {
        low = (low >> count) | (high << (32 - count));
        high >>= count;
    }
    return runtime_words_join(high, low);
}

i64 runtime_i64_shift_right(i64 value, u32 count) {
    u32 high = runtime_word_high_read((u64)value);
    u32 low = runtime_word_low_read((u64)value);
    u32 sign = ((high >> 31) != 0) ? U32_MAX : 0u;

    if (count >= 64) {
        low = sign;
        high = sign;
    } else if (count > 32) {
        low = (high >> (count - 32)) | (sign << (64 - count));
        high = sign;
    } else if (count == 32) {
        low = high;
        high = sign;
    } else if (count > 0) {
        low = (low >> count) | (high << (32 - count));
        high = (high >> count) | (sign << (32 - count));
    }
    return (i64)runtime_words_join(high, low);
}

/* ---------------------------------------------------------------------------------------------
 * Conversions between integers and floating-point numbers
 *
 * These functions change only signed 32-bit integers with the processor. All processors that
 * have floating-point instructions can do that change.
 * ------------------------------------------------------------------------------------------ */

static f64 runtime_u32_to_f64(u32 value) {
    return (f64)(i32)(value >> 16) * RUNTIME_TWO_POWER_16 + (f64)(i32)(value & RUNTIME_HALF_MASK);
}

/* The value must be zero or more, and less than 2 to the power of 32. */
static u32 runtime_f64_to_u32(f64 value) {
    u32 high = (u32)(i32)(value * (1.0 / RUNTIME_TWO_POWER_16));
    f64 rest = value - (f64)(i32)high * RUNTIME_TWO_POWER_16;

    return (high << 16) | (u32)(i32)rest;
}

f64 runtime_u64_to_f64(u64 value) {
    f64 high = runtime_u32_to_f64(runtime_word_high_read(value));
    f64 low = runtime_u32_to_f64(runtime_word_low_read(value));

    return high * RUNTIME_TWO_POWER_32 + low;
}

f64 runtime_i64_to_f64(i64 value) {
    f64 magnitude = runtime_u64_to_f64(runtime_i64_magnitude(value));

    return (value < 0) ? -magnitude : magnitude;
}

f32 runtime_u64_to_f32(u64 value) {
    u32 high = runtime_word_high_read(value);
    u32 low = runtime_word_low_read(value);

    /* An f64 holds 53 bits. For a larger value, one bit records that the removed bits are
     * not zero. Then the change to f32 rounds one time only, and in the correct direction. */
    if (((high >> 21) != 0) && ((low & 0x7FFu) != 0)) {
        low = (low & ~0x7FFu) | 0x800u;
    }
    return (f32)runtime_u64_to_f64(runtime_words_join(high, low));
}

f32 runtime_i64_to_f32(i64 value) {
    f32 magnitude = runtime_u64_to_f32(runtime_i64_magnitude(value));

    return (value < 0) ? -magnitude : magnitude;
}

u64 runtime_f64_to_u64(f64 value) {
    u32 high;
    u32 low;

    if (!(value >= 1.0)) {
        return 0;
    }
    if (value >= RUNTIME_TWO_POWER_64) {
        return U64_MAX;
    }
    high = runtime_f64_to_u32(value * (1.0 / RUNTIME_TWO_POWER_32));
    low = runtime_f64_to_u32(value - runtime_u32_to_f64(high) * RUNTIME_TWO_POWER_32);
    return runtime_words_join(high, low);
}

i64 runtime_f64_to_i64(f64 value) {
    if (value < 0.0) {
        return (i64)(0u - runtime_f64_to_u64(-value));
    }
    return (i64)runtime_f64_to_u64(value);
}

/* ---------------------------------------------------------------------------------------------
 * Helper functions of the GCC runtime
 * ------------------------------------------------------------------------------------------ */

#if COMPILER_HELPERS_GNU

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(udivdi3)(u64 dividend, u64 divisor);
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(umoddi3)(u64 dividend, u64 divisor);
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(udivmoddi4)(u64 dividend, u64 divisor, u64* remainder);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(divdi3)(i64 dividend, i64 divisor);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(moddi3)(i64 dividend, i64 divisor);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(divmoddi4)(i64 dividend, i64 divisor, i64* remainder);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(muldi3)(i64 left, i64 right);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(ashldi3)(i64 value, int count);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(lshrdi3)(i64 value, int count);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(ashrdi3)(i64 value, int count);
COMPILER_HELPER_EXPORT f64 COMPILER_HELPER_GNU(floatdidf)(i64 value);
COMPILER_HELPER_EXPORT f32 COMPILER_HELPER_GNU(floatdisf)(i64 value);
COMPILER_HELPER_EXPORT f64 COMPILER_HELPER_GNU(floatundidf)(u64 value);
COMPILER_HELPER_EXPORT f32 COMPILER_HELPER_GNU(floatundisf)(u64 value);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(fixdfdi)(f64 value);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(fixsfdi)(f32 value);
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(fixunsdfdi)(f64 value);
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(fixunssfdi)(f32 value);

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(udivdi3)(u64 dividend, u64 divisor) {
    return runtime_u64_divide(dividend, divisor, NULL);
}

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(umoddi3)(u64 dividend, u64 divisor) {
    u64 remainder;

    runtime_u64_divide(dividend, divisor, &remainder);
    return remainder;
}

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(udivmoddi4)(u64 dividend, u64 divisor, u64* remainder) {
    return runtime_u64_divide(dividend, divisor, remainder);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(divdi3)(i64 dividend, i64 divisor) {
    return runtime_i64_divide(dividend, divisor, NULL);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(moddi3)(i64 dividend, i64 divisor) {
    i64 remainder;

    runtime_i64_divide(dividend, divisor, &remainder);
    return remainder;
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(divmoddi4)(i64 dividend, i64 divisor, i64* remainder) {
    return runtime_i64_divide(dividend, divisor, remainder);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(muldi3)(i64 left, i64 right) {
    return (i64)runtime_u64_multiply((u64)left, (u64)right);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(ashldi3)(i64 value, int count) {
    return (i64)runtime_u64_shift_left((u64)value, (u32)count);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(lshrdi3)(i64 value, int count) {
    return (i64)runtime_u64_shift_right((u64)value, (u32)count);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(ashrdi3)(i64 value, int count) {
    return runtime_i64_shift_right(value, (u32)count);
}

COMPILER_HELPER_EXPORT f64 COMPILER_HELPER_GNU(floatdidf)(i64 value) { return runtime_i64_to_f64(value); }

COMPILER_HELPER_EXPORT f32 COMPILER_HELPER_GNU(floatdisf)(i64 value) { return runtime_i64_to_f32(value); }

COMPILER_HELPER_EXPORT f64 COMPILER_HELPER_GNU(floatundidf)(u64 value) { return runtime_u64_to_f64(value); }

COMPILER_HELPER_EXPORT f32 COMPILER_HELPER_GNU(floatundisf)(u64 value) { return runtime_u64_to_f32(value); }

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(fixdfdi)(f64 value) { return runtime_f64_to_i64(value); }

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_GNU(fixsfdi)(f32 value) { return runtime_f64_to_i64((f64)value); }

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(fixunsdfdi)(f64 value) { return runtime_f64_to_u64(value); }

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_GNU(fixunssfdi)(f32 value) { return runtime_f64_to_u64((f64)value); }

#endif

/* ---------------------------------------------------------------------------------------------
 * Helper functions of the ARM run-time ABI
 * ------------------------------------------------------------------------------------------ */

#if COMPILER_HELPERS_ARM

COMPILER_HELPER_EXPORT u32 COMPILER_HELPER_ARM(uidiv)(u32 dividend, u32 divisor);
COMPILER_HELPER_EXPORT i32 COMPILER_HELPER_ARM(idiv)(i32 dividend, i32 divisor);
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_ARM(uidivmod)(u32 dividend, u32 divisor);
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_ARM(idivmod)(i32 dividend, i32 divisor);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(lmul)(i64 left, i64 right);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(llsl)(i64 value, int count);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(llsr)(i64 value, int count);
COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(lasr)(i64 value, int count);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f64 COMPILER_HELPER_ARM(l2d)(i64 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f32 COMPILER_HELPER_ARM(l2f)(i64 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f64 COMPILER_HELPER_ARM(ul2d)(u64 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f32 COMPILER_HELPER_ARM(ul2f)(u64 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL i64 COMPILER_HELPER_ARM(d2lz)(f64 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL i64 COMPILER_HELPER_ARM(f2lz)(f32 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL u64 COMPILER_HELPER_ARM(d2ulz)(f64 value);
COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL u64 COMPILER_HELPER_ARM(f2ulz)(f32 value);

COMPILER_HELPER_EXPORT u32 COMPILER_HELPER_ARM(uidiv)(u32 dividend, u32 divisor) {
    return runtime_u32_divide(dividend, divisor, NULL);
}

COMPILER_HELPER_EXPORT i32 COMPILER_HELPER_ARM(idiv)(i32 dividend, i32 divisor) {
    return runtime_i32_divide(dividend, divisor, NULL);
}

/* The quotient goes into the first register of the result, and the remainder into the second.
 * The first word of a 64-bit result in memory is the first register on all ARM byte orders. */
COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_ARM(uidivmod)(u32 dividend, u32 divisor) {
    RuntimeWords result;

    result.words[RUNTIME_WORD_FIRST] = runtime_u32_divide(dividend, divisor, &result.words[RUNTIME_WORD_SECOND]);
    return result.value;
}

COMPILER_HELPER_EXPORT u64 COMPILER_HELPER_ARM(idivmod)(i32 dividend, i32 divisor) {
    RuntimeWords result;
    i32 remainder;

    result.words[RUNTIME_WORD_FIRST] = (u32)runtime_i32_divide(dividend, divisor, &remainder);
    result.words[RUNTIME_WORD_SECOND] = (u32)remainder;
    return result.value;
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(lmul)(i64 left, i64 right) {
    return (i64)runtime_u64_multiply((u64)left, (u64)right);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(llsl)(i64 value, int count) {
    return (i64)runtime_u64_shift_left((u64)value, (u32)count);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(llsr)(i64 value, int count) {
    return (i64)runtime_u64_shift_right((u64)value, (u32)count);
}

COMPILER_HELPER_EXPORT i64 COMPILER_HELPER_ARM(lasr)(i64 value, int count) {
    return runtime_i64_shift_right(value, (u32)count);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f64 COMPILER_HELPER_ARM(l2d)(i64 value) {
    return runtime_i64_to_f64(value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f32 COMPILER_HELPER_ARM(l2f)(i64 value) {
    return runtime_i64_to_f32(value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f64 COMPILER_HELPER_ARM(ul2d)(u64 value) {
    return runtime_u64_to_f64(value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL f32 COMPILER_HELPER_ARM(ul2f)(u64 value) {
    return runtime_u64_to_f32(value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL i64 COMPILER_HELPER_ARM(d2lz)(f64 value) {
    return runtime_f64_to_i64(value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL i64 COMPILER_HELPER_ARM(f2lz)(f32 value) {
    return runtime_f64_to_i64((f64)value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL u64 COMPILER_HELPER_ARM(d2ulz)(f64 value) {
    return runtime_f64_to_u64(value);
}

COMPILER_HELPER_EXPORT COMPILER_HELPER_ARM_CALL u64 COMPILER_HELPER_ARM(f2ulz)(f32 value) {
    return runtime_f64_to_u64((f64)value);
}

#endif

/* ---------------------------------------------------------------------------------------------
 * Helper functions of the Microsoft runtime for 32-bit x86
 *
 * Clang calls only these four functions, and it calls them as C functions. MSVC calls more
 * functions and has special rules for the registers. runtime_msvc_x86.asm defines the
 * functions for MSVC.
 * ------------------------------------------------------------------------------------------ */

#if COMPILER_HELPERS_MSVC && COMPILER_CLANG

i64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(alldiv)(i64 dividend, i64 divisor);
i64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(allrem)(i64 dividend, i64 divisor);
u64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(aulldiv)(u64 dividend, u64 divisor);
u64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(aullrem)(u64 dividend, u64 divisor);

COMPILER_HELPER_MSVC_ALIAS(alldiv, 16)
COMPILER_HELPER_MSVC_ALIAS(allrem, 16)
COMPILER_HELPER_MSVC_ALIAS(aulldiv, 16)
COMPILER_HELPER_MSVC_ALIAS(aullrem, 16)

i64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(alldiv)(i64 dividend, i64 divisor) {
    return runtime_i64_divide(dividend, divisor, NULL);
}

i64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(allrem)(i64 dividend, i64 divisor) {
    i64 remainder;

    runtime_i64_divide(dividend, divisor, &remainder);
    return remainder;
}

u64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(aulldiv)(u64 dividend, u64 divisor) {
    return runtime_u64_divide(dividend, divisor, NULL);
}

u64 COMPILER_HELPER_MSVC_CALL COMPILER_HELPER_MSVC(aullrem)(u64 dividend, u64 divisor) {
    u64 remainder;

    runtime_u64_divide(dividend, divisor, &remainder);
    return remainder;
}

#endif
