/**
 * @file
 * Build-time checks of the facts that compiler.h and base.h give.
 *
 * compiler.h finds the data model from the platform macros. These checks compare that result
 * with the sizes that the C compiler uses. The build stops if they are different.
 */

#include "shmo/base.h"

typedef struct base_layout_sample {
    u8 first;
    u64 second;
} base_layout_sample;

STATIC_ASSERT(COMPILER_CLANG + COMPILER_GCC + COMPILER_MSVC + COMPILER_UNKNOWN == 1, one_compiler);
STATIC_ASSERT(PLATFORM_OS_WINDOWS + PLATFORM_OS_LINUX + PLATFORM_OS_MACOS + PLATFORM_OS_FREEBSD + PLATFORM_OS_NETBSD +
                      PLATFORM_OS_OPENBSD + PLATFORM_OS_UNKNOWN ==
                  1,
              one_operating_system);
STATIC_ASSERT(!(PLATFORM_OS_WINDOWS && PLATFORM_OS_POSIX), windows_is_not_posix);
STATIC_ASSERT(PLATFORM_ARCH_X64 + PLATFORM_ARCH_X86 + PLATFORM_ARCH_ARM64 + PLATFORM_ARCH_ARM32 +
                      PLATFORM_ARCH_RISCV64 + PLATFORM_ARCH_RISCV32 + PLATFORM_ARCH_UNKNOWN ==
                  1,
              one_processor);
STATIC_ASSERT(PLATFORM_DATA_MODEL_ILP32 + PLATFORM_DATA_MODEL_LLP64 + PLATFORM_DATA_MODEL_LP64 == 1, one_data_model);
STATIC_ASSERT(PLATFORM_ENDIAN_LITTLE + PLATFORM_ENDIAN_BIG == 1, one_byte_order);

STATIC_ASSERT((unsigned char)-1 == 255 && PLATFORM_CHAR_BITS == 8, char_has_platform_bits);
STATIC_ASSERT(sizeof(short) * 8 == PLATFORM_SHORT_BITS, short_has_platform_bits);
STATIC_ASSERT(sizeof(int) * 8 == PLATFORM_INT_BITS, int_has_platform_bits);
STATIC_ASSERT(sizeof(long) * 8 == PLATFORM_LONG_BITS, long_has_platform_bits);
STATIC_ASSERT(sizeof(long long) * 8 == PLATFORM_LONG_LONG_BITS, long_long_has_platform_bits);
STATIC_ASSERT(sizeof(void*) * 8 == PLATFORM_POINTER_BITS, pointer_has_platform_bits);
STATIC_ASSERT(sizeof(void (*)(void)) * 8 == PLATFORM_POINTER_BITS, function_pointer_has_platform_bits);

STATIC_ASSERT(sizeof(i8) == 1 && sizeof(u8) == 1, int8_has_8_bits);
STATIC_ASSERT(sizeof(i16) == 2 && sizeof(u16) == 2, int16_has_16_bits);
STATIC_ASSERT(sizeof(i32) == 4 && sizeof(u32) == 4, int32_has_32_bits);
STATIC_ASSERT(sizeof(i64) == 8 && sizeof(u64) == 8, int64_has_64_bits);
STATIC_ASSERT(sizeof(f32) == 4 && sizeof(f64) == 8, floats_have_32_and_64_bits);
STATIC_ASSERT(sizeof(bool8) == 1 && sizeof(bool32) == 4, bools_have_8_and_32_bits);
STATIC_ASSERT(sizeof(usize) == sizeof(void*) && sizeof(isize) == sizeof(void*), size_types_have_pointer_size);
STATIC_ASSERT(sizeof(uptr) == sizeof(void*) && sizeof(iptr) == sizeof(void*), pointer_types_have_pointer_size);
STATIC_ASSERT(sizeof(usize) == sizeof(sizeof(u8)), usize_has_size_of_sizeof_result);
STATIC_ASSERT(sizeof(usize) == sizeof(COMPILER_SIZE_TYPE), usize_has_size_of_compiler_size_type);

STATIC_ASSERT((i8)-1 < 0 && (i16)-1 < 0 && (i32)-1 < 0 && (i64)-1 < 0, signed_types_have_a_sign);
STATIC_ASSERT((isize)-1 < 0 && (iptr)-1 < 0, signed_pointer_size_types_have_a_sign);
STATIC_ASSERT((u8)-1 > 0 && (u16)-1 > 0 && (u32)-1 > 0 && (u64)-1 > 0, unsigned_types_have_no_sign);
STATIC_ASSERT((usize)-1 > 0 && (uptr)-1 > 0 && (COMPILER_SIZE_TYPE)-1 > 0, unsigned_pointer_size_types_have_no_sign);

