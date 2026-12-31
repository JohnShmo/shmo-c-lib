/**
 * @file
 * The change of floating-point numbers into text, and of text into floating-point numbers.
 *
 * A decimal number of many digits holds the exact number of a text and of a floating-point
 * value. Multiplications and divisions by powers of two move a number between the two forms.
 * A digit that does not fit the decimal number only sets a mark. Thus a number that is a little
 * larger than halfway between two values still rounds in the correct direction.
 *
 * Most texts have few digits and a small exponent. For such a text, a product or a quotient of
 * integers gives the exact number, and the decimal number is not necessary.
 */

#include "shmo/float_text.h"

#include "digit.h"
#include "float_text_separated.h"
#include "shmo/error_code.h"

/* The number of digits of a decimal number. The exact value of an f64 has fewer than 800
 * significant digits. */
#define FLOAT_DECIMAL_DIGITS 800

/* The largest shift by a power of two in one step. `n * 10 + 9` fits a u32 for `n < 2^28`. */
#define FLOAT_SHIFT_STEP 28

/* A decimal point outside of this range gives the same result as the limit. */
#define FLOAT_POINT_LIMIT 1000000

/* The position of the decimal point above which a value is too large for each format, and
 * below which it is zero in each format. */
#define FLOAT_POINT_TOO_LARGE 310
#define FLOAT_POINT_ZERO (-330)

/* The decimal exponents of a text with no exponent: from -4 to 15. */
#define FLOAT_TEXT_EXPONENT_MIN (-4)
#define FLOAT_TEXT_EXPONENT_MAX 15

/* A decimal number: 0.d0 d1 d2... times 10 to the power of `point`. Each digit is 0 to 9. The
 * last digit is never 0. Zero has no digits. */
typedef struct float_decimal {
    u8 digits[FLOAT_DECIMAL_DIGITS];
    i32 count;
    i32 point;
    bool32 truncated;
} float_decimal;

/* The facts of a floating-point format. A normal value is 1.f times 2 to the power of `e`, with
 * `bias < e <= -bias`. The exponent of a subnormal value is `bias + 1`. */
typedef struct float_format_info {
    u32 fraction_bits;
    u32 exponent_bits;
    i32 bias;
} float_format_info;

static const float_format_info FLOAT_FORMATS[] = {
    {23, 8, -127},
    {52, 11, -1023},
};

/* The number of binary digits that a shift moves for a decimal point of 0 to 8 places. The
 * value stays in the decimal number with no loss of its first digit. */
static const u8 FLOAT_POINT_SHIFTS[] = {1, 3, 6, 9, 13, 16, 19, 23, 26};

static void float_decimal_trim(float_decimal* decimal) {
    while ((decimal->count > 0) && (decimal->digits[decimal->count - 1] == 0)) {
        decimal->count -= 1;
    }
    if (decimal->count == 0) {
        decimal->point = 0;
    }
}

static void float_decimal_assign(float_decimal* decimal, u64 value) {
    u8 reversed[20];
    i32 count = 0;

    while (value > 0) {
        reversed[count] = (u8)(value % 10u);
        value /= 10u;
        count += 1;
    }
    decimal->count = 0;
    while (count > 0) {
        count -= 1;
        decimal->digits[decimal->count] = reversed[count];
        decimal->count += 1;
    }
    decimal->point = decimal->count;
    decimal->truncated = FALSE;
    float_decimal_trim(decimal);
}

/* Divides the number by 2 to the power of `shift`, with 1 <= shift <= FLOAT_SHIFT_STEP. */
static void float_decimal_shift_right(float_decimal* decimal, u32 shift) {
    u32 mask = (1u << shift) - 1u;
    u32 value = 0;
    i32 read = 0;
    i32 write = 0;

    while ((value >> shift) == 0) {
        if (read < decimal->count) {
            value = value * 10u + decimal->digits[read];
        } else {
            value *= 10u;
        }
        read += 1;
    }
    decimal->point -= read - 1;

    for (; read < decimal->count; read += 1) {
        decimal->digits[write] = (u8)(value >> shift);
        write += 1;
        value = (value & mask) * 10u + decimal->digits[read];
    }
    while (value > 0) {
        u32 digit = value >> shift;

        if (write < FLOAT_DECIMAL_DIGITS) {
            decimal->digits[write] = (u8)digit;
            write += 1;
        } else if (digit > 0) {
            decimal->truncated = TRUE;
        }
        value = (value & mask) * 10u;
    }
    decimal->count = write;
    float_decimal_trim(decimal);
}

