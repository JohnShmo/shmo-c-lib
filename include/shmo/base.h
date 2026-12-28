#ifndef SHMO_BASE_H
#define SHMO_BASE_H

/**
 * @file
 * The primitive types, constants, and macros that all files of the library use.
 *
 * The platform macros of compiler.h select each integer type. For each size, this file examines
 * the standard C types from the smallest to the largest. It takes the first type that has that
 * size. Thus each primitive type is the smallest standard type that can hold its values.
 */

#include "shmo/compiler.h"

/* ---------------------------------------------------------------------------------------------
 * Primitive types
 * ------------------------------------------------------------------------------------------ */

#if PLATFORM_CHAR_BITS == 8

/** A signed integer that has 8 bits. */
typedef signed char i8;

/** An unsigned integer that has 8 bits. */
typedef unsigned char u8;

#else
#error "base.h finds no standard type that has 8 bits on this platform."
#endif

#if PLATFORM_SHORT_BITS == 16

/** A signed integer that has 16 bits. */
typedef short i16;

/** An unsigned integer that has 16 bits. */
typedef unsigned short u16;

#elif PLATFORM_INT_BITS == 16

/** A signed integer that has 16 bits. */
typedef int i16;

/** An unsigned integer that has 16 bits. */
typedef unsigned int u16;

#else
#error "base.h finds no standard type that has 16 bits on this platform."
#endif

#if PLATFORM_INT_BITS == 32

/** A signed integer that has 32 bits. */
typedef int i32;

/** An unsigned integer that has 32 bits. */
typedef unsigned int u32;

#elif PLATFORM_LONG_BITS == 32

/** A signed integer that has 32 bits. */
typedef long i32;

/** An unsigned integer that has 32 bits. */
typedef unsigned long u32;

#else
#error "base.h finds no standard type that has 32 bits on this platform."
#endif

#if PLATFORM_LONG_BITS == 64

/** A signed integer that has 64 bits. */
typedef long i64;

/** An unsigned integer that has 64 bits. */
typedef unsigned long u64;

#elif PLATFORM_LONG_LONG_BITS == 64

/** A signed integer that has 64 bits. */
typedef long long i64;

/** An unsigned integer that has 64 bits. */
typedef unsigned long long u64;

#else
#error "base.h finds no standard type that has 64 bits on this platform."
#endif

#if PLATFORM_POINTER_BITS == 32

/** An unsigned integer for the size of an object and for an index into an array. */
typedef u32 usize;

/** A signed integer for the distance between two positions in an array. */
typedef i32 isize;

/** An unsigned integer that can hold the value of a pointer. */
typedef u32 uptr;

/** A signed integer that can hold the value of a pointer. */
typedef i32 iptr;

#elif PLATFORM_POINTER_BITS == 64

/** An unsigned integer for the size of an object and for an index into an array. */
typedef u64 usize;

/** A signed integer for the distance between two positions in an array. */
typedef i64 isize;

/** An unsigned integer that can hold the value of a pointer. */
typedef u64 uptr;

/** A signed integer that can hold the value of a pointer. */
typedef i64 iptr;

#else
#error "base.h finds no integer type that has the size of a pointer on this platform."
#endif

/** A truth value that has 8 bits. Zero is false, and all other values are true. */
typedef i8 bool8;

/** A truth value that has 32 bits. Zero is false, and all other values are true. */
typedef i32 bool32;

/** A floating-point number that has 32 bits. */
typedef float f32;

/** A floating-point number that has 64 bits. */
typedef double f64;

/* ---------------------------------------------------------------------------------------------
 * Constants
 * ------------------------------------------------------------------------------------------ */

#ifndef NULL
/** A pointer that does not point to an object. */
#define NULL ((void*)0)
#endif

#ifndef TRUE
/** The value "true" for `bool8` and `bool32`. */
#define TRUE 1
#endif

#ifndef FALSE
/** The value "false" for `bool8` and `bool32`. */
#define FALSE 0
#endif

/** The smallest and the largest value of each signed integer type. */
#define I8_MIN (-128)
#define I8_MAX 127
#define I16_MIN (-32768)
#define I16_MAX 32767
#define I32_MIN (-2147483647 - 1)
#define I32_MAX 2147483647
#define I64_MIN (-9223372036854775807 - 1)
#define I64_MAX 9223372036854775807

/** The largest value of each unsigned integer type. The smallest value is zero. */
#define U8_MAX 255
#define U16_MAX 65535
#define U32_MAX 4294967295u
#define U64_MAX 18446744073709551615u

#if PLATFORM_POINTER_BITS == 32
/** The limits of the integer types that have the size of a pointer. A pointer has 32 bits. */
#define USIZE_MAX U32_MAX
#define ISIZE_MIN I32_MIN
#define ISIZE_MAX I32_MAX
#define UPTR_MAX U32_MAX
#define IPTR_MIN I32_MIN
#define IPTR_MAX I32_MAX
#else
/** The limits of the integer types that have the size of a pointer. A pointer has 64 bits. */
#define USIZE_MAX U64_MAX
#define ISIZE_MIN I64_MIN
#define ISIZE_MAX I64_MAX
#define UPTR_MAX U64_MAX
#define IPTR_MIN I64_MIN
#define IPTR_MAX I64_MAX
#endif

