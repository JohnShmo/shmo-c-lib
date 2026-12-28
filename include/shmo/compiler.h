#ifndef SHMO_COMPILER_H
#define SHMO_COMPILER_H

/**
 * @file
 * Facts about the compiler and the target platform, and one name for each compiler extension.
 *
 * This is the only file that spells identifiers that are specific to one compiler.
 * All other files use the macros that this file defines.
 *
 * Each fact is a macro that has the value 1 or 0. A file can use it in `#if` and in `if`.
 */

/* ---------------------------------------------------------------------------------------------
 * Compiler
 * ------------------------------------------------------------------------------------------ */

#if defined(__clang__)
/** The compiler is Clang, or a compiler that has the Clang front end. */
#define COMPILER_CLANG 1
#else
/** The compiler is not Clang. */
#define COMPILER_CLANG 0
#endif

#if defined(__GNUC__) && !defined(__clang__)
/** The compiler is GCC. */
#define COMPILER_GCC 1
#else
/** The compiler is not GCC. */
#define COMPILER_GCC 0
#endif

#if defined(_MSC_VER) && !defined(__clang__)
/** The compiler is MSVC. */
#define COMPILER_MSVC 1
#else
/** The compiler is not MSVC. */
#define COMPILER_MSVC 0
#endif

#if defined(__ASSEMBLER__)
/** The source file is an assembly file. It can use the facts, but not the C declarations. */
#define COMPILER_ASSEMBLY 1
#else
/** The source file is a C file. */
#define COMPILER_ASSEMBLY 0
#endif

/** compiler.h does not know the compiler. The extension macros then use standard C99 only. */
#define COMPILER_UNKNOWN (!(COMPILER_CLANG || COMPILER_GCC || COMPILER_MSVC))

/* ---------------------------------------------------------------------------------------------
 * Operating system
 * ------------------------------------------------------------------------------------------ */

#if defined(_WIN32)
/** The target system is Windows. */
#define PLATFORM_OS_WINDOWS 1
#else
/** The target system is not Windows. */
#define PLATFORM_OS_WINDOWS 0
#endif

#if defined(__linux__)
/** The target system is Linux. */
#define PLATFORM_OS_LINUX 1
#else
/** The target system is not Linux. */
#define PLATFORM_OS_LINUX 0
#endif

#if defined(__APPLE__) && defined(__MACH__)
/** The target system is macOS, or a different Apple system that has the same kernel. */
#define PLATFORM_OS_MACOS 1
#else
/** The target system is not macOS. */
#define PLATFORM_OS_MACOS 0
#endif

#if defined(__FreeBSD__)
/** The target system is FreeBSD. */
#define PLATFORM_OS_FREEBSD 1
#else
/** The target system is not FreeBSD. */
#define PLATFORM_OS_FREEBSD 0
#endif

#if defined(__NetBSD__)
/** The target system is NetBSD. */
#define PLATFORM_OS_NETBSD 1
#else
/** The target system is not NetBSD. */
#define PLATFORM_OS_NETBSD 0
#endif

#if defined(__OpenBSD__)
/** The target system is OpenBSD. */
#define PLATFORM_OS_OPENBSD 1
#else
/** The target system is not OpenBSD. */
#define PLATFORM_OS_OPENBSD 0
#endif

/** compiler.h does not know the target system. The base layer does not need to know it. */
#define PLATFORM_OS_UNKNOWN                                                                                          \
    (!(PLATFORM_OS_WINDOWS || PLATFORM_OS_LINUX || PLATFORM_OS_MACOS || PLATFORM_OS_FREEBSD || PLATFORM_OS_NETBSD || \
       PLATFORM_OS_OPENBSD))

#if PLATFORM_OS_LINUX || PLATFORM_OS_MACOS || PLATFORM_OS_FREEBSD || PLATFORM_OS_NETBSD || PLATFORM_OS_OPENBSD || \
    defined(__unix__) || defined(__unix)