/* Multiplies the number by 2 to the power of `shift`, with 1 <= shift <= FLOAT_SHIFT_STEP.
 * The digits of the result go into a second buffer from the last digit to the first. */
static void float_decimal_shift_left(float_decimal* decimal, u32 shift) {
    u8 reversed[FLOAT_DECIMAL_DIGITS + 10];
    i32 produced = 0;
    i32 kept;
    u32 value = 0;

    for (i32 read = decimal->count - 1; read >= 0; read -= 1) {
        value += (u32)decimal->digits[read] << shift;
        reversed[produced] = (u8)(value % 10u);
        produced += 1;
        value /= 10u;
    }
    while (value > 0) {
        reversed[produced] = (u8)(value % 10u);
        produced += 1;
        value /= 10u;
    }

    kept = MIN(produced, FLOAT_DECIMAL_DIGITS);
    for (i32 index = 0; index < produced; index += 1) {
        u8 digit = reversed[produced - 1 - index];

        if (index < kept) {
            decimal->digits[index] = digit;
        } else if (digit != 0) {
            decimal->truncated = TRUE;
        }
    }
    decimal->point += produced - decimal->count;
    decimal->count = kept;
    float_decimal_trim(decimal);
}

/* Multiplies the number by 2 to the power of `shift`. A negative shift divides. */
static void float_decimal_shift(float_decimal* decimal, i32 shift) {
    if (decimal->count == 0) {
        return;
    }
    while (shift > 0) {
        i32 step = MIN(shift, FLOAT_SHIFT_STEP);

        float_decimal_shift_left(decimal, (u32)step);
        shift -= step;
    }
    while (shift < 0) {
        i32 step = MIN(-shift, FLOAT_SHIFT_STEP);

        float_decimal_shift_right(decimal, (u32)step);
        shift += step;
    }
}

/* Gives TRUE if the number rounds up when it keeps only its first `count` digits. A value
 * exactly halfway rounds to an even last digit. */
static bool32 float_decimal_rounds_up(const float_decimal* decimal, i32 count) {
    if ((count < 0) || (count >= decimal->count)) {
        return FALSE;
    }
    if ((decimal->digits[count] == 5) && ((count + 1) == decimal->count)) {
        if (decimal->truncated) {
            return TRUE;
        }
        return (count > 0) && ((decimal->digits[count - 1] & 1u) != 0);
    }
    return decimal->digits[count] >= 5;
}

/* Gives the whole part of the number, rounded to the nearest integer. */
static u64 float_decimal_get_integer(const float_decimal* decimal) {
    u64 value = 0;
    i32 index = 0;

    for (; (index < decimal->point) && (index < decimal->count); index += 1) {
        value = value * 10u + decimal->digits[index];
    }
    for (; index < decimal->point; index += 1) {
        value *= 10u;
    }
    if (float_decimal_rounds_up(decimal, decimal->point)) {
        value += 1;
    }
    return value;
}

static void float_decimal_round_down(float_decimal* decimal, i32 count) {
    if ((count < 0) || (count >= decimal->count)) {
        return;
    }
    decimal->count = count;
    float_decimal_trim(decimal);
}

static void float_decimal_round_up(float_decimal* decimal, i32 count) {
    if ((count < 0) || (count >= decimal->count)) {
        return;
    }
    for (i32 index = count - 1; index >= 0; index -= 1) {
        if (decimal->digits[index] < 9) {
            decimal->digits[index] += 1;
            decimal->count = index + 1;
            return;
        }
    }
    decimal->digits[0] = 1;
    decimal->count = 1;
    decimal->point += 1;
}

static void float_decimal_round(float_decimal* decimal, i32 count) {
    if (float_decimal_rounds_up(decimal, count)) {
        float_decimal_round_up(decimal, count);
    } else {
        float_decimal_round_down(decimal, count);
    }
}

static float_text_value float_value_too_large(const float_format_info* info) {
    float_text_value result;

    result.bits = (u64)((1u << info->exponent_bits) - 1u) << info->fraction_bits;
    result.rounded = TRUE;
    result.too_large = TRUE;
    return result;
}

