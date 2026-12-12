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

typedef union RuntimeFloat64 {
    f64 value;
    u64 bits;
} RuntimeFloat64;

typedef union RuntimeFloat32 {
    f32 value;
    u32 bits;
} RuntimeFloat32;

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
    RuntimeFloat64 left;
    RuntimeFloat64 right;
    RuntimeFloat64 result;
    u64 leftMagnitude;
    u64 rightMagnitude;
    u64 leftMantissa;
    u64 rightMantissa;
    i32 leftExponent;
    i32 rightExponent;

    left.value = dividend;
    right.value = divisor;
    leftMagnitude = left.bits & ~RUNTIME_F64_SIGN;
    rightMagnitude = right.bits & ~RUNTIME_F64_SIGN;
    if ((rightMagnitude == 0) || (rightMagnitude > RUNTIME_F64_INFINITY) || (leftMagnitude >= RUNTIME_F64_INFINITY)) {
        return (dividend * divisor) / (dividend * divisor);
    }
    if (leftMagnitude <= rightMagnitude) {
        return (leftMagnitude == rightMagnitude) ? dividend * 0.0 : dividend;
    }

    leftMantissa = runtime_f64_mantissa_get(leftMagnitude, &leftExponent);
    rightMantissa = runtime_f64_mantissa_get(rightMagnitude, &rightExponent);

    /* A long division of the two mantissas. After each step the left mantissa is less than two
     * times the right mantissa, thus it has 54 bits at most. */
    for (;;) {
        if (leftMantissa >= rightMantissa) {
            leftMantissa -= rightMantissa;
            if (leftMantissa == 0) {
                return dividend * 0.0;
            }
        }
        if (leftExponent == rightExponent) {
            break;
        }
        leftMantissa <<= 1;
        leftExponent -= 1;
    }

    while ((leftMantissa & RUNTIME_F64_IMPLICIT) == 0) {
        leftMantissa <<= 1;
        leftExponent -= 1;
    }
    if (leftExponent > 0) {
        result.bits = ((u64)leftExponent << RUNTIME_F64_FRACTION_BITS) | (leftMantissa & ~RUNTIME_F64_IMPLICIT);
    } else {
        /* The remainder is less than the divisor, thus a subnormal result loses no bit. */
        result.bits = leftMantissa >> (u32)(1 - leftExponent);
    }
    result.bits |= left.bits & RUNTIME_F64_SIGN;
    return result.value;
}

f32 runtime_f32_remainder(f32 dividend, f32 divisor) {
    RuntimeFloat32 left;
    RuntimeFloat32 right;
    RuntimeFloat32 result;
    u32 leftMagnitude;
    u32 rightMagnitude;
    u32 leftMantissa;
    u32 rightMantissa;
    i32 leftExponent;
    i32 rightExponent;

    left.value = dividend;
    right.value = divisor;
    leftMagnitude = left.bits & ~RUNTIME_F32_SIGN;
    rightMagnitude = right.bits & ~RUNTIME_F32_SIGN;
    if ((rightMagnitude == 0) || (rightMagnitude > RUNTIME_F32_INFINITY) || (leftMagnitude >= RUNTIME_F32_INFINITY)) {
        return (dividend * divisor) / (dividend * divisor);
    }
    if (leftMagnitude <= rightMagnitude) {
        return (leftMagnitude == rightMagnitude) ? dividend * 0.0f : dividend;
    }

    leftMantissa = runtime_f32_mantissa_get(leftMagnitude, &leftExponent);
    rightMantissa = runtime_f32_mantissa_get(rightMagnitude, &rightExponent);

    for (;;) {
        if (leftMantissa >= rightMantissa) {
            leftMantissa -= rightMantissa;
            if (leftMantissa == 0) {
                return dividend * 0.0f;
            }
        }
        if (leftExponent == rightExponent) {
            break;
        }
        leftMantissa <<= 1;
        leftExponent -= 1;
    }

    while ((leftMantissa & RUNTIME_F32_IMPLICIT) == 0) {
        leftMantissa <<= 1;
        leftExponent -= 1;
    }
    if (leftExponent > 0) {
        result.bits = ((u32)leftExponent << RUNTIME_F32_FRACTION_BITS) | (leftMantissa & ~RUNTIME_F32_IMPLICIT);
    } else {
        result.bits = leftMantissa >> (u32)(1 - leftExponent);
    }
    result.bits |= left.bits & RUNTIME_F32_SIGN;
    return result.value;
}