STATIC_ASSERT(U8_MAX == (u8)-1 && U16_MAX == (u16)-1, small_unsigned_limits);
STATIC_ASSERT(U32_MAX == (u32)-1 && U64_MAX == (u64)-1, large_unsigned_limits);
STATIC_ASSERT(I8_MAX == U8_MAX / 2 && I16_MAX == U16_MAX / 2, small_signed_maximums);
STATIC_ASSERT(I32_MAX == U32_MAX / 2 && I64_MAX == U64_MAX / 2, large_signed_maximums);
STATIC_ASSERT(I8_MIN == -I8_MAX - 1 && I16_MIN == -I16_MAX - 1, small_signed_minimums);
STATIC_ASSERT(I32_MIN == -I32_MAX - 1 && I64_MIN == -I64_MAX - 1, large_signed_minimums);
STATIC_ASSERT(sizeof(I32_MAX) == 4 && sizeof(I32_MIN) == 4 && sizeof(U32_MAX) == 4, limits_of_32_bits_have_32_bits);
STATIC_ASSERT(sizeof(I64_MAX) == 8 && sizeof(I64_MIN) == 8 && sizeof(U64_MAX) == 8, limits_of_64_bits_have_64_bits);
STATIC_ASSERT(USIZE_MAX == (usize)-1 && UPTR_MAX == (uptr)-1, unsigned_pointer_size_limits);
STATIC_ASSERT(sizeof(USIZE_MAX) == sizeof(usize) && sizeof(ISIZE_MAX) == sizeof(isize),
              pointer_size_limits_have_pointer_size);
STATIC_ASSERT(ISIZE_MAX == USIZE_MAX / 2 && ISIZE_MIN == -ISIZE_MAX - 1, isize_limits);
STATIC_ASSERT(IPTR_MAX == UPTR_MAX / 2 && IPTR_MIN == -IPTR_MAX - 1, iptr_limits);
STATIC_ASSERT(TRUE == 1 && FALSE == 0, truth_values);

STATIC_ASSERT(COMPILER_ALIGN_OF(u8) == 1 && COMPILER_ALIGN_OF(u16) == 2 && COMPILER_ALIGN_OF(u32) == 4,
              alignment_of_integers);
STATIC_ASSERT(COMPILER_OFFSET_OF(base_layout_sample, first) == 0, offset_of_first_member);
STATIC_ASSERT(COMPILER_OFFSET_OF(base_layout_sample, second) == COMPILER_ALIGN_OF(u64), offset_of_second_member);
STATIC_ASSERT(COMPILER_ALIGN_OF(base_layout_sample) == COMPILER_ALIGN_OF(u64), alignment_of_struct);
STATIC_ASSERT(sizeof(base_layout_sample) == COMPILER_ALIGN_OF(u64) + sizeof(u64), size_of_struct);

STATIC_ASSERT(KILOBYTES(1) == 1024 && MEGABYTES(1) == 1048576 && GIGABYTES(1) == 1073741824, byte_counts);
STATIC_ASSERT(sizeof(KILOBYTES(1)) == sizeof(usize) && GIGABYTES(2) == 2147483648u, byte_counts_are_usize);
STATIC_ASSERT(MIN(3, 7) == 3 && MAX(3, 7) == 7, min_and_max);
STATIC_ASSERT(CLAMP(-2, 0, 9) == 0 && CLAMP(12, 0, 9) == 9 && CLAMP(5, 0, 9) == 5, clamp);
STATIC_ASSERT(IS_POWER_OF_TWO(1) && IS_POWER_OF_TWO(4096) && !IS_POWER_OF_TWO(0) && !IS_POWER_OF_TWO(12), power_of_two);
STATIC_ASSERT(ALIGN_DOWN(4097, 4096) == 4096 && ALIGN_DOWN(4096, 4096) == 4096, align_down);
STATIC_ASSERT(ALIGN_UP(4097, 4096) == 8192 && ALIGN_UP(4096, 4096) == 4096 && ALIGN_UP(0, 8) == 0, align_up);
STATIC_ASSERT(ALIGN_DOWN(USIZE_MAX - 8190, 4096u) == USIZE_MAX - 8191, align_down_keeps_the_high_bits);
STATIC_ASSERT(ALIGN_UP(USIZE_MAX - 8190, 4096u) == USIZE_MAX - 4095, align_up_keeps_the_high_bits);
STATIC_ASSERT(sizeof(STRINGIFY(CONCAT(ab, cd))) == 5 && sizeof(STRINGIFY_DIRECT(CONCAT(ab, cd))) == 15, stringify);
