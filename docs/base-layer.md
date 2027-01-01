# Base layer

The base layer is the set of files that all other modules of the library use. It gives the facts about the platform, the primitive types, and the common macros. It also gives the memory functions, the arena, the collections, the maps, the sort, and the error code. The base layer contains no code for one specific module. This document also describes the runtime library `shmo_runtime`.

The document [Interface rules](interface-rules.md) gives the rules for the library functions that use the base layer.

In this document, "the compiler" is the C compiler.

## Files

| File | Contents |
| --- | --- |
| `include/shmo/compiler.h` | The facts about the C compiler and the platform, one macro name for each compiler extension, and the declarations of the four runtime functions |
| `include/shmo/base.h` | The primitive types, the constants, the utility macros, the mark `SHMO_API`, and the assertions |
| `src/base.c` | Build-time checks of the facts and of the primitive types |
| `include/shmo/memory_utilities.h` | Operations on blocks of bytes, and the `span` type |
| `include/shmo/arena.h`, `src/arena.c` | The arena: a block of memory that gives its bytes in parts |
| `include/shmo/collection.h` | The macro that defines the `list` type and the `array` type of one item type, and the collections of `u8`, `u32`, and `u64` values |
| `include/shmo/map.h`, `src/map.c` | The maps from a string or a number to a number |
| `include/shmo/hash.h`, `src/hash.c` | The hash functions |
| `include/shmo/array.h`, `src/array.c` | The sort of an array, and the search in an array that has a sequence |
| `include/shmo/error_code.h` | The error codes, and the access to the error code of the current thread |
| `src/error_code.c` | The object that holds the error code of each thread |
| `include/shmo/runtime.h` | Operations on 64-bit integers that use only 32-bit instructions, the remainder of a floating-point division, and the mark `SHMO_RUNTIME_API` |
| `src/runtime.c` | The functions that the output of a C compiler needs at link time |
| `src/runtime_float.c` | The remainder of a floating-point division |
| `src/runtime_arm32.S` | The helper functions for 32-bit ARM that C cannot express |
| `src/runtime_msvc_x86.asm` | The helper functions and the stack probe function for MSVC on 32-bit x86 |
| `src/runtime_msvc_x86.S` | The same helper functions for Clang |
| `src/runtime_windows_x64.S`, `src/runtime_windows_msvc_x64.asm`, `src/runtime_windows_x86.S`, `src/runtime_windows_arm64.S` | The stack probe function for the other compilers and processors on Windows |
| `src/image_windows_float.c` | The object `_fltused` of a Windows image |
| `tests/test.h` | The parts that the test programs use |
| `tests/base_test.c` | The test program for the base layer |
| `tests/arena_test.c` | The test program for the arena |
| `tests/map_test.c` | The test program for the maps and the hash functions |
| `tests/array_test.c` | The test program for the sort and the search |
| `tests/c_runtime_test.c` | The test program that uses the C runtime library |

The headers are in `include/shmo/`. A source file includes a header with the name of its directory, for example `#include "shmo/base.h"`. Each C source file includes `shmo/base.h`, directly or through a different header. `base.h` includes `compiler.h`. An assembly file includes only `shmo/compiler.h`. The guard macro of each header starts with `SHMO_`, for example `SHMO_BASE_H`.

`compiler.h` is the only file that contains identifiers for one specific compiler. All other files use the macros of `compiler.h`.

## Libraries

The build makes three libraries. The document [Build](build.md) gives the files of each library and the CMake functions `shmo_target_rules` and `shmo_target_link`.

| Library | Kind | Contents |
| --- | --- | --- |
| `shmo` | Shared | The base layer, the arena, the maps, the sort, the strings, the command line, JSON, the files, the platform layer, and the remainder of a floating-point division |
| `shmo_runtime` | Shared | The runtime functions, the helper functions, the integer functions of `runtime.h`, and on Windows the stack probe function |
| `shmo_start` | Static | The entry point of an executable, the function `COMPILER_MAIN_START`, and the objects that each Windows image needs |

`shmo` uses `shmo_runtime`.

`shmo_runtime` has only the functions that the C compiler calls, and the functions that these use. Only the tests of these functions call one of them by name. Thus an image that gets these functions from the C runtime library needs only `shmo`.

An image is an executable or a shared library. An image that uses the C runtime library links only `shmo`. The C runtime library then supplies the runtime functions and the helper functions to the code of that image. An image that does not use the C runtime library links `shmo`, `shmo_runtime`, and `shmo_start`.

### Exported functions

A shared library exports only the functions of its interface and the functions that the compiler calls. A C function that has no mark for export is not visible outside its library.

| Macro | File | Library | In the build of that library | In all other builds |
| --- | --- | --- | --- | --- |
| `SHMO_API` | `base.h` | `shmo` | `COMPILER_EXPORT` | `COMPILER_IMPORT` |
| `SHMO_RUNTIME_API` | `runtime.h` | `shmo_runtime` | `COMPILER_EXPORT` | `COMPILER_IMPORT` |
| `COMPILER_RUNTIME_EXPORT` | `compiler.h` | `shmo_runtime` | `COMPILER_EXPORT` | Empty |