/* Gives the nearest value of the format. The function changes the decimal number. */
static float_text_value float_decimal_to_value(float_decimal* decimal, const float_format_info* info) {
    float_text_value result;
    i32 exponent_all = (i32)((1u << info->exponent_bits) - 1u);
    u64 implicit = (u64)1 << info->fraction_bits;
    i32 exponent = 0;
    u64 mantissa;

    result.bits = 0;
    result.rounded = FALSE;
    result.too_large = FALSE;
    if (decimal->count == 0) {
        return result;
    }
    if (decimal->point > FLOAT_POINT_TOO_LARGE) {
        return float_value_too_large(info);
    }
    if (decimal->point < FLOAT_POINT_ZERO) {
        result.rounded = TRUE;
        return result;
    }

    /* Move the value into [0.5, 1). */
    while (decimal->point > 0) {
        i32 shift = (decimal->point >= (i32)ARRAY_COUNT(FLOAT_POINT_SHIFTS)) ? 27 : FLOAT_POINT_SHIFTS[decimal->point];

        float_decimal_shift(decimal, -shift);
        exponent += shift;
    }
    while ((decimal->point < 0) || ((decimal->point == 0) && (decimal->digits[0] < 5))) {
        i32 shift =
            (-decimal->point >= (i32)ARRAY_COUNT(FLOAT_POINT_SHIFTS)) ? 27 : FLOAT_POINT_SHIFTS[-decimal->point];

        float_decimal_shift(decimal, shift);
        exponent -= shift;
    }

    /* A value in [1, 2) has the exponent one less. A subnormal value keeps fewer bits. */
    exponent -= 1;
    if (exponent < (info->bias + 1)) {
        i32 shift = info->bias + 1 - exponent;

        float_decimal_shift(decimal, -shift);
        exponent += shift;
    }
    if ((exponent - info->bias) >= exponent_all) {
        return float_value_too_large(info);
    }

    float_decimal_shift(decimal, (i32)info->fraction_bits + 1);
    result.rounded = decimal->truncated || (decimal->count > decimal->point);
    mantissa = float_decimal_get_integer(decimal);
    if (mantissa == (implicit << 1)) {
        mantissa >>= 1;
        exponent += 1;
        if ((exponent - info->bias) >= exponent_all) {
            return float_value_too_large(info);
        }
    }
    if ((mantissa & implicit) == 0) {
        exponent = info->bias;
    }
    result.bits = (mantissa & (implicit - 1u)) | ((u64)(u32)(exponent - info->bias) << info->fraction_bits);
    return result;
}

/*
 * Gives the nearest value of the format to `(mantissa + fraction) * 2^exponent`. The fraction is
 * less than 1, and `sticky` shows that it is not zero. The mantissa is zero only when the
 * fraction is zero also.
 */
static float_text_value float_binary_to_value(u64 mantissa, i32 exponent, bool32 sticky,
                                              const float_format_info* info) {
    float_text_value result;
    u64 implicit = (u64)1 << info->fraction_bits;
    i32 minimum = info->bias + 1;
    i32 top = 63;
    i32 drop;
    i32 biased;

    result.bits = 0;
    result.rounded = sticky;
    result.too_large = FALSE;
    if (mantissa == 0) {
        return result;
    }
    while (((mantissa >> top) & 1u) == 0) {
        top -= 1;
    }
    if ((top + exponent) > -info->bias) {
        return float_value_too_large(info);
    }

    /* A normal value keeps the bits of its precision. A subnormal value keeps the bits down to
     * the place of the smallest subnormal value. */
    if ((top + exponent) >= minimum) {
        drop = top - (i32)info->fraction_bits;
    } else {
        drop = minimum - (i32)info->fraction_bits - exponent;
    }

    if (drop > 0) {
        u64 kept;
        bool32 half;
        bool32 rest;

        if (drop > 64) {
            kept = 0;
            half = FALSE;
            rest = TRUE;
        } else if (drop == 64) {
            kept = 0;
            half = (mantissa >> 63) != 0;
            rest = (mantissa & (U64_MAX >> 1)) != 0;
        } else {
            kept = mantissa >> drop;
            half = ((mantissa >> (drop - 1)) & 1u) != 0;
            rest = (mantissa & (((u64)1 << (drop - 1)) - 1u)) != 0;
        }
        rest = rest || sticky;
        result.rounded = half || rest;
        if (half && (rest || ((kept & 1u) != 0))) {
            kept += 1;
        }
        mantissa = kept;
    } else {
        mantissa <<= -drop;
    }
    exponent += drop;

    if (mantissa == (implicit << 1)) {
        mantissa >>= 1;
        exponent += 1;
    }
    if (mantissa < implicit) {
        result.bits = mantissa;
        return result;
    }
    biased = exponent + (i32)info->fraction_bits - info->bias;
    if (biased >= (i32)((1u << info->exponent_bits) - 1u)) {
        return float_value_too_large(info);
    }
    result.bits = ((u64)(u32)biased << info->fraction_bits) | (mantissa - implicit);
    return result;
}