/** The target system has the POSIX interface. */
#define PLATFORM_OS_POSIX 1
#else
/** The target system does not have the POSIX interface. */
#define PLATFORM_OS_POSIX 0
#endif

/* ---------------------------------------------------------------------------------------------
 * Processor
 * ------------------------------------------------------------------------------------------ */

#if (defined(__x86_64__) || defined(__amd64__) || defined(_M_X64)) && !defined(_M_ARM64EC)
/** The target processor is x64. */
#define PLATFORM_ARCH_X64 1
#else
/** The target processor is not x64. */
#define PLATFORM_ARCH_X64 0
#endif

#if defined(__i386__) || defined(_M_IX86)
/** The target processor is 32-bit x86. */
#define PLATFORM_ARCH_X86 1
#else
/** The target processor is not 32-bit x86. */
#define PLATFORM_ARCH_X86 0
#endif

#if defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
/** The target processor is ARM64. */
#define PLATFORM_ARCH_ARM64 1
#else
/** The target processor is not ARM64. */
#define PLATFORM_ARCH_ARM64 0
#endif

#if defined(__arm__) || defined(_M_ARM)
/** The target processor is 32-bit ARM. */
#define PLATFORM_ARCH_ARM32 1
#else
/** The target processor is not 32-bit ARM. */
#define PLATFORM_ARCH_ARM32 0
#endif

#if defined(__riscv) && (__riscv_xlen == 64)
/** The target processor is 64-bit RISC-V. */
#define PLATFORM_ARCH_RISCV64 1
#else
/** The target processor is not 64-bit RISC-V. */
#define PLATFORM_ARCH_RISCV64 0
#endif

#if defined(__riscv) && (__riscv_xlen == 32)
/** The target processor is 32-bit RISC-V. */
#define PLATFORM_ARCH_RISCV32 1
#else
/** The target processor is not 32-bit RISC-V. */
#define PLATFORM_ARCH_RISCV32 0
#endif

/** compiler.h does not know the target processor. The base layer does not need to know it. */
#define PLATFORM_ARCH_UNKNOWN                                                                  \
    (!(PLATFORM_ARCH_X64 || PLATFORM_ARCH_X86 || PLATFORM_ARCH_ARM64 || PLATFORM_ARCH_ARM32 || \
       PLATFORM_ARCH_RISCV64 || PLATFORM_ARCH_RISCV32))

/* ---------------------------------------------------------------------------------------------
 * Data model
 *
 * The data model gives the size of each standard integer type and of a pointer. base.h uses
 * these sizes to select the primitive types.
 *
 * The data model macros of the compiler come before the processor family, because one processor
 * family can have two pointer sizes.
 * ------------------------------------------------------------------------------------------ */

#if defined(_WIN64) || defined(__LP64__) || defined(_LP64)
/** The number of bits in a pointer. The compiler tells that the platform has 64-bit pointers. */
#define PLATFORM_POINTER_BITS 64
#elif defined(_WIN32) || defined(__ILP32__) || defined(_ILP32)
/** The number of bits in a pointer. The compiler tells that the platform has 32-bit pointers. */
#define PLATFORM_POINTER_BITS 32
#elif PLATFORM_ARCH_X64 || PLATFORM_ARCH_ARM64 || PLATFORM_ARCH_RISCV64
/** The number of bits in a pointer. The processor family has 64-bit pointers. */
#define PLATFORM_POINTER_BITS 64
#elif PLATFORM_ARCH_X86 || PLATFORM_ARCH_ARM32 || PLATFORM_ARCH_RISCV32
/** The number of bits in a pointer. The processor family has 32-bit pointers. */
#define PLATFORM_POINTER_BITS 32
#else
#error "compiler.h cannot find the size of a pointer on this platform."
#endif

#if PLATFORM_POINTER_BITS == 32

/** The data model is ILP32: `int`, `long`, and a pointer have 32 bits. */
#define PLATFORM_DATA_MODEL_ILP32 1
#define PLATFORM_DATA_MODEL_LLP64 0
#define PLATFORM_DATA_MODEL_LP64 0