#if defined(NDEBUG)
/** The build removes the debug checks. */
#define BUILD_DEBUG 0
#else
/** The build keeps the debug checks. */
#define BUILD_DEBUG 1
#endif

/* ---------------------------------------------------------------------------------------------
 * Macros
 * ------------------------------------------------------------------------------------------ */

/** Gives the number of elements in an array. The argument must be an array and not a pointer. */
#define ARRAY_COUNT(Array) (sizeof(Array) / sizeof((Array)[0]))

/** Gives the smaller of two values. The macro can evaluate an argument two times. */
#define MIN(Left, Right) (((Left) < (Right)) ? (Left) : (Right))

/** Gives the larger of two values. The macro can evaluate an argument two times. */
#define MAX(Left, Right) (((Left) > (Right)) ? (Left) : (Right))

/** Keeps a value between `Low` and `High`. The macro can evaluate an argument three times. */
#define CLAMP(Value, Low, High) (((Value) < (Low)) ? (Low) : (((Value) > (High)) ? (High) : (Value)))

/** Gives the number of bytes in `Count` kilobytes, megabytes, or gigabytes as a `usize`. */
#define KILOBYTES(Count) ((usize)(Count) << 10)
#define MEGABYTES(Count) ((usize)(Count) << 20)
#define GIGABYTES(Count) ((usize)(Count) << 30)

/**
 * Gives 1 if the value is a power of two, and 0 if not. Zero is not a power of two. The macro can evaluate its
 * argument three times.
 */
#define IS_POWER_OF_TWO(Value) (((Value) != 0) && (((Value) & ((Value) - 1)) == 0))

/** Decreases a value to a multiple of `Alignment`, which must be a power of two. Gives a `usize`. */
#define ALIGN_DOWN(Value, Alignment) ((usize)(Value) & ~((usize)(Alignment) - 1))

/**
 * Increases a value to a multiple of `Alignment`, which must be a power of two. Gives a `usize`. The macro
 * evaluates the alignment two times.
 */
#define ALIGN_UP(Value, Alignment) (((usize)(Value) + ((usize)(Alignment) - 1)) & ~((usize)(Alignment) - 1))

/** Shows that the code does not read a parameter or a variable on purpose. */
#define UNUSED(Value) ((void)(Value))

/**
 * Marks an object that has one copy for each thread. Put it after `static` or `extern`.
 * The loader of the operating system prepares the copy of each thread before the code of the
 * thread starts.
 */
#define THREAD_LOCAL COMPILER_THREAD_LOCAL

/** Makes a string literal from the argument. A macro in the argument expands first. */
#define STRINGIFY(Text) STRINGIFY_DIRECT(Text)

/** Makes a string literal from the argument. A macro in the argument does not expand. */
#define STRINGIFY_DIRECT(Text) #Text

/** Joins two tokens into one token. A macro in an argument expands first. */
#define CONCAT(Left, Right) CONCAT_DIRECT(Left, Right)

/** Joins two tokens into one token. A macro in an argument does not expand. */
#define CONCAT_DIRECT(Left, Right) Left##Right

/* ---------------------------------------------------------------------------------------------
 * Interface of the library
 * ------------------------------------------------------------------------------------------ */

#if defined(SHMO_STATIC)
/** Marks a function of the interface. A static library and its program define `SHMO_STATIC`, and export nothing. */
#define SHMO_API COMPILER_HIDDEN
#elif defined(SHMO_BUILD)
/** Marks a function of the interface. The build of the library defines `SHMO_BUILD`. */
#define SHMO_API COMPILER_EXPORT
#else
/** Marks a function of the interface. A program that uses the library imports the function. */
#define SHMO_API COMPILER_IMPORT
#endif

/* ---------------------------------------------------------------------------------------------
 * Assertions
 * ------------------------------------------------------------------------------------------ */

/**
 * Stops the build if a constant condition is false. Use it at file scope or in a function, and
 * put a semicolon after it.
 *
 * @param Condition An integer constant expression.
 * @param Name An identifier that tells what the assertion examines. It must be unique in its scope.
 */
#define STATIC_ASSERT(Condition, Name) enum { static_assert_##Name = sizeof(char[(Condition) ? 1 : -1]) }

/** Stops the program if the condition is false. All builds keep this check. */
#define ASSERT_ALWAYS(Condition) ((Condition) ? (void)0 : COMPILER_TRAP())

#if BUILD_DEBUG
/** Stops the program if the condition is false. Only a debug build keeps this check. */
#define ASSERT(Condition) ASSERT_ALWAYS(Condition)
#else
/** Does nothing. A build without the debug checks does not evaluate the condition. */
#define ASSERT(Condition) ((void)sizeof(!(Condition)))
#endif

/** Stops the program. Put it at a point that a correct program cannot get to. */
#define UNREACHABLE() COMPILER_TRAP()

#endif