/* ---------------------------------------------------------------------------------------------
 * The read of a text
 * ------------------------------------------------------------------------------------------ */

/* The largest number of decimal digits that a u64 always holds. */
#define FLOAT_MANTISSA_DIGITS_MAX 19

/* An exponent of a text stops its count at this magnitude. A text has fewer digits than this
 * number. Thus the digits cannot bring the number back into the range of a format. */
#define FLOAT_EXPONENT_LIMIT ((i64)100000000000000000)

/* The powers of five that a u64 holds. */
static const u64 FLOAT_POWERS_OF_FIVE[] = {
    1u,
    5u,
    25u,
    125u,
    625u,
    3125u,
    15625u,
    78125u,
    390625u,
    1953125u,
    9765625u,
    48828125u,
    244140625u,
    1220703125u,
    6103515625u,
    30517578125u,
    152587890625u,
    762939453125u,
    3814697265625u,
    19073486328125u,
    95367431640625u,
    476837158203125u,
    2384185791015625u,
    11920928955078125u,
    59604644775390625u,
    298023223876953125u,
    1490116119384765625u,
    7450580596923828125u,
};

/* The kinds of a text. */
typedef enum float_text_kind {
    FLOAT_TEXT_KIND_NONE,
    FLOAT_TEXT_KIND_DECIMAL,
    FLOAT_TEXT_KIND_HEXADECIMAL,
    FLOAT_TEXT_KIND_INFINITY,
    FLOAT_TEXT_KIND_NAN
} float_text_kind;

/*
 * The parts of a text. The number is the digits, with the point where the text has it, times a
 * power of the base of the exponent.
 */
typedef struct float_text_parts {
    /* The kind of the text, or `FLOAT_TEXT_KIND_NONE` for a text with no correct form. */
    float_text_kind kind;
    /* A byte between the digits that has no effect, or zero for a text that has no such byte. */
    u8 separator;
    bool32 negative;
    /* The digits and the point: the text from `start` to `end`. */
    usize start;
    usize end;
    i64 exponent;
    /* The first digits after the leading zeros as one integer, and the number of all digits after
     * the leading zeros. */
    u64 mantissa;
    usize digit_count;
    /* The number of digits before the point and after it. */
    usize whole_count;
    usize fraction_count;
} float_text_parts;

static bool32 float_text_is_separator(const float_text_parts* parts, u8 byte) {
    return (parts->separator != 0) && (byte == parts->separator);
}

/* Reads digits of a base from a position, and gives the position after them. Receives the number of the digits. */
static usize float_text_read_digits(float_text_parts* parts, string text, usize position, u32 base, usize kept,
                                    usize* count) {
    for (; position < text.size; position += 1) {
        u8 byte = (u8)text.data[position];
        u32 digit = digit_get_value(byte);

        if (float_text_is_separator(parts, byte)) {
            continue;
        }
        if (digit >= base) {
            break;
        }
        *count += 1;
        if ((digit == 0) && (parts->digit_count == 0)) {
            continue;
        }
        if (parts->digit_count < kept) {
            parts->mantissa = (parts->mantissa * base) + digit;
        }
        parts->digit_count += 1;
    }
    return position;
}

/* Reads the sign and the digits of an exponent. Gives FALSE if they are not the rest of the text. */
static bool32 float_text_read_exponent(float_text_parts* parts, string text, usize position) {
    bool32 negative = FALSE;
    i64 exponent = 0;

    if ((position < text.size) && ((text.data[position] == '+') || (text.data[position] == '-'))) {
        negative = text.data[position] == '-';
        position += 1;
    }
    if (position >= text.size) {
        return FALSE;
    }
    for (; position < text.size; position += 1) {
        u8 byte = (u8)text.data[position];

        if (float_text_is_separator(parts, byte)) {
            continue;
        }
        if (!digit_is_decimal(byte)) {
            return FALSE;
        }
        exponent = MIN((exponent * 10) + (byte - '0'), FLOAT_EXPONENT_LIMIT);
    }
    parts->exponent = negative ? -exponent : exponent;
    return TRUE;
}