/** The number of bits in each standard integer type for ILP32. */
#define PLATFORM_CHAR_BITS 8
#define PLATFORM_SHORT_BITS 16
#define PLATFORM_INT_BITS 32
#define PLATFORM_LONG_BITS 32
#define PLATFORM_LONG_LONG_BITS 64

#elif PLATFORM_OS_WINDOWS

/** The data model is LLP64: `long` has 32 bits. `long long` and a pointer have 64 bits. */
#define PLATFORM_DATA_MODEL_ILP32 0
#define PLATFORM_DATA_MODEL_LLP64 1
#define PLATFORM_DATA_MODEL_LP64 0

/** The number of bits in each standard integer type for LLP64. */
#define PLATFORM_CHAR_BITS 8
#define PLATFORM_SHORT_BITS 16
#define PLATFORM_INT_BITS 32
#define PLATFORM_LONG_BITS 32
#define PLATFORM_LONG_LONG_BITS 64

#else

/** The data model is LP64: `long` and a pointer have 64 bits. */
#define PLATFORM_DATA_MODEL_ILP32 0
#define PLATFORM_DATA_MODEL_LLP64 0
#define PLATFORM_DATA_MODEL_LP64 1

/** The number of bits in each standard integer type for LP64. */
#define PLATFORM_CHAR_BITS 8
#define PLATFORM_SHORT_BITS 16
#define PLATFORM_INT_BITS 32
#define PLATFORM_LONG_BITS 64
#define PLATFORM_LONG_LONG_BITS 64

#endif

/* ---------------------------------------------------------------------------------------------
 * Byte order
 * ------------------------------------------------------------------------------------------ */

#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
/** The target stores the most significant byte of an integer first. */
#define PLATFORM_ENDIAN_BIG 1
#define PLATFORM_ENDIAN_LITTLE 0
#elif defined(__BIG_ENDIAN__) || defined(__ARMEB__) || defined(__AARCH64EB__)
/** The target stores the most significant byte of an integer first. */
#define PLATFORM_ENDIAN_BIG 1
#define PLATFORM_ENDIAN_LITTLE 0
#else
/** The target stores the least significant byte of an integer first. */
#define PLATFORM_ENDIAN_BIG 0
#define PLATFORM_ENDIAN_LITTLE 1
#endif

/* ---------------------------------------------------------------------------------------------
 * Extensions
 * ------------------------------------------------------------------------------------------ */

#if COMPILER_CLANG || COMPILER_GCC

/** The unsigned integer type that the compiler uses for the size of an object. */
#define COMPILER_SIZE_TYPE __SIZE_TYPE__

/** Marks a function that does not return to its caller. Put it before the declaration. */
#define COMPILER_NO_RETURN __attribute__((noreturn))

/** Marks a function that the compiler must not expand in line. Put it before the declaration. */
#define COMPILER_NO_INLINE __attribute__((noinline))

/** Marks a function that the compiler must expand in line. Use it in place of `inline`. */
#define COMPILER_FORCE_INLINE inline __attribute__((always_inline))

/** Gives the alignment of a type in bytes. */
#define COMPILER_ALIGN_OF(Type) (__extension__ _Alignof(Type))

/** Gives the offset in bytes of a member from the start of its struct type. */
#define COMPILER_OFFSET_OF(Type, Member) __builtin_offsetof(Type, Member)

/** Gives 1 if the condition is true, and 0 if not. Tells the compiler that 1 is the usual result. */
#define COMPILER_LIKELY(Condition) __builtin_expect(!!(Condition), 1)

/** Gives 1 if the condition is true, and 0 if not. Tells the compiler that 0 is the usual result. */
#define COMPILER_UNLIKELY(Condition) __builtin_expect(!!(Condition), 0)

/** Shows that one `case` continues into the subsequent `case` on purpose. Use it as a statement. */
#define COMPILER_FALLTHROUGH __attribute__((fallthrough))

