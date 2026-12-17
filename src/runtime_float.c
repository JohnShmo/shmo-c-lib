/**
 * @file
 * The remainder of a floating-point division. C has no operator for it, and an image without
 * the C runtime library has no function `fmod`.
 *
 * The functions calculate with the bits of the numbers. Thus the result is exact, and it is the
 * same on each processor. On a 32-bit processor, these functions can use the helper functions of
 * the library for 64-bit integers.
 */

#include "shmo/runtime.h"

typedef union runtime_float64 {
    f64 value;
    u64 bits;
} runtime_float64;

typedef union runtime_float32 {
    f32 value;
    u32 bits;
} runtime_float32;

#define RUNTIME_F64_SIGN 0x8000000000000000u
#define RUNTIME_F64_INFINITY 0x7FF0000000000000u
#define RUNTIME_F64_IMPLICIT 0x0010000000000000u
#define RUNTIME_F64_FRACTION_BITS 52

#define RUNTIME_F32_SIGN 0x80000000u
#define RUNTIME_F32_INFINITY 0x7F800000u
#define RUNTIME_F32_IMPLICIT 0x00800000u
#define RUNTIME_F32_FRACTION_BITS 23

/* Gives the mantissa of a finite number that is not zero, with the implicit bit set. A subnormal
 * number moves to the left until it has that bit. The exponent then becomes smaller than 1. */
static u64 runtime_f64_mantissa_get(u64 magnitude, i32* exponent) {
    u64 mantissa = magnitude & (RUNTIME_F64_IMPLICIT - 1u);

    *exponent = (i32)(magnitude >> RUNTIME_F64_FRACTION_BITS);
    if (*exponent != 0) {
        return mantissa | RUNTIME_F64_IMPLICIT;
    }
    *exponent = 1;
    while ((mantissa & RUNTIME_F64_IMPLICIT) == 0) {
        mantissa <<= 1;
        *exponent -= 1;
    }
    return mantissa;
}

static u32 runtime_f32_mantissa_get(u32 magnitude, i32* exponent) {
    u32 mantissa = magnitude & (RUNTIME_F32_IMPLICIT - 1u);

    *exponent = (i32)(magnitude >> RUNTIME_F32_FRACTION_BITS);
    if (*exponent != 0) {
        return mantissa | RUNTIME_F32_IMPLICIT;
    }
    *exponent = 1;
    while ((mantissa & RUNTIME_F32_IMPLICIT) == 0) {
        mantissa <<= 1;
        *exponent -= 1;
    }
    return mantissa;
}

f64 runtime_f64_remainder(f64 dividend, f64 divisor) {
    runtime_float64 left;
    runtime_float64 right;
    runtime_float64 result;
    u64 left_magnitude;
    u64 right_magnitude;
    u64 left_mantissa;
    u64 right_mantissa;
    i32 left_exponent;
    i32 right_exponent;

    left.value = dividend;
    right.value = divisor;
    left_magnitude = left.bits & ~RUNTIME_F64_SIGN;
    right_magnitude = right.bits & ~RUNTIME_F64_SIGN;
    if ((right_magnitude == 0) || (right_magnitude > RUNTIME_F64_INFINITY) ||
        (left_magnitude >= RUNTIME_F64_INFINITY)) {
        return (dividend * divisor) / (dividend * divisor);
    }
    if (left_magnitude <= right_magnitude) {
        return (left_magnitude == right_magnitude) ? dividend * 0.0 : dividend;
    }

    left_mantissa = runtime_f64_mantissa_get(left_magnitude, &left_exponent);
    right_mantissa = runtime_f64_mantissa_get(right_magnitude, &right_exponent);

    /* A long division of the two mantissas. After each step the left mantissa is less than two
     * times the right mantissa, thus it has 54 bits at most. */
    for (;;) {
        if (left_mantissa >= right_mantissa) {
            left_mantissa -= right_mantissa;
            if (left_mantissa == 0) {
                return dividend * 0.0;
            }
        }
        if (left_exponent == right_exponent) {
            break;
        }
        left_mantissa <<= 1;
        left_exponent -= 1;
    }

    while ((left_mantissa & RUNTIME_F64_IMPLICIT) == 0) {
        left_mantissa <<= 1;
        left_exponent -= 1;
    }
    if (left_exponent > 0) {
        result.bits = ((u64)left_exponent << RUNTIME_F64_FRACTION_BITS) | (left_mantissa & ~RUNTIME_F64_IMPLICIT);
    } else {
        /* The remainder is less than the divisor, thus a subnormal result loses no bit. */
        result.bits = left_mantissa >> (u32)(1 - left_exponent);
    }
    result.bits |= left.bits & RUNTIME_F64_SIGN;
    return result.value;
}

f32 runtime_f32_remainder(f32 dividend, f32 divisor) {
    runtime_float32 left;
    runtime_float32 right;
    runtime_float32 result;
    u32 left_magnitude;
    u32 right_magnitude;
    u32 left_mantissa;
    u32 right_mantissa;
    i32 left_exponent;
    i32 right_exponent;

    left.value = dividend;
    right.value = divisor;
    left_magnitude = left.bits & ~RUNTIME_F32_SIGN;
    right_magnitude = right.bits & ~RUNTIME_F32_SIGN;
    if ((right_magnitude == 0) || (right_magnitude > RUNTIME_F32_INFINITY) ||
        (left_magnitude >= RUNTIME_F32_INFINITY)) {
        return (dividend * divisor) / (dividend * divisor);
    }
    if (left_magnitude <= right_magnitude) {
        return (left_magnitude == right_magnitude) ? dividend * 0.0f : dividend;
    }

    left_mantissa = runtime_f32_mantissa_get(left_magnitude, &left_exponent);
    right_mantissa = runtime_f32_mantissa_get(right_magnitude, &right_exponent);

    for (;;) {
        if (left_mantissa >= right_mantissa) {
            left_mantissa -= right_mantissa;
            if (left_mantissa == 0) {
                return dividend * 0.0f;
            }
        }
        if (left_exponent == right_exponent) {
            break;
        }
        left_mantissa <<= 1;
        left_exponent -= 1;
    }

    while ((left_mantissa & RUNTIME_F32_IMPLICIT) == 0) {
        left_mantissa <<= 1;
        left_exponent -= 1;
    }
    if (left_exponent > 0) {
        result.bits = ((u32)left_exponent << RUNTIME_F32_FRACTION_BITS) | (left_mantissa & ~RUNTIME_F32_IMPLICIT);
    } else {
        result.bits = left_mantissa >> (u32)(1 - left_exponent);
    }
    result.bits |= left.bits & RUNTIME_F32_SIGN;
    return result.value;
}