/* Divides a text into its parts. The kind stays `FLOAT_TEXT_KIND_NONE` for a text with no correct form. */
static float_text_parts float_text_examine(string text, u8 separator) {
    float_text_parts parts;
    float_text_kind kind = FLOAT_TEXT_KIND_DECIMAL;
    usize kept = FLOAT_MANTISSA_DIGITS_MAX;
    usize position = 0;
    u32 base = 10;
    string word;

    memory_zero(&parts, sizeof(parts));
    parts.separator = separator;
    if ((text.size > 0) && (text.data[0] == '-')) {
        parts.negative = TRUE;
        position = 1;
    }
    word = string_make((text.size > 0) ? (text.data + position) : NULL, text.size - position);
    if (string_match(word, STRING_LITERAL("inf")) || string_match(word, STRING_LITERAL("nan"))) {
        parts.kind = (word.data[0] == 'i') ? FLOAT_TEXT_KIND_INFINITY : FLOAT_TEXT_KIND_NAN;
        return parts;
    }
    if ((word.size > 1) && (word.data[0] == '0') && ((word.data[1] == 'x') || (word.data[1] == 'X'))) {
        kind = FLOAT_TEXT_KIND_HEXADECIMAL;
        base = 16;
        kept = 16;
        position += 2;
    }

    parts.start = position;
    position = float_text_read_digits(&parts, text, position, base, kept, &parts.whole_count);
    if (parts.whole_count == 0) {
        return parts;
    }
    if ((position < text.size) && (text.data[position] == '.')) {
        position = float_text_read_digits(&parts, text, position + 1, base, kept, &parts.fraction_count);
        if (parts.fraction_count == 0) {
            return parts;
        }
    }
    parts.end = position;

    if (position < text.size) {
        char letter = (char)(text.data[position] | 0x20);

        if ((letter != ((base == 16) ? 'p' : 'e')) || !float_text_read_exponent(&parts, text, position + 1)) {
            return parts;
        }
    } else if (base == 16) {
        return parts;
    }
    parts.kind = kind;
    return parts;
}

/* Reads the digits of a decimal text into a decimal number. */
static void float_decimal_read(float_decimal* decimal, string text, const float_text_parts* parts) {
    i64 zero_count = 0;
    i64 point;

    decimal->count = 0;
    decimal->truncated = FALSE;
    for (usize index = parts->start; index < parts->end; index += 1) {
        u8 byte = (u8)text.data[index];

        if (!digit_is_decimal(byte)) {
            continue;
        }
        if ((byte == '0') && (decimal->count == 0)) {
            zero_count += 1;
        } else if (decimal->count < FLOAT_DECIMAL_DIGITS) {
            decimal->digits[decimal->count] = (u8)(byte - '0');
            decimal->count += 1;
        } else if (byte != '0') {
            decimal->truncated = TRUE;
        }
    }
    point = ((i64)parts->whole_count - zero_count) + parts->exponent;
    decimal->point = (i32)MAX(MIN(point, FLOAT_POINT_LIMIT), -FLOAT_POINT_LIMIT);
    float_decimal_trim(decimal);
}

/* Gives the number of zero bits above the top bit of a value that is not zero. */
static i32 float_count_leading_zeros(u64 value) {
    i32 count = 0;

    for (i32 step = 32; step > 0; step /= 2) {
        if ((value >> (64 - step)) == 0) {
            value <<= step;
            count += step;
        }
    }
    return count;
}

/* Gives the nearest value to `mantissa * 10^exponent`. The mantissa is not zero. The magnitude of the
 * exponent is the position of a power of five in the table. */