/** Stops the program immediately at this point. The call does not return. */
#define COMPILER_TRAP() __builtin_trap()

/** Calls `memcpy`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_COPY(Destination, Source, Size) __builtin_memcpy((Destination), (Source), (Size))

/** Calls `memmove`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_MOVE(Destination, Source, Size) __builtin_memmove((Destination), (Source), (Size))

/** Calls `memset`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_FILL(Destination, Value, Size) __builtin_memset((Destination), (Value), (Size))

/** Calls `memcmp`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_COMPARE(Left, Right, Size) __builtin_memcmp((Left), (Right), (Size))

/** The compiler has thread-local storage. */
#define COMPILER_HAS_THREAD_LOCAL 1

/** Marks an object that has one copy for each thread. Put it after `static` or `extern`. */
#define COMPILER_THREAD_LOCAL __thread

/** Puts an object in a named section of the object file. Put it before the declaration. */
#define COMPILER_SECTION(Name) __attribute__((section(Name)))

/** Marks a declaration of an object that the program can lack. Its address is then `NULL`. */
#define COMPILER_WEAK __attribute__((weak))

#elif COMPILER_MSVC

#if PLATFORM_POINTER_BITS == 64
/** The unsigned integer type that the compiler uses for the size of an object. */
#define COMPILER_SIZE_TYPE unsigned __int64
#else
/** The unsigned integer type that the compiler uses for the size of an object. */
#define COMPILER_SIZE_TYPE unsigned int
#endif

/** Marks a function that does not return to its caller. Put it before the declaration. */
#define COMPILER_NO_RETURN __declspec(noreturn)

/** Marks a function that the compiler must not expand in line. Put it before the declaration. */
#define COMPILER_NO_INLINE __declspec(noinline)

/** Marks a function that the compiler must expand in line. Use it in place of `inline`. */
#define COMPILER_FORCE_INLINE __forceinline

/** Gives the alignment of a type in bytes. */
#define COMPILER_ALIGN_OF(Type) __alignof(Type)

/** Gives the offset in bytes of a member from the start of its struct type. */
#define COMPILER_OFFSET_OF(Type, Member) ((COMPILER_SIZE_TYPE) & (((Type*)0)->Member))

/** Gives 1 if the condition is true, and 0 if not. MSVC has no hint for the usual result. */
#define COMPILER_LIKELY(Condition) (!!(Condition))

/** Gives 1 if the condition is true, and 0 if not. MSVC has no hint for the usual result. */
#define COMPILER_UNLIKELY(Condition) (!!(Condition))

/** Shows that one `case` continues into the subsequent `case` on purpose. Use it as a statement. */
#define COMPILER_FALLTHROUGH ((void)0)

/** Stops the process immediately. MSVC expands each call in line. */
__declspec(noreturn) void __fastfail(unsigned int code);
#pragma intrinsic(__fastfail)

/** Stops the program immediately at this point. The call does not return. */
#define COMPILER_TRAP() __fastfail(7)

/** Calls `memcpy`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_COPY(Destination, Source, Size) memcpy((Destination), (Source), (Size))

/** Calls `memmove`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_MOVE(Destination, Source, Size) memmove((Destination), (Source), (Size))

/** Calls `memset`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_FILL(Destination, Value, Size) memset((Destination), (Value), (Size))

/** Calls `memcmp`. The compiler can expand the call in line. */
#define COMPILER_MEMORY_COMPARE(Left, Right, Size) memcmp((Left), (Right), (Size))

/** The compiler has thread-local storage. */
#define COMPILER_HAS_THREAD_LOCAL 1

/** Marks an object that has one copy for each thread. Put it after `static` or `extern`. */
#define COMPILER_THREAD_LOCAL __declspec(thread)

/** Puts an object in a named section of the object file. Put it before the declaration. */
#define COMPILER_SECTION(Name) __pragma(section(Name, read, write)) __declspec(allocate(Name))