The macro `SHMO_STATIC` makes the mark of the runtime functions empty, and the two others `COMPILER_HIDDEN`. Each static library defines it for itself and for each program that links it. Refer to [Build](build.md#static-libraries).

The macro `SHMO_SYMBOL_NAMES` tells `compiler.h` to include `shmo/symbol_names.h`. That file gives each function of a set of libraries a symbol name with a prefix. Refer to [The prefix of the symbols](build.md#the-prefix-of-the-symbols).

The build of `shmo` defines the macro `SHMO_BUILD`. The build of `shmo_runtime` defines the macro `SHMO_RUNTIME_BUILD`. `SHMO_API` marks the functions of `shmo`. `SHMO_RUNTIME_API` marks the functions of `runtime.h`. `COMPILER_RUNTIME_EXPORT` marks the four runtime functions. Refer to [Runtime functions](#runtime-functions).

`runtime.c` marks each helper function with `COMPILER_HELPER_EXPORT`. That macro is `COMPILER_EXPORT` in the build of `shmo_runtime`, and empty with `SHMO_STATIC`. The assembly files export their functions only without `SHMO_STATIC`. The build of the runtime library is the only build that contains `runtime.c`.

## Platform facts

Each fact is a macro that has the value 1 or 0. You can use a fact in `#if` and in `if`.

| Group | Macros | Rule |
| --- | --- | --- |
| Compiler | `COMPILER_CLANG`, `COMPILER_GCC`, `COMPILER_MSVC`, `COMPILER_UNKNOWN` | One macro has the value 1. |
| Source language | `COMPILER_ASSEMBLY` | The value is 1 in an assembly file, and 0 in a C file. |
| Helper functions | `COMPILER_HELPERS_GNU`, `COMPILER_HELPERS_ARM`, `COMPILER_HELPERS_MSVC` | Not more than one macro has the value 1. |
| Operating system | `PLATFORM_OS_WINDOWS`, `PLATFORM_OS_LINUX`, `PLATFORM_OS_MACOS`, `PLATFORM_OS_FREEBSD`, `PLATFORM_OS_NETBSD`, `PLATFORM_OS_OPENBSD`, `PLATFORM_OS_UNKNOWN` | One macro has the value 1. |
| Operating system interface | `PLATFORM_OS_POSIX` | The value is 1 for each system that has the POSIX interface. |
| Processor | `PLATFORM_ARCH_X64`, `PLATFORM_ARCH_X86`, `PLATFORM_ARCH_ARM64`, `PLATFORM_ARCH_ARM32`, `PLATFORM_ARCH_RISCV64`, `PLATFORM_ARCH_RISCV32`, `PLATFORM_ARCH_UNKNOWN` | One macro has the value 1. |
| Data model | `PLATFORM_DATA_MODEL_ILP32`, `PLATFORM_DATA_MODEL_LLP64`, `PLATFORM_DATA_MODEL_LP64` | One macro has the value 1. |
| Byte order | `PLATFORM_ENDIAN_LITTLE`, `PLATFORM_ENDIAN_BIG` | One macro has the value 1. |

An operating system or a processor that `compiler.h` does not know is not an error. The base layer needs only the data model. With a compiler that `compiler.h` does not know, the extension macros use standard C99 only.

### Data model

The data model gives the number of bits in each standard integer type and in a pointer. These macros hold the numbers:

- `PLATFORM_CHAR_BITS`
- `PLATFORM_SHORT_BITS`
- `PLATFORM_INT_BITS`
- `PLATFORM_LONG_BITS`
- `PLATFORM_LONG_LONG_BITS`
- `PLATFORM_POINTER_BITS`

`compiler.h` finds the pointer size first. It reads the data model macros of the compiler, such as `_WIN64`, `__LP64__`, and `__ILP32__`. If the compiler supplies none of them, `compiler.h` uses the processor family. If the processor family is also unknown, the build stops with an error message.

Then `compiler.h` selects the data model from the pointer size and the operating system.

| Pointer size | Operating system | Data model | `char` | `short` | `int` | `long` | `long long` |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 32 bits | All | ILP32 | 8 | 16 | 32 | 32 | 64 |
| 64 bits | Windows | LLP64 | 8 | 16 | 32 | 32 | 64 |
| 64 bits | All others | LP64 | 8 | 16 | 32 | 64 | 64 |

`base.c` compares each number in this table with the size that the C compiler uses. If a number is incorrect for the platform, the build stops.

## Primitive types

The platform facts select each primitive type. For each size, `base.h` examines the standard C types from the smallest to the largest. It takes the first type that has that size. Thus each primitive type is the smallest standard type that can hold its values.

| Type | Contents | Types that `base.h` examines, in sequence |
| --- | --- | --- |
| `i8`, `u8` | An integer that has 8 bits | `char` |
| `i16`, `u16` | An integer that has 16 bits | `short`, `int` |
| `i32`, `u32` | An integer that has 32 bits | `int`, `long` |
| `i64`, `u64` | An integer that has 64 bits | `long`, `long long` |
| `isize`, `usize` | A size or a count of objects in memory | `i32` and `u32`, `i64` and `u64` |
| `iptr`, `uptr` | An integer that can hold a pointer | `i32` and `u32`, `i64` and `u64` |
| `bool8` | A truth value that has 8 bits | `i8` |
| `bool32` | A truth value that has 32 bits | `i32` |
| `f32` | A floating-point number that has 32 bits | `float` |
| `f64` | A floating-point number that has 64 bits | `double` |

A type name that starts with `i` has a sign. A type name that starts with `u` has no sign. If no standard type has the necessary size, the build stops with an error message.

The data model changes the result for some types.

| Data model | `i64` | `usize` | `uptr` |
| --- | --- | --- | --- |
| ILP32 | `long long` | `unsigned int` | `unsigned int` |
| LLP64 | `long long` | `unsigned long long` | `unsigned long long` |
| LP64 | `long` | `unsigned long` | `unsigned long` |

### Names

| Kind of name | Form | Example |
| --- | --- | --- |
| Function, type, variable, parameter, and field of a struct or a union | `snake_case` | `string_find`, `string_list`, `item_count` |
| Field that is private by convention | `_` and then `snake_case` | `_next` |
| Macro, constant, and member of an enumeration | `SCREAMING_SNAKE_CASE` | `ARRAY_COUNT`, `ERROR_CODE_NONE` |
| Parameter of a function-like macro | `PascalCase` | `Type`, `Count` |

The name of a function has the form `module_subject_verb_object`. The subject is the thing that the function acts on. The object is the thing that the function gives, finds, makes, adds, or writes. The name omits each part that the function does not have.

| Function | Module | Subject | Verb | Object |
| --- | --- | --- | --- | --- |
| `string_compare` | `string` | | `compare` | |
| `arena_get_mark` | `arena` | | `get` | `mark` |
| `platform_open_directory` | `platform` | | `open` | `directory` |
| `platform_directory_close` | `platform` | `directory` | `close` | |

A function that makes a value of a type can have the name of that type before the verb, as `string_list_make`. A companion function has a suffix at the end of the name: `_size`, as `platform_get_environment_size`, or `_in_arena`, as `platform_get_environment_in_arena`.

A primitive type, such as `i32` or `usize`, obeys the rule of the types. A parameter or a local variable does not have the name of its type, because the type already tells what it is. The subject of the functions of a module has the name `self`, as in `arena_allocate(arena* self, ...)`. The other parameters have the names of their roles, as `memory` for the arena of the results.

The option `GlobalVariableIgnoredRegexp` in `.clang-tidy` permits the global names that the Microsoft linker needs. These are `_fltused`, and the names of the thread storage that start with `_tls_`.

### `usize` and the size type of the C compiler

The C compiler has its own type for the size of an object. `COMPILER_SIZE_TYPE` is the name of that type. On some 32-bit platforms, that type is `unsigned long` and `usize` is `unsigned int`. The two types have the same size, but the C compiler does not accept one in place of the other.

Use `usize` in all source code. The runtime functions are the only exception. The C compiler knows these functions, and it does not accept a declaration that has a different size type.

## Constants

| Macro | Value |
| --- | --- |
| `NULL` | A pointer that does not point to an object |
| `TRUE`, `FALSE` | The two values of `bool8` and `bool32` |
| `I8_MIN`, `I16_MIN`, `I32_MIN`, `I64_MIN` | The smallest value of each signed integer type |
| `I8_MAX`, `I16_MAX`, `I32_MAX`, `I64_MAX` | The largest value of each signed integer type |
| `U8_MAX`, `U16_MAX`, `U32_MAX`, `U64_MAX` | The largest value of each unsigned integer type |
| `ISIZE_MIN`, `ISIZE_MAX`, `USIZE_MAX` | The limits of `isize` and `usize` |
| `IPTR_MIN`, `IPTR_MAX`, `UPTR_MAX` | The limits of `iptr` and `uptr` |
| `BUILD_DEBUG` | 1 if the build keeps the debug checks, and 0 if not |

`base.h` defines `NULL`, `TRUE`, and `FALSE` only if they have no definition. Thus a source file can include `base.h` together with an operating system header or a header of the C standard library.

The build removes the debug checks if the macro `NDEBUG` has a definition. The Release build type of CMake defines `NDEBUG`.

## Utility macros

| Macro | Result |
| --- | --- |
| `ARRAY_COUNT(array)` | The number of elements in an array |
| `MIN(left, right)` | The smaller of two values |
| `MAX(left, right)` | The larger of two values |
| `CLAMP(value, low, high)` | The value, kept between `low` and `high` |
| `KILOBYTES(count)`, `MEGABYTES(count)`, `GIGABYTES(count)` | A number of bytes as a `usize` |
| `IS_POWER_OF_TWO(value)` | 1 if the value is a power of two, and 0 if not |
| `ALIGN_DOWN(value, alignment)` | The largest multiple of `alignment` that is not larger than the value |
| `ALIGN_UP(value, alignment)` | The smallest multiple of `alignment` that is not smaller than the value |
| `UNUSED(value)` | No result. The macro shows that the code does not read a value on purpose. |
| `THREAD_LOCAL` | No result. The macro marks an object that has one copy for each thread. |
| `STRINGIFY(text)` | A string literal that contains the argument. A macro in the argument expands first. |
| `STRINGIFY_DIRECT(text)` | A string literal that contains the argument. A macro in the argument does not expand. |
| `CONCAT(left, right)` | One token that contains the two arguments. A macro in an argument expands first. |
| `CONCAT_DIRECT(left, right)` | One token that contains the two arguments. A macro in an argument does not expand. |

`MIN`, `MAX`, `CLAMP`, and `IS_POWER_OF_TWO` can evaluate an argument more than one time, and `ALIGN_UP` evaluates its alignment two times. Do not give them an argument that changes a value. For `ALIGN_DOWN` and `ALIGN_UP`, the alignment must be a power of two.

Put `THREAD_LOCAL` after `static` or `extern` in the declaration of an object. The loader of the operating system prepares the thread-local objects of the first thread before `main` starts. Refer to [Platform layer](platform-layer.md).

## Assertions

| Macro | Time of the check | Result if the condition is false |
| --- | --- | --- |
| `STATIC_ASSERT(condition, name)` | Build | The build stops. |
| `ASSERT(condition)` | Operation, in a debug build only | The program stops. |
| `ASSERT_ALWAYS(condition)` | Operation, in all builds | The program stops. |
| `UNREACHABLE()` | Operation, in all builds | The program stops when control gets to the macro. |

The name of a `STATIC_ASSERT` is an identifier that tells what the assertion examines. Each name must be unique in its scope. In a build without the debug checks, `ASSERT` does not evaluate its condition.

## Compiler extension macros

`compiler.h` gives one name to each extension. The name is the same for all compilers.

| Macro | Function |
| --- | --- |
| `COMPILER_SIZE_TYPE` | The type that the compiler uses for the size of an object |
| `COMPILER_NO_RETURN` | Marks a function that does not return to its caller |
| `COMPILER_NO_INLINE` | Marks a function that the compiler must not expand in line |
| `COMPILER_FORCE_INLINE` | Marks a function that the compiler must expand in line |
| `COMPILER_ALIGN_OF(type)` | Gives the alignment of a type in bytes |
| `COMPILER_OFFSET_OF(type, member)` | Gives the offset in bytes of a member of a struct type |
| `COMPILER_LIKELY(condition)`, `COMPILER_UNLIKELY(condition)` | Tell the compiler the usual result of a condition |
| `COMPILER_FALLTHROUGH` | Shows that one `case` continues into the subsequent `case` on purpose |
| `COMPILER_TRAP()` | Stops the program immediately |
| `COMPILER_MEMORY_COPY`, `COMPILER_MEMORY_MOVE`, `COMPILER_MEMORY_FILL`, `COMPILER_MEMORY_COMPARE` | Call the runtime functions. The compiler can expand the call in line. |
| `COMPILER_RUNTIME_BEGIN`, `COMPILER_RUNTIME_END` | Start and end the region that defines the runtime functions |
| `COMPILER_RUNTIME_EXPORT` | Marks the declarations of the four runtime functions for export in the build of the runtime library |
| `COMPILER_EXPORT` | Puts a function in the symbol table of the shared library that defines it |
| `COMPILER_IMPORT` | Declares a function that a different shared library defines |
| `COMPILER_HIDDEN` | Marks a function of a static library. The function stays in the image that links the library. |
| `COMPILER_HAS_MAIN_START` | A fact macro. The value is 1 if the compiler adds a call at the start of the function `main`. |
| `COMPILER_MAIN_START` | The name of the function that such a compiler calls at the start of `main`. The start library defines the function. |
| `COMPILER_HELPER_GNU(name)`, `COMPILER_HELPER_ARM(name)` | Give the name of a helper function of one family |
| `COMPILER_HELPER_ARM_CALL` | Marks a helper function that has a special rule for its arguments |
| `COMPILER_THREAD_LOCAL` | Marks an object that has one copy for each thread. Use `THREAD_LOCAL` in source code. |
| `COMPILER_HAS_THREAD_LOCAL` | A fact macro. The value is 1 if the compiler can make thread-local objects. |
| `COMPILER_SECTION(name)` | Puts an object in the section of the object file that has this name |
| `COMPILER_WEAK` | Marks the declaration of an object that the program can lack. The address of a missing object is `NULL`. |

If a compiler does not have an extension, the macro has a definition that is correct without it. For example, `COMPILER_NO_INLINE` is empty for a compiler that `compiler.h` does not know.

`COMPILER_THREAD_LOCAL` is also empty for such a compiler. All threads then use one copy of each object that has the mark.

`COMPILER_WEAK` is empty for MSVC and for a compiler that `compiler.h` does not know. With these compilers, a declared object must exist.

On Windows, `COMPILER_EXPORT` and `COMPILER_IMPORT` give the marks `dllexport` and `dllimport`. With Clang and GCC on a different system, the two macros give the default visibility. With a compiler that `compiler.h` does not know, the two macros are empty.

Only the objects of a Windows image use `COMPILER_SECTION`. Only the platform layer for Linux uses `COMPILER_WEAK`.

## Memory functions

`memory_utilities.h` contains the operations on blocks of bytes. Use these functions and not the runtime functions.

| Function | Operation |
| --- | --- |
| `memory_copy` | Copies bytes between two blocks that do not overlap |
| `memory_move` | Copies bytes between two blocks that can overlap |
| `memory_fill` | Sets each byte of a block to one value |
| `memory_zero` | Sets each byte of a block to zero |
| `memory_compare` | Compares two blocks and gives their sequence |
| `memory_match` | Tells if two blocks contain the same bytes |
| `memory_overlap` | Tells if two blocks have one or more bytes in common |

The header defines each function as `static inline`. A function calls a runtime function through a macro of `compiler.h`. In an image that uses the C runtime library, the C runtime library supplies that runtime function.

### The `span` type

A `span` is a block of bytes that a function can write. It has the members `data` and `size`. A caller gives a `span` to a function that needs memory for its result.

| Macro or function | Result |
| --- | --- |
| `SPAN_FROM_ARRAY(array)` | A `span` that contains all bytes of an array |
| `memory_make_span(data, size)` | A `span` for a pointer and a number of bytes |

## Arena

An arena is a block of memory that gives its bytes in parts, from the start to the end. The caller owns the block, and gives it to `arena_make` or `arena_make_reserved` as a `span`. A function that cannot know the size of its result gets an `arena*`. Refer to [Interface rules](interface-rules.md).

| Member | Contents |
| --- | --- |
| `data` | The first byte of the block |
| `size` | The number of usable bytes at the start of the block |
| `used` | The number of bytes from the start of the block to the first free byte |
| `reserved` | The number of bytes in a reserved block. Zero for an arena from `arena_make`. |
| `commit` | The function that makes more bytes of a reserved block usable, or `NULL` |

| Function or macro | Operation |
| --- | --- |
| `arena_make(block)` | Makes an arena from a block. All bytes are free and usable. |
| `arena_make_reserved(block, commit)` | Makes an arena from a reserved block. All bytes are free, and no byte is usable. |
| `arena_allocate(arena, size, alignment)` | Takes a part of `size` bytes from the free bytes |
| `arena_allocate_array(arena, count, size, alignment)` | Takes a part for `count` objects of `size` bytes |
| `arena_allocate_uninitialized(arena, size, alignment)`, `arena_allocate_array_uninitialized(arena, count, size, alignment)` | Take a part as the two functions above do, but do not set its bytes |
| `ARENA_ALLOCATE_ARRAY_UNINITIALIZED(arena, type, count)` | Takes a part for `count` objects of a type, and does not set its bytes |
| `ARENA_ALLOCATE(arena, type)` | Takes a part for one object of a type |
| `ARENA_ALLOCATE_ARRAY(arena, type, count)` | Takes a part for `count` objects of a type |
| `arena_get_free(arena)` | Gives the free bytes as a `span`, and does not take them |
| `arena_get_mark(arena)` | Gives the mark of the free bytes |
| `arena_reset(arena, mark)` | Makes free each part that the arena gave after the mark |
| `arena_reset_keep(arena, mark, part, size, alignment)` | Makes free each part that the arena gave after the mark, but keeps the bytes of one result. It gives the new place of the result. |

These rules apply:

- Each byte of a part is zero. The arena sets the bytes when it gives the part. Thus a part after `arena_reset` is also zero.
- A pointer into a part is not correct after `arena_reset` makes that part free. A debug build writes `ARENA_FREE_PATTERN` into the bytes of the part. Thus a test finds a use after the reset, because the old values are not there.
- A function that needs memory for its work takes a mark, does the work, and calls `arena_reset_keep` with its result. The result moves to the mark, and the arena gets back the memory of the work.
- A part from `arena_allocate_uninitialized` or `arena_allocate_array_uninitialized` does not get zero bytes. Such a byte can have each value. Use these functions only for a part whose bytes the caller writes before it reads them. They do the same work as the other two functions, but they do not write the part.
- A part starts at the first free address that its alignment permits. The alignment must be a power of two. The padding comes from the address, so that the block itself can start at each address.
- Two parts that have the alignment 1 and that follow each other are adjacent. Thus a function can write a text in parts, and the parts make one `string`. This rule also applies to a reserved arena, because its block is one range of addresses.
- A part of zero bytes gives an address, and takes no bytes.
- An arena does not call the system. A full arena is a failure with the code `ERROR_CODE_ARENA_FULL`. On failure, the arena does not change.
- `arena_get_free` includes the bytes of a reserved block that are not usable yet. For an arena that is `NULL` or that has no block, it gives a `span` that has `NULL` data.
- `arena_allocate_array` fails with `ERROR_CODE_SIZE_OVERFLOW` if the size of the part is too large for a `usize`.
- A block that has `NULL` data gives an arena that has no bytes. Each part from that arena fails with `ERROR_CODE_ARGUMENT_INVALID`.

An arena from `arena_make` can use each byte of its block. Its member `size` is the size of the block, and its members `reserved` and `commit` are zero. An arena that has no commit function uses only its `size` bytes. Thus a program can also make such an arena without `arena_make`. It sets `data` and `size`, and it sets each other member to zero. A program can also make `size` smaller, to give fewer bytes to the next parts.

### Reserved arena

A reserved block has addresses, but the system gives memory only to its usable bytes. `platform_reserve_memory` gives such a block, and `platform_memory_commit` makes its first bytes usable. Refer to [Platform layer](platform-layer.md#memory). Thus a reserved block can be much larger than the memory that its arena uses.

`arena_make_reserved` gets the block and a commit function. The function has the type `arena_commit_function`. It makes the first `size` bytes of the block usable, and it gives `FALSE` on failure. `platform_memory_commit` has this type. A test can give its own function.

The member `reserved` of the arena has the size of the block. The member `size` has the number of usable bytes, and it starts at zero.

```c
typedef bool32 (*arena_commit_function)(span block, usize size);
```

When a part needs bytes after the usable bytes, the arena calls the function:

1. The arena asks for two times the usable bytes.
2. If the part needs more bytes, or if the function fails, the arena asks for the bytes of the part. It rounds that number up to a multiple of `ARENA_COMMIT_UNIT`, which is 64 KiB.
3. If the function fails again, the part fails with `ERROR_CODE_ARENA_FULL`.

After a call that does not fail, the member `size` has the new number of usable bytes. The arena does not ask for more bytes than the block has. Because the arena asks for two times the usable bytes, the number of calls increases slowly. An arena that uses 64 MiB in small parts makes 11 calls.

`arena_reset` does not make bytes unusable. The bytes stay usable for the next parts.

`arena_make_reserved` with a `NULL` function gives an arena that cannot make bytes usable. Each part that needs a byte fails with `ERROR_CODE_ARENA_FULL`.

The caller gives the block back to the system after the last use of the arena. A block from `platform_reserve_memory` goes back with `platform_memory_release`.

## Collections

A collection is a sequence of items of one type. It refers to memory that it does not own. The name of a collection type tells if a function can change the items.

| Name | Items | Members |
| --- | --- | --- |
| `<item>_list` | A function can read the items but cannot change them. | `const <item> *data`, `usize size` |
| `<item>_array` | A function can change the items. | `<item> *data`, `usize size` |

The member `size` is the number of items, and not the number of bytes. To pass a collection to a function, copy the struct.

Use a list for a parameter if the function only reads the items. Use an array only if the function changes them.

The macro `COLLECTION_TYPEDEF(Type, Name)` in `collection.h` defines the two types of one item type. It also defines three functions. Use the macro at file scope, and put a semicolon after it.

```c
COLLECTION_TYPEDEF(string, string);
```

| Function | Result |
| --- | --- |
| `<item>_list_make(data, size)` | A list for a pointer and a number of items |
| `<item>_array_make(data, size)` | An array for a pointer and a number of items |
| `<item>_list_from_array(array)` | The items of an array as a list |

The argument `Type` is the type of one item. The argument `Name` is the start of each type name and of each function name. For the example, the macro defines `string_list`, `string_array`, `string_list_make`, `string_array_make`, and `string_list_from_array`.

`collection.h` also defines the collections of three primitive types, because many modules use them: `u8_list`, `u32_list`, and `u64_list`, with their `Array` types and functions.

C changes no array into a list automatically. Use `<item>_list_from_array`.

## Maps

A map finds the number that belongs to a key. A `string_map` has keys that are strings, and a `u64_map` has keys that are numbers. The value of each key is a `u64`. A program that has other values puts them in an array, and uses their positions as the values of the map.

```c
string_map names = string_map_make(memory, 64);
u64 index;

if (!string_map_set(&names, STRING_LITERAL("width"), 3)) {
    return error_code_get();
}
if (string_map_find(&names, name, &index)) {
    item_use(&items[index]);
}
```

| Function | Operation |
| --- | --- |
| `string_map_make(memory, count)`, `u64_map_make(memory, count)` | Makes a map with no entries that has memory for `count` keys |
| `string_map_set(&map, key, value)`, `u64_map_set(&map, key, value)` | Sets the value of a key. A new key gets a new entry. |
| `string_map_find(&map, key, &value)`, `u64_map_find(&map, key, &value)` | Finds the value of a key, and tells if the map has the key. The pointer to the value can be `NULL`. |

These rules apply:

- A map keeps its entries in the sequence in which the program added their keys. The members `entries` and `count` give access to them.
- A program can change the value of an entry, but not its key.
- A `string_map` does not copy the bytes of a key. They must stay the same while the map is in use.
- A key must not be in the free bytes of the arena. `string_map_set` fails with `ERROR_CODE_SPAN_OVERLAP` for such a key.
- A map does not remove a key.

A map that is full takes a block for two times the entries from its arena, and copies its entries. The old block stays in the arena until the caller resets it. Thus all blocks together have approximately two times the size of the last block, or less. A map that gets its number of keys at the start takes memory one time only.

A key that the map does not have is not a failure. `string_map_make` and `u64_map_make` give a map whose `entries` are `NULL` on failure. A map has `MAP_COUNT_MAX` entries at most.

## Hash functions

`hash_string(text)` gives a hash value of 64 bits for a string. A hash value of more than one part starts with `HASH_START`, and each function adds one part.

| Function | Operation |
| --- | --- |
| `hash_string(text)` | Gives the hash value of a string |
| `hash_add_bytes(hash, data, size)` | Adds bytes with the function FNV-1a of 64 bits |
| `hash_add_u64(hash, value)` | Adds a number. It is faster than the bytes of the number. |

The functions give the same values on each processor and in each run. Thus a person who selects the keys can find many keys that have one hash value. Such keys make a map slow. Do not use the maps for keys from a person or a computer that you do not trust.

## Sort and search

| Function | Operation |
| --- | --- |
| `array_sort(memory, items, count, size, compare, context)` | Puts the items of an array in a sequence |
| `array_find_first(items, count, size, key, compare, context)` | Gives the position of the first item that does not come before a key |
| `ARRAY_FIND_FIRST(Type, Items, Count, Member, Key)` | Gives the position of the first struct whose `u32` member is not smaller than a key |
| `ARRAY_FIND_AFTER(Type, Items, Count, Member, Key)` | Gives the position of the first struct whose `u32` member is larger than a key |
| `array_find_first_u32(items, count, key)` | Gives the position of the first `u32` value that is not smaller than a key |
| `array_find_first_u64(items, count, key)` | Gives the position of the first `u64` value that is not smaller than a key |

`array_sort` and `array_find_first` operate on items of each type. The caller gives a function of the type `array_compare_function`. It gives a negative number if its first item comes before its second item, a positive number if it comes after, and zero if not. The functions give the pointer `context` to it with no change.

```c
static i32 name_compare(const void* left, const void* right, const void* context) {
    UNUSED(context);
    return string_compare(*(const string*)left, *(const string*)right);
}

if (!array_sort(memory, names.data, names.size, sizeof(string), name_compare, NULL)) {
    return error_code_get();
}
```

- The sort is stable: two items for which the function gives zero keep their sequence.
- The number of comparisons increases as `count` times its logarithm. An array that already has the sequence needs fewer than `count` comparisons.
- The sort takes memory for one half of the items from the arena, and gives it back before it returns.
- On failure, the array does not change. The array must not be in the free bytes of the arena.

`array_find_first` divides the array into halves. Its result is also the place where the key can go into the array. A result that is equal to `count` shows that all items come before the key. The array has the key only if the item at the position is equal to it.

The other functions find a number. They are in the header and call no function for a comparison, thus they are faster than `array_find_first`. The array must have the sequence of the number.

```c
typedef struct line_mark {
    u32 position;
    u32 line;
} line_mark;

usize next = ARRAY_FIND_AFTER(line_mark, marks.data, marks.size, position, offset);
u32 line = (next > 0) ? marks.data[next - 1].line : 1;
```

- The two macros evaluate `Items`, `Count`, and `Key` one time each.
- The compiler reports a member that is not a `u32`, and items that do not have the type `Type`. It is an error in a build in which warnings are errors.
- The position that `ARRAY_FIND_AFTER` gives is also the number of the items that are not larger than the key. Each `u32` value is a correct key, also `U32_MAX`.
- Some sorted lists have a key in the 32 high bits of a `u64` value and other data in the 32 low bits. `array_find_first_u64` with the key `(u64)key << 32` finds the first item of such a key.
- `array_find_first_member_u32` and `array_find_after_member_u32` are the functions of the two macros. They get the size of an item and the position of the member, and they examine no type. Use them for an array that has no struct, such as pairs of numbers.

## Error code

Each thread has one error code. A library function that fails sets it. `error_code.h` declares the type `error_code` and the functions `error_code_get` and `error_code_set`.

The object that holds the error code is a thread-local object in `error_code.c`. The document [Interface rules](interface-rules.md) lists the codes and gives the rules for them.

## Runtime functions

A C compiler can call `memcpy`, `memmove`, `memset`, and `memcmp` for source code that does not name them. The copy of a struct is an example. The C runtime library usually supplies these functions. The library does not need the C runtime library, thus `runtime.c` defines them. The runtime library `shmo_runtime` contains `runtime.c`, and it exports the four functions.

`compiler.h` declares the four functions. The declarations have the same types as the declarations in `<string.h>`. Thus a source file can include `<string.h>` together with the headers of the library. In the build of the runtime library, `COMPILER_RUNTIME_EXPORT` marks the declarations for export. In all other builds, the declarations have no mark.

MSVC does not export a function that it also knows as an intrinsic function. Thus `CMakeLists.txt` gives the linker of MSVC one `/EXPORT` option for each of the four functions.

A compiler can also replace a loop with a call to one of these functions. In `runtime.c`, such a replacement makes a function that calls itself. `COMPILER_RUNTIME_BEGIN` and `COMPILER_RUNTIME_END` prevent the replacement in the region between them.

Some platforms have more functions of this type, and `runtime.c` defines them also:

- On macOS, the compiler can call `bzero` and `__bzero`.
- On 32-bit ARM, the compiler can call the memory functions of the ARM run-time ABI. `__aeabi_memcpy` is an example.

With MSVC, the region has no optimization, because MSVC has no control for the replacement alone. For x86 and x64, MSVC has functions for the processor instructions that copy bytes and fill bytes: `COMPILER_BYTES_COPY` and `COMPILER_BYTES_FILL`. `memcpy`, `memset`, and the copy of `memmove` from the first byte to the last byte use them. The fact macro `COMPILER_HAS_BYTE_INSTRUCTIONS` has the value 1 for such a compiler. The copy of `memmove` from the last byte to the first byte, and `memcmp`, are loops over the bytes with each compiler.

An image that uses the C runtime library gets the runtime functions from the C runtime library.

### Stack probe function

On Windows, the stack of a thread grows one page at a time. Windows gives a page to the stack when the code first touches the guard page below the stack. A function that has a stack frame of one page or more first calls a stack probe function. The stack probe function touches each page of the frame from the top. The C runtime library usually supplies it. On Windows, the runtime library defines it and exports it.

| File | Compiler and processor | Names in the object file |
| --- | --- | --- |
| `runtime_windows_x64.S` | Clang and GCC on x64 | `__chkstk` for Clang, `___chkstk_ms` for GCC |
| `runtime_windows_msvc_x64.asm` | MSVC on x64 | `__chkstk` |
| `runtime_windows_x86.S` | Clang and GCC on 32-bit x86 | `__chkstk` for Clang, `___chkstk_ms` for GCC |
| `runtime_msvc_x86.asm` | MSVC on 32-bit x86 | `__chkstk` |
| `runtime_windows_arm64.S` | Clang on ARM64 | `__chkstk` |

On x64 and on ARM64, the caller moves the stack pointer after the call. GCC on 32-bit x86 also moves it after the call. For Clang and MSVC on 32-bit x86, `__chkstk` moves the stack pointer itself.

The document [Build](build.md) gives the size of the stack of an executable.

### Objects of a Windows image

The Microsoft linker and the loader of Windows need some objects in each image. The C runtime library usually supplies them. For an image that does not use the C runtime library, the libraries of shmo supply them.

| Object | File | Use |
| --- | --- | --- |
| `_fltused` | `image_windows_float.c` | The linker looks for this object in each image that has floating-point code. The object has no other use. |
| `_tls_used`, `_tls_index`, `_tls_start`, `_tls_end` | `image_windows_thread.c` | The directory of the thread-local objects of the image. The loader reads it. |
| `__tls_array` | `image_windows_x86.S` for Clang, `image_windows_msvc_x86.asm` for MSVC | On 32-bit x86, code for a thread-local object reads the address of this symbol. GCC does not use the symbol. |

Each library contains the objects that it needs itself:

- `shmo` contains all of these files. The error code is a thread-local object of `shmo`, and the functions for numbers as text get floating-point numbers.
- `shmo_runtime` contains `image_windows_float.c`. The functions of `runtime.h` use floating-point numbers.
- `shmo_start` contains all of these files.

The linker takes a file from a static library only if the image refers to a symbol of that file. Thus each image gets one copy of an object, and only if the image needs it.

The document [Platform layer](platform-layer.md#image-objects-on-windows) gives the details of these objects.

## Helper functions

On a 32-bit processor, a C compiler calls helper functions for some operations on 64-bit integers. Division is an example. A library of the C compiler usually supplies these functions. An image that does not use the C runtime library does not link that library. Thus the runtime library defines the helper functions, and it exports them.

Each family of compilers has its own names and its own rules for the helper functions. `compiler.h` has one fact macro for each family.

| Fact macro | Family | Targets | Definition |
| --- | --- | --- | --- |
| `COMPILER_HELPERS_GNU` | The GCC runtime. `__udivdi3` is an example. | Clang and GCC for a 32-bit processor that is not ARM | `runtime.c` |
| `COMPILER_HELPERS_ARM` | The ARM run-time ABI. `__aeabi_uldivmod` is an example. | Clang and GCC for 32-bit ARM | `runtime.c` and `runtime_arm32.S` |
| `COMPILER_HELPERS_MSVC` | The Microsoft runtime. `_alldiv` is an example. | MSVC and Clang for 32-bit x86 on Windows | `runtime_msvc_x86.asm` for MSVC, and `runtime_msvc_x86.S` for Clang |

On a 64-bit processor, each of these fact macros has the value 0, and the runtime library defines no helper functions.

`runtime.h` declares the operations that the helper functions in `runtime.c` use. `SHMO_RUNTIME_API` marks each of them, thus the runtime library exports them.

| Functions | Operation |
| --- | --- |
| `runtime_u32_divide`, `runtime_i32_divide`, `runtime_u64_divide`, `runtime_i64_divide` | Divide two integers, and give the quotient and the remainder |
| `runtime_u64_multiply` | Multiplies two 64-bit integers |
| `runtime_u64_shift_left`, `runtime_u64_shift_right`, `runtime_i64_shift_right` | Move the bits of a 64-bit integer |
| `runtime_u64_to_f64`, `runtime_i64_to_f64`, `runtime_u64_to_f32`, `runtime_i64_to_f32` | Change a 64-bit integer into a floating-point number |
| `runtime_f64_to_u64`, `runtime_f64_to_i64` | Change a floating-point number into a 64-bit integer |

These functions use only operations that need no helper function. Thus a helper function cannot call itself. Do not call these functions from other source code. Use the C operators.

### The remainder of a floating-point division

C has no operator for the remainder of a floating-point division. The C runtime library has the function `fmod`. An image without the C runtime library calls the functions of `runtime.h` in `runtime_float.c`:

| Function | Operation |
| --- | --- |
| `runtime_f64_remainder`, `runtime_f32_remainder` | Give the remainder of the division of two `f64` or two `f32` numbers: the result of `fmod` and `fmodf` |

These rules apply:

- The result is `dividend - n * divisor`, where `n` is the quotient with its fraction removed. It has the sign of the dividend.
- The result is exact. Each processor gives the same bits, because the functions calculate with the bits of the numbers.
- A divisor of zero, a dividend that is infinite, and a NaN operand give NaN. An infinite divisor gives the dividend.
- On a 32-bit processor, these functions can use the helper functions for 64-bit integers. They are not helper functions themselves.
- The functions are in `shmo`, and not in `shmo_runtime`. Thus an image that uses the C runtime library has them also. An example is a program that links an object from a build without that library.

### Assembly files

A C source file contains no assembly instructions. Assembly instructions are in assembly files, and the build puts these files into the libraries.

Some helper functions get or give values in registers that a C function cannot use for that purpose. These functions are in three assembly files:

- `runtime_arm32.S` defines the two division functions of the ARM run-time ABI that give two 64-bit results. Each function calls a function of `runtime.c`.
- `runtime_msvc_x86.asm` defines the helper functions for MSVC. MSVC expects that a helper function changes only a small set of registers. Thus these functions call no C function.
- `runtime_msvc_x86.S` has the same instructions for the assembler of Clang. Clang calls four of the functions, and MSVC calls each of them. Thus a program that MSVC compiles can link the libraries that Clang makes. Change the two files together.

The stack probe functions and the symbol `__tls_array` are also in assembly files.

A file that has the suffix `.S` can include `shmo/compiler.h` and use the fact macros. In such a file, `COMPILER_ASSEMBLY` has the value 1, and `compiler.h` gives no C declarations. Each `.S` file is empty for a platform that does not use it. A file that has the suffix `.asm` is for the assembler of MSVC. The build uses it only for the compiler and the processor of that file.

On Windows, an assembly file exports its functions itself. A `.S` file puts the linker option `-export:` in the section `.drectve`. A `.asm` file uses `proc export`.

### Limits

- The runtime library has no functions for floating-point arithmetic. A 32-bit processor must have instructions for `f32` and `f64`.
- With MSVC for 32-bit x86, the helper functions use the SSE2 instructions. The option `/arch:IA32` makes the compiler call functions that the runtime library does not define.

## Tests

The program `shmo_base_test` examines the base layer during operation. The CMake test `base_layer_passes` runs it. `tests/base_test.c` contains the tests.

The tests compare the functions of `runtime.h` with the C operators and with known results. On a 32-bit processor, the C operators call the helper functions. Thus the tests also examine the helper functions.

The tests of the remainder functions use known results of `fmod`, and the special operands: zero, infinity, NaN, and negative zero. Random numbers `a * 2^p` and `b * 2^q`, also subnormal numbers, get an exact result from integers: `((a * 2^(p - q)) mod b) * 2^q`.

The tests also examine these subjects:

- The utility macros, the compiler extension macros, and the byte order
- The memory functions and the `span` type
- The copy of a large struct. The C compiler can call a runtime function for it.
- A function that has a stack frame of 64 kilobytes. On Windows, that function calls the stack probe function.
- The thread-local objects. The tests read the initial values and the alignment, and then they change the values.
- The error code of the first thread

The program `shmo_arena_test` examines the arena. The CMake test `arena_functions_pass` runs it. The tests examine these subjects:

- The alignment and the zero bytes of each part
- The padding after a block that starts at an odd address
- Adjacent parts
- Each failure, and the size overflow of an array
- The reset to a mark
- The free bytes before and after a part, also in a reserved arena
- An arena from its members, and a `size` that the test makes smaller
- A reserved arena with a commit function of the test. The tests examine the size of each call: two times the usable bytes, a part that needs more, and the end of the block. A function that refuses a size, and an arena that has no function, are also in the tests.
- Adjacent parts on the two sides of the end of the usable bytes, and a reset that keeps the usable bytes

The program `shmo_map_test` examines the maps and the hash functions. The CMake test `map_functions_pass` runs it. The tests set random keys and compare each map with a search through a list of all keys. They also make the arena full at many positions, and make sure that the map then stays the same. The hash functions have the known values of FNV-1a and of the generator SplitMix64.

The program `shmo_array_test` examines the sort and the search. The CMake test `array_functions_pass` runs it. The tests sort arrays of many sizes with items of 3 bytes and of 40 bytes. The keys are random, few, equal, in sequence, in the opposite sequence, or in sequence with one wrong item. Each test has an arena with exactly the necessary memory. It makes sure that each item is there one time, and that the sort is stable.

The program `shmo_c_runtime_test` uses the C runtime library and its start code. The CMake test `c_runtime_program_passes` runs it. `tests/c_runtime_test.c` includes `<string.h>` together with the headers of the library. The program links only `shmo`. It uses the memory functions of the C runtime library, an arena, a number as text, an environment variable, and the standard output stream. A build for a different system does not make this program, because that build has no C runtime library for the other system.

`tests/test.h` contains the macro `CHECK` and the function `test_table_run`. `test.h` includes `start.h`. Each test program that includes `test.h` defines the function `i32 main(string_list args)`, and gives its table of test functions to `test_table_run`.

`tests/arena_check.h` contains the function `test_arena_check`, which examines a function that has the suffix `_in_arena`. It calls the function with arenas from `arena_make` and from `arena_make_reserved`, and with different first free addresses. The arena has exactly the bytes of the result, then one byte less, and then sufficient bytes for two results. The function also examines the bytes before and after the arena, the mark, and the error code.

The tests of the collection types are in `tests/string_test.c`. They use the collections of strings, and they define the collections of a second item type.

The exit status of a test program is zero if all tests pass. If a test fails, the exit status is the position of that test in the table `TESTS`. The first test has the position 1.

The static assertions in `base.c` examine the facts and the types at build time. The library `shmo` contains `base.c`, thus each build of the library does these checks.

## How to add a platform

1. In `compiler.h`, add a fact macro for the operating system or the processor.
2. Add the fact macro to `PLATFORM_OS_UNKNOWN` or to `PLATFORM_ARCH_UNKNOWN`.
3. If the compiler supplies no data model macro, add the processor to the selection of `PLATFORM_POINTER_BITS`.
4. If the standard types have different sizes, add a branch to the data model table.
5. In `base.c`, add the fact macro to the assertion for its group.
6. If the platform layer has no code for the platform, add it. Refer to [Platform layer](platform-layer.md).
7. Build the libraries and the tests for the platform. Refer to [Build](build.md).
8. If the linker cannot find a helper function or a stack probe function, add the function to the runtime library.
9. Run the tests.

The typedef selection in `base.h` does not change for a platform that has a different data model. It reads only the numbers from the data model table.

## How to add a compiler

1. In `compiler.h`, add a fact macro for the compiler, and add it to `COMPILER_UNKNOWN`.
2. Add a branch for the compiler to the extension macros. Define each macro that the other branches define.
3. Add a branch for `COMPILER_EXPORT` and `COMPILER_IMPORT`.
4. Add a branch for `COMPILER_RUNTIME_BEGIN` and `COMPILER_RUNTIME_END`.
5. In `base.c`, add the fact macro to the assertion for the compilers.
6. Add presets for the compiler to `CMakePresets.json`.
7. Add the options of the compiler to `CMakeLists.txt` and to `cmake/shmo.cmake`.