static float_text_value float_product_to_value(u64 mantissa, i32 exponent, const float_format_info* info) {
    u64 power = FLOAT_POWERS_OF_FIVE[(exponent < 0) ? -exponent : exponent];
    u64 low;
    u64 high;
    i32 shift;

    if (exponent >= 0) {
        /* The product of 128 bits, from four products of halves. */
        u64 low_low = (mantissa & U32_MAX) * (power & U32_MAX);
        u64 low_high = (mantissa & U32_MAX) * (power >> 32);
        u64 high_low = (mantissa >> 32) * (power & U32_MAX);
        u64 middle = (low_low >> 32) + (low_high & U32_MAX) + (high_low & U32_MAX);

        low = (middle << 32) | (low_low & U32_MAX);
        high = ((mantissa >> 32) * (power >> 32)) + (low_high >> 32) + (high_low >> 32) + (middle >> 32);
        if (high == 0) {
            return float_binary_to_value(low, exponent, FALSE, info);
        }
        shift = float_count_leading_zeros(high);
        if (shift > 0) {
            high = (high << shift) | (low >> (64 - shift));
            low <<= shift;
        }
        return float_binary_to_value(high, exponent + 64 - shift, low != 0, info);
    }

    /* The quotient of `mantissa * 2^63` and the power, after a shift that sets the top bit of each. It
     * has 63 or 64 bits, more than each format keeps. */
    shift = float_count_leading_zeros(mantissa);
    mantissa <<= shift;
    exponent -= 63 + shift;
    shift = float_count_leading_zeros(power);
    power <<= shift;
    exponent += shift;
    high = mantissa >> 1;
    low = mantissa << 63;
    for (u32 step = 0; step < 64; step += 1) {
        u64 carry = high >> 63;
        u64 fits;

        high = (high << 1) | (low >> 63);
        fits = carry | (u64)(high >= power);
        high -= power & (0u - fits);
        low = (low << 1) | fits;
    }
    return float_binary_to_value(low, exponent, high != 0, info);
}

static float_text_value float_decimal_text_to_value(string text, const float_text_parts* parts,
                                                    const float_format_info* info) {
    i64 exponent = parts->exponent - (i64)parts->fraction_count;
    float_decimal decimal;

    if (parts->digit_count == 0) {
        return float_binary_to_value(0, 0, FALSE, info);
    }
    if ((parts->digit_count <= FLOAT_MANTISSA_DIGITS_MAX) && (exponent < (i64)ARRAY_COUNT(FLOAT_POWERS_OF_FIVE)) &&
        (exponent > -(i64)ARRAY_COUNT(FLOAT_POWERS_OF_FIVE))) {
        return float_product_to_value(parts->mantissa, (i32)exponent, info);
    }
    float_decimal_read(&decimal, text, parts);
    return float_decimal_to_value(&decimal, info);
}

static float_text_value float_hexadecimal_text_to_value(string text, const float_text_parts* parts,
                                                        const float_format_info* info) {
    i64 exponent = parts->exponent - (4 * (i64)parts->fraction_count);
    bool32 sticky = FALSE;

    if (parts->digit_count > 16) {
        /* The mantissa has the first 16 digits. The digits after them change only the direction. */
        usize rest = parts->digit_count - 16;

        exponent += 4 * (i64)rest;
        for (usize index = parts->end; rest > 0; rest -= 1) {
            index -= 1;
            while (digit_get_value((u8)text.data[index]) == DIGIT_VALUE_NONE) {
                index -= 1;
            }
            sticky = sticky || (text.data[index] != '0');
        }
    }
    exponent = MAX(MIN(exponent, FLOAT_POINT_LIMIT), -FLOAT_POINT_LIMIT);
    return float_binary_to_value(parts->mantissa, (i32)exponent, sticky, info);
}

static bool32 float_format_is_correct(float_text_format format) {
    return (format == FLOAT_TEXT_FORMAT_F32) || (format == FLOAT_TEXT_FORMAT_F64);
}