/** MSVC has no weak declaration. A declared object must exist. */
#define COMPILER_WEAK

#else

#include <stddef.h>

/** The unsigned integer type that the compiler uses for the size of an object. */
#define COMPILER_SIZE_TYPE size_t

/** Standard C99 has no mark for a function that does not return. */
#define COMPILER_NO_RETURN

/** Standard C99 has no mark for a function that the compiler must not expand in line. */
#define COMPILER_NO_INLINE

/** Standard C99 has only `inline`, which is a request and not a rule. */
#define COMPILER_FORCE_INLINE inline

/** Gives the alignment of a type in bytes. */
#define COMPILER_ALIGN_OF(Type) \
    offsetof(                   \
        struct {                \
            char first;         \
            Type second;        \
        },                      \
        second)

/** Gives the offset in bytes of a member from the start of its struct type. */
#define COMPILER_OFFSET_OF(Type, Member) offsetof(Type, Member)

/** Gives 1 if the condition is true, and 0 if not. Standard C99 has no hint for the usual result. */
#define COMPILER_LIKELY(Condition) (!!(Condition))

/** Gives 1 if the condition is true, and 0 if not. Standard C99 has no hint for the usual result. */
#define COMPILER_UNLIKELY(Condition) (!!(Condition))

/** Shows that one `case` continues into the subsequent `case` on purpose. Use it as a statement. */
#define COMPILER_FALLTHROUGH ((void)0)

/** Stops the program at this point with a write to the address zero. */
#define COMPILER_TRAP() ((void)(*(volatile char*)0 = 0))

/** Calls `memcpy`. */
#define COMPILER_MEMORY_COPY(Destination, Source, Size) memcpy((Destination), (Source), (Size))

/** Calls `memmove`. */
#define COMPILER_MEMORY_MOVE(Destination, Source, Size) memmove((Destination), (Source), (Size))

/** Calls `memset`. */
#define COMPILER_MEMORY_FILL(Destination, Value, Size) memset((Destination), (Value), (Size))

/** Calls `memcmp`. */
#define COMPILER_MEMORY_COMPARE(Left, Right, Size) memcmp((Left), (Right), (Size))

/** Standard C99 has no thread-local storage. */
#define COMPILER_HAS_THREAD_LOCAL 0

/** Standard C99 has no thread-local storage. All threads use one copy of the object. */
#define COMPILER_THREAD_LOCAL

/** Standard C99 has no control for the section of an object. */
#define COMPILER_SECTION(Name)

/** Standard C99 has no weak declaration. A declared object must exist. */
#define COMPILER_WEAK

#endif

/* ---------------------------------------------------------------------------------------------
 * The function `main`
 * ------------------------------------------------------------------------------------------ */

#if (COMPILER_CLANG || COMPILER_GCC) && (defined(__MINGW32__) || defined(__CYGWIN__))
/** The compiler puts a call to `COMPILER_MAIN_START` at the start of the function `main`. */
#define COMPILER_HAS_MAIN_START 1
#else
/** The compiler adds no call to the function `main`. */
#define COMPILER_HAS_MAIN_START 0
#endif

/** The name of the function that some compilers call at the start of the function `main`. */
#define COMPILER_MAIN_START __main

/* ---------------------------------------------------------------------------------------------
 * Shared libraries
 *
 * A shared library gives its interface to other files through a table of symbols. A Windows
 * library names each symbol of the table. A library for a different system hides each symbol
 * that does not have the default visibility, if the compiler gets the option for it.
 * ------------------------------------------------------------------------------------------ */