bool32 float_text_decode_separated(string text, u8 separator, float_text_format format, float_text_value* value) {
    const float_format_info* info;
    float_text_parts parts;
    float_text_value result;

    if ((value == NULL) || !float_format_is_correct(format) || ((text.data == NULL) && (text.size > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    info = &FLOAT_FORMATS[format];
    parts = float_text_examine(text, separator);
    switch (parts.kind) {
        case FLOAT_TEXT_KIND_DECIMAL:
            result = float_decimal_text_to_value(text, &parts, info);
            break;
        case FLOAT_TEXT_KIND_HEXADECIMAL:
            result = float_hexadecimal_text_to_value(text, &parts, info);
            break;
        case FLOAT_TEXT_KIND_INFINITY:
        case FLOAT_TEXT_KIND_NAN:
            result = float_value_too_large(info);
            result.rounded = FALSE;
            result.too_large = FALSE;
            if (parts.kind == FLOAT_TEXT_KIND_NAN) {
                result.bits |= (u64)1 << (info->fraction_bits - 1u);
            }
            break;
        case FLOAT_TEXT_KIND_NONE:
        default:
            error_code_set(ERROR_CODE_NUMBER_INVALID);
            return FALSE;
    }
    if (parts.negative) {
        result.bits |= (u64)1 << (info->fraction_bits + info->exponent_bits);
    }
    *value = result;
    return TRUE;
}

bool32 float_text_decode(string text, float_text_format format, float_text_value* value) {
    return float_text_decode_separated(text, 0, format, value);
}

/* ---------------------------------------------------------------------------------------------
 * The shortest text
 * ------------------------------------------------------------------------------------------ */

/* A text in construction. */
typedef struct float_output {
    u8 bytes[FLOAT_TEXT_SIZE_MAX];
    usize size;
} float_output;

static void float_output_byte(float_output* output, u32 byte) {
    ASSERT(output->size < FLOAT_TEXT_SIZE_MAX);
    output->bytes[output->size] = (u8)byte;
    output->size += 1;
}

/*
 * Rounds the exact decimal value `decimal` of `mantissa * 2^(exponent - fraction_bits)` to the
 * fewest digits that give the same value of the format again. A decimal number between the two
 * halfway points to the next values rounds to the value.
 */
static void float_decimal_shortest(float_decimal* decimal, u64 mantissa, i32 exponent, const float_format_info* info) {
    float_decimal upper;
    float_decimal lower;
    i32 minimum = info->bias + 1;
    u64 lower_mantissa;
    i32 lower_exponent;
    bool32 inclusive;
    u32 upper_delta = 0;

    if (mantissa == 0) {
        decimal->count = 0;
        return;
    }
    /* A shorter number is farther away than the halfway points when
     * 10^(point - count) > 2^(exponent - fraction_bits). The digits are then the shortest. */
    if ((exponent > minimum) &&
        ((332 * (decimal->point - decimal->count)) >= (100 * (exponent - (i32)info->fraction_bits)))) {
        return;
    }

    float_decimal_assign(&upper, (mantissa << 1) + 1u);
    float_decimal_shift(&upper, exponent - (i32)info->fraction_bits - 1);

    if ((mantissa > ((u64)1 << info->fraction_bits)) || (exponent == minimum)) {
        lower_mantissa = mantissa - 1u;
        lower_exponent = exponent;
    } else {
        lower_mantissa = (mantissa << 1) - 1u;
        lower_exponent = exponent - 1;
    }
    float_decimal_assign(&lower, (lower_mantissa << 1) + 1u);
    float_decimal_shift(&lower, lower_exponent - (i32)info->fraction_bits - 1);

    /* The halfway points round to the value only when its last bit is zero. */
    inclusive = (mantissa & 1u) == 0;

    for (i32 upper_index = 0;; upper_index += 1) {
        i32 middle_index = upper_index - upper.point + decimal->point;
        i32 lower_index = upper_index - upper.point + lower.point;
        u32 lower_digit = 0;
        u32 middle_digit = 0;
        u32 upper_digit = 0;
        bool32 down_correct;
        bool32 up_correct;

        if (middle_index >= decimal->count) {
            break;
        }
        if ((lower_index >= 0) && (lower_index < lower.count)) {
            lower_digit = lower.digits[lower_index];
        }
        if (middle_index >= 0) {
            middle_digit = decimal->digits[middle_index];
        }
        if (upper_index < upper.count) {
            upper_digit = upper.digits[upper_index];
        }

        down_correct = (lower_digit != middle_digit) || (inclusive && ((lower_index + 1) == lower.count));
        if ((upper_delta == 0) && ((middle_digit + 1) < upper_digit)) {
            upper_delta = 2;
        } else if ((upper_delta == 0) && (middle_digit != upper_digit)) {
            upper_delta = 1;
        } else if ((upper_delta == 1) && ((middle_digit != 9) || (upper_digit != 0))) {
            upper_delta = 2;
        }
        up_correct = (upper_delta > 0) && (inclusive || (upper_delta > 1) || ((upper_index + 1) < upper.count));

        if (down_correct && up_correct) {
            float_decimal_round(decimal, middle_index + 1);
            return;
        }
        if (down_correct) {
            float_decimal_round_down(decimal, middle_index + 1);
            return;
        }
        if (up_correct) {
            float_decimal_round_up(decimal, middle_index + 1);
            return;
        }
    }
}

static void float_output_text(float_output* output, const char* text) {
    for (usize index = 0; text[index] != 0; index += 1) {
        float_output_byte(output, (u8)text[index]);
    }
}

static void float_output_integer(float_output* output, i32 value) {
    u8 reversed[12];
    i32 count = 0;
    u32 magnitude = (value < 0) ? (0u - (u32)value) : (u32)value;

    if (value < 0) {
        float_output_byte(output, '-');
    }
    do {
        reversed[count] = (u8)('0' + (magnitude % 10u));
        count += 1;
        magnitude /= 10u;
    } while (magnitude > 0);
    while (count > 0) {
        count -= 1;
        float_output_byte(output, reversed[count]);
    }
}

/* Writes the shortest decimal text of the bits of a format. */
static void float_output_value(float_output* output, u64 bits, const float_format_info* info) {
    float_decimal decimal;
    u32 exponent_all = (1u << info->exponent_bits) - 1u;
    u64 implicit = (u64)1 << info->fraction_bits;
    u32 field = (u32)(bits >> info->fraction_bits) & exponent_all;
    u64 mantissa = bits & (implicit - 1u);
    bool32 negative = ((bits >> (info->fraction_bits + info->exponent_bits)) & 1u) != 0;
    i32 exponent;
    i32 scientific;

    if (field == exponent_all) {
        if (mantissa != 0) {
            float_output_text(output, "nan");
        } else {
            float_output_text(output, negative ? "-inf" : "inf");
        }
        return;
    }
    if (negative) {
        float_output_byte(output, '-');
    }
    if ((field == 0) && (mantissa == 0)) {
        float_output_text(output, "0.0");
        return;
    }
    if (field == 0) {
        exponent = info->bias + 1;
    } else {
        mantissa |= implicit;
        exponent = (i32)field + info->bias;
    }
    float_decimal_assign(&decimal, mantissa);
    float_decimal_shift(&decimal, exponent - (i32)info->fraction_bits);
    float_decimal_shortest(&decimal, mantissa, exponent, info);

    scientific = decimal.point - 1;
    if ((scientific < FLOAT_TEXT_EXPONENT_MIN) || (scientific > FLOAT_TEXT_EXPONENT_MAX)) {
        float_output_byte(output, '0' + decimal.digits[0]);
        if (decimal.count > 1) {
            float_output_byte(output, '.');
        }
        for (i32 index = 1; index < decimal.count; index += 1) {
            float_output_byte(output, '0' + decimal.digits[index]);
        }
        float_output_byte(output, 'e');
        float_output_integer(output, scientific);
        return;
    }
    if (decimal.point <= 0) {
        float_output_text(output, "0.");
        for (i32 index = decimal.point; index < 0; index += 1) {
            float_output_byte(output, '0');
        }
        for (i32 index = 0; index < decimal.count; index += 1) {
            float_output_byte(output, '0' + decimal.digits[index]);
        }
        return;
    }
    for (i32 index = 0; index < decimal.point; index += 1) {
        float_output_byte(output, (index < decimal.count) ? ('0' + decimal.digits[index]) : '0');
    }
    float_output_byte(output, '.');
    if (decimal.count <= decimal.point) {
        float_output_byte(output, '0');
    }
    for (i32 index = decimal.point; index < decimal.count; index += 1) {
        float_output_byte(output, '0' + decimal.digits[index]);
    }
}

/* Makes sure that a value is correct. A value that is not correct sets the error code. */
static bool32 float_text_check(u64 bits, float_text_format format) {
    if (!float_format_is_correct(format) || ((format == FLOAT_TEXT_FORMAT_F32) && ((bits >> 32) != 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    return TRUE;
}

usize float_text_encode_size(u64 bits, float_text_format format) {
    float_output output;

    if (!float_text_check(bits, format)) {
        return STRING_SIZE_INVALID;
    }
    output.size = 0;
    float_output_value(&output, bits, &FLOAT_FORMATS[format]);
    return output.size;
}

string float_text_encode(span destination, u64 bits, float_text_format format) {
    float_output output;

    if (!float_text_check(bits, format)) {
        return string_make(NULL, 0);
    }
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    output.size = 0;
    float_output_value(&output, bits, &FLOAT_FORMATS[format]);
    return string_copy(destination, string_make((const char*)output.bytes, output.size));
}

string float_text_encode_in_arena(arena* memory, u64 bits, float_text_format format) {
    float_output output;

    if (!float_text_check(bits, format)) {
        return string_make(NULL, 0);
    }
    output.size = 0;
    float_output_value(&output, bits, &FLOAT_FORMATS[format]);
    return string_copy_in_arena(memory, string_make((const char*)output.bytes, output.size));
}