#if PLATFORM_OS_WINDOWS && (COMPILER_CLANG || COMPILER_GCC)
/** Puts a function in the symbol table of the shared library that defines it. */
#define COMPILER_EXPORT __attribute__((dllexport))
/** Declares a function that a different shared library defines. */
#define COMPILER_IMPORT __attribute__((dllimport))
#elif PLATFORM_OS_WINDOWS && COMPILER_MSVC
/** Puts a function in the symbol table of the shared library that defines it. */
#define COMPILER_EXPORT __declspec(dllexport)
/** Declares a function that a different shared library defines. */
#define COMPILER_IMPORT __declspec(dllimport)
#elif COMPILER_CLANG || COMPILER_GCC
/** Puts a function in the symbol table of the shared library that defines it. */
#define COMPILER_EXPORT __attribute__((visibility("default")))
/** Declares a function that a different shared library defines. */
#define COMPILER_IMPORT __attribute__((visibility("default")))
#else
/** Standard C99 has no shared libraries. Each function is in the symbol table. */
#define COMPILER_EXPORT
/** Standard C99 has no shared libraries. */
#define COMPILER_IMPORT
#endif

/* ---------------------------------------------------------------------------------------------
 * Runtime functions
 *
 * A compiler can call these four functions for code that does not name them, such as the copy
 * of a struct. The C standard library usually supplies them. This library does not use the C
 * standard library, thus runtime.c defines them.
 * ------------------------------------------------------------------------------------------ */

#if defined(SHMO_RUNTIME_BUILD) && !defined(SHMO_STATIC)
/** The runtime library defines the four functions, and exports them. */
#define COMPILER_RUNTIME_EXPORT COMPILER_EXPORT
/** Marks a helper function of the runtime library. The shared library exports it. */
#define COMPILER_HELPER_EXPORT COMPILER_EXPORT
#else
/** An image that does not build the runtime library declares the four functions with no mark. */
#define COMPILER_RUNTIME_EXPORT
/** Marks a helper function of the runtime library. A static library exports nothing. */
#define COMPILER_HELPER_EXPORT
#endif

#if !COMPILER_ASSEMBLY

/**
 * Copies bytes between two blocks that do not overlap.
 *
 * @param destination The block that receives the bytes.
 * @param source The block that supplies the bytes.
 * @param size The number of bytes.
 * @return `destination`.
 */
COMPILER_RUNTIME_EXPORT void* memcpy(void* destination, const void* source, COMPILER_SIZE_TYPE size);

/**
 * Copies bytes between two blocks that can overlap.
 *
 * @param destination The block that receives the bytes.
 * @param source The block that supplies the bytes.
 * @param size The number of bytes.
 * @return `destination`.
 */
COMPILER_RUNTIME_EXPORT void* memmove(void* destination, const void* source, COMPILER_SIZE_TYPE size);

/**
 * Sets each byte of a block to one value.
 *
 * @param destination The block that receives the value.
 * @param value The value. The function uses only its lowest 8 bits.
 * @param size The number of bytes.
 * @return `destination`.
 */
COMPILER_RUNTIME_EXPORT void* memset(void* destination, int value, COMPILER_SIZE_TYPE size);

/**
 * Compares two blocks byte by byte. Each byte is an unsigned number.
 *
 * @param left The first block.
 * @param right The second block.
 * @param size The number of bytes.
 * @return Zero if the blocks are equal. A negative number if the first byte that is different
 *         is smaller in `left`. A positive number if it is larger in `left`.
 */
COMPILER_RUNTIME_EXPORT int memcmp(const void* left, const void* right, COMPILER_SIZE_TYPE size);

#endif

#if COMPILER_CLANG

/**
 * Starts the region that defines the runtime functions. In the region, the compiler does not
 * replace a loop with a call to a runtime function.
 */
#define COMPILER_RUNTIME_BEGIN _Pragma("clang attribute push(__attribute__((no_builtin)), apply_to = function)")

/** Ends the region that defines the runtime functions. */
#define COMPILER_RUNTIME_END _Pragma("clang attribute pop")

/** The value 1 if the compiler has `COMPILER_BYTES_COPY` and `COMPILER_BYTES_FILL`, and 0 if not. */
#define COMPILER_HAS_BYTE_INSTRUCTIONS 0

#elif COMPILER_GCC

/**
 * Starts the region that defines the runtime functions. In the region, the compiler does not
 * replace a loop with a call to a runtime function.
 */
#define COMPILER_RUNTIME_BEGIN _Pragma("GCC push_options") _Pragma("GCC optimize(\"no-tree-loop-distribute-patterns\")")

/** Ends the region that defines the runtime functions. */
#define COMPILER_RUNTIME_END _Pragma("GCC pop_options")

/** The value 1 if the compiler has `COMPILER_BYTES_COPY` and `COMPILER_BYTES_FILL`, and 0 if not. */
#define COMPILER_HAS_BYTE_INSTRUCTIONS 0

#elif COMPILER_MSVC

#pragma intrinsic(memcpy, memmove, memset, memcmp)

/**
 * Starts the region that defines the runtime functions. In the region, the compiler does not
 * replace a loop with a call to a runtime function, and it permits the definitions.
 */
#define COMPILER_RUNTIME_BEGIN __pragma(function(memcpy, memmove, memset, memcmp)) __pragma(optimize("", off))

/** Ends the region that defines the runtime functions. */
#define COMPILER_RUNTIME_END __pragma(optimize("", on))

#if PLATFORM_ARCH_X64 || PLATFORM_ARCH_X86

/**
 * The function of MSVC for the processor instruction that copies bytes. The compiler puts the instruction in
 * place of the call, also in a region with no optimization.
 */
void __movsb(unsigned char* destination, const unsigned char* source, COMPILER_SIZE_TYPE count);

/** The function of MSVC for the processor instruction that fills bytes. Refer to `__movsb`. */
void __stosb(unsigned char* destination, unsigned char value, COMPILER_SIZE_TYPE count);
#pragma intrinsic(__movsb, __stosb)

/** The value 1 if the compiler has `COMPILER_BYTES_COPY` and `COMPILER_BYTES_FILL`, and 0 if not. */
#define COMPILER_HAS_BYTE_INSTRUCTIONS 1

/** Copies `Size` bytes with one processor instruction, from the first byte to the last byte. */
#define COMPILER_BYTES_COPY(Destination, Source, Size) \
    __movsb((unsigned char*)(Destination), (const unsigned char*)(Source), (Size))

/** Sets `Size` bytes to a value with one processor instruction. */
#define COMPILER_BYTES_FILL(Destination, Value, Size) \
    __stosb((unsigned char*)(Destination), (unsigned char)(Value), (Size))

#else

/** The value 1 if the compiler has `COMPILER_BYTES_COPY` and `COMPILER_BYTES_FILL`, and 0 if not. */
#define COMPILER_HAS_BYTE_INSTRUCTIONS 0

#endif

#else

/** Starts the region that defines the runtime functions. Standard C99 has no control for it. */
#define COMPILER_RUNTIME_BEGIN

/** Ends the region that defines the runtime functions. */
#define COMPILER_RUNTIME_END

/** The value 1 if the compiler has `COMPILER_BYTES_COPY` and `COMPILER_BYTES_FILL`, and 0 if not. */
#define COMPILER_HAS_BYTE_INSTRUCTIONS 0

#endif

/* ---------------------------------------------------------------------------------------------
 * Helper functions
 *
 * On a 32-bit processor, a compiler calls helper functions for some operations on 64-bit
 * integers. Each family of compilers has its own names and its own rules for these functions.
 * The file runtime.c and the assembly files of the runtime define the functions of each family.
 * ------------------------------------------------------------------------------------------ */

#if (COMPILER_CLANG || COMPILER_GCC) && PLATFORM_ARCH_ARM32 && defined(__ARM_EABI__)
/** The compiler calls the helper functions of the ARM run-time ABI. */
#define COMPILER_HELPERS_ARM 1
/** The compiler does not call the helper functions of the Microsoft runtime for 32-bit x86. */
#define COMPILER_HELPERS_MSVC 0
/** The compiler does not call the helper functions of the GCC runtime. */
#define COMPILER_HELPERS_GNU 0
#elif PLATFORM_ARCH_X86 && defined(_MSC_VER)
/** The compiler does not call the helper functions of the ARM run-time ABI. */
#define COMPILER_HELPERS_ARM 0
/** The compiler calls the helper functions of the Microsoft runtime for 32-bit x86. */
#define COMPILER_HELPERS_MSVC 1
/** The compiler does not call the helper functions of the GCC runtime. */
#define COMPILER_HELPERS_GNU 0
#elif (COMPILER_CLANG || COMPILER_GCC) && (PLATFORM_POINTER_BITS == 32)
/** The compiler does not call the helper functions of the ARM run-time ABI. */
#define COMPILER_HELPERS_ARM 0
/** The compiler does not call the helper functions of the Microsoft runtime for 32-bit x86. */
#define COMPILER_HELPERS_MSVC 0
/** The compiler calls the helper functions of the GCC runtime. */
#define COMPILER_HELPERS_GNU 1
#else
/** The compiler does not call the helper functions of the ARM run-time ABI. */
#define COMPILER_HELPERS_ARM 0
/** The compiler does not call the helper functions of the Microsoft runtime for 32-bit x86. */
#define COMPILER_HELPERS_MSVC 0
/** The compiler does not call the helper functions of the GCC runtime. */
#define COMPILER_HELPERS_GNU 0
#endif

/** Gives the name of a helper function of the GCC runtime. */
#define COMPILER_HELPER_GNU(Name) __##Name

/** Gives the name of a helper function of the ARM run-time ABI. */
#define COMPILER_HELPER_ARM(Name) __aeabi_##Name

/** Gives the name of a helper function of the Microsoft runtime for 32-bit x86. */
#define COMPILER_HELPER_MSVC(Name) _##Name

#if COMPILER_HELPERS_ARM
/** Marks a helper function that gets and gives floating-point numbers in the integer registers. */
#define COMPILER_HELPER_ARM_CALL __attribute__((pcs("aapcs")))
#else
/** Only the ARM run-time ABI has a special rule for floating-point numbers in helper functions. */
#define COMPILER_HELPER_ARM_CALL
#endif

#if COMPILER_HELPERS_MSVC && COMPILER_CLANG

/** Marks a helper function that removes its arguments from the stack before it returns. */
#define COMPILER_HELPER_MSVC_CALL __attribute__((stdcall))

/** Makes a pragma from the arguments of a macro. */
#define COMPILER_HELPER_MSVC_PRAGMA(Text) _Pragma(#Text)

/**
 * Gives a helper function the name that the compiler calls, and exports it with that name. The
 * name of a `stdcall` function in an object file ends with `@` and the size of its arguments.
 * The compiler calls the name without that end.
 *
 * @param name The name of the helper function without its first underscore.
 * @param size The number of bytes that the arguments use on the stack.
 */
#if defined(SHMO_STATIC)
#define COMPILER_HELPER_MSVC_ALIAS(Name, Size) \
    COMPILER_HELPER_MSVC_PRAGMA(comment(linker, "/alternatename:__" #Name "=__" #Name "@" #Size))
#else
#define COMPILER_HELPER_MSVC_ALIAS(Name, Size)                                                    \
    COMPILER_HELPER_MSVC_PRAGMA(comment(linker, "/alternatename:__" #Name "=__" #Name "@" #Size)) \
    COMPILER_HELPER_MSVC_PRAGMA(comment(linker, "/export:__" #Name))
#endif

#else

/** Only Clang defines helper functions of the Microsoft runtime in C. */
#define COMPILER_HELPER_MSVC_CALL

/** Only Clang defines helper functions of the Microsoft runtime in C. */
#define COMPILER_HELPER_MSVC_ALIAS(Name, Size)

#endif

/* ---------------------------------------------------------------------------------------------
 * Symbol names
 * ------------------------------------------------------------------------------------------ */

#if defined(SHMO_SYMBOL_NAMES)
/* The build makes this file. It gives each function of the static libraries a symbol name with a prefix. */
#include "shmo/symbol_names.h"
#endif

#endif
