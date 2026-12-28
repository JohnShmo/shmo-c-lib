cmake_minimum_required(VERSION 4.0)

project(shmo
    VERSION 0.1.0
    DESCRIPTION "A C99 base library that does not need the C runtime library"
    LANGUAGES C)

if(PROJECT_IS_TOP_LEVEL)
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
        message(FATAL_ERROR "Use a build directory that is not the source directory.")
    endif()
    # On Windows, an executable finds a library in its own directory. Thus all images go there.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    enable_testing()
endif()

include(cmake/shmo.cmake)

option(SHMO_TESTS "Build the tests of shmo." ${PROJECT_IS_TOP_LEVEL})

# The images name each system library that they use.
set(CMAKE_C_STANDARD_LIBRARIES "")

# The options for the warnings of the C compiler. The assembler does not get them.
if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set(SHMO_WARNING_OPTIONS /W4)
else()
    set(SHMO_WARNING_OPTIONS
        -Wall
        -Wextra
        -Wpedantic
        -pedantic-errors
        -Wstrict-prototypes
        -Wmissing-prototypes
        -Werror=vla)
endif()

# Each operating system has one platform layer.
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    # The objects that a Windows image needs when it does not use the C runtime library: the
    # directory of its thread-local objects, and the mark of floating-point code. On 32-bit x86,
    # code for a thread-local object also uses a symbol that C cannot define. GCC does not use
    # the symbol.
    set(SHMO_IMAGE_THREAD_SOURCES src/image_windows_thread.c)
    if(CMAKE_C_COMPILER_ID STREQUAL "MSVC" AND CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "X86")
        list(APPEND SHMO_IMAGE_THREAD_SOURCES src/image_windows_msvc_x86.asm)
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        list(APPEND SHMO_IMAGE_THREAD_SOURCES src/image_windows_x86.S)
    endif()
    set(SHMO_PLATFORM_STATIC_SOURCES src/platform_windows.c)
    set(SHMO_IMAGE_SOURCES src/image_windows_float.c ${SHMO_IMAGE_THREAD_SOURCES})
    set(SHMO_PLATFORM_SOURCES ${SHMO_PLATFORM_STATIC_SOURCES} ${SHMO_IMAGE_SOURCES})
    set(SHMO_START_SOURCES src/start_windows.c ${SHMO_IMAGE_SOURCES})
else()
    # Each assembly file is for one processor family. For all other processors, it is empty.
    set(SHMO_PLATFORM_SOURCES
        src/platform_linux.c
        src/platform_linux_arm32.S
        src/platform_linux_arm64.S
        src/platform_linux_riscv.S
        src/platform_linux_x64.S
        src/platform_linux_x86.S)
    set(SHMO_PLATFORM_STATIC_SOURCES ${SHMO_PLATFORM_SOURCES})
    set(SHMO_START_SOURCES
        src/start_linux_arm32.S
        src/start_linux_arm64.S
        src/start_linux_riscv.S
        src/start_linux_x64.S
        src/start_linux_x86.S)
endif()

# The functions that the output of the C compiler calls for operations that the processor
# does not have. Some of these functions use registers in a way that C cannot express.
# On Windows, the library also contains the stack probe function. The library also has the
# remainder of a floating-point division, which C has no operator for.
set(SHMO_RUNTIME_SOURCES src/runtime.c src/runtime_float.c)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    if(CMAKE_C_COMPILER_ID STREQUAL "MSVC" AND CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "X86")
        list(APPEND SHMO_RUNTIME_SOURCES src/runtime_msvc_x86.asm)
    elseif(CMAKE_C_COMPILER_ID STREQUAL "MSVC" AND CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
        list(APPEND SHMO_RUNTIME_SOURCES src/runtime_windows_msvc_x64.asm)
    elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
        list(APPEND SHMO_RUNTIME_SOURCES src/runtime_windows_x86.S)
    elseif(CMAKE_C_COMPILER_ARCHITECTURE_ID MATCHES "ARM64")
        list(APPEND SHMO_RUNTIME_SOURCES src/runtime_windows_arm64.S)
    else()
        list(APPEND SHMO_RUNTIME_SOURCES src/runtime_windows_x64.S)
    endif()
else()
    # The file is empty for all processors that are not 32-bit ARM.
    list(APPEND SHMO_RUNTIME_SOURCES src/runtime_arm32.S)
endif()
set(SHMO_RUNTIME_STATIC_SOURCES ${SHMO_RUNTIME_SOURCES})
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    list(APPEND SHMO_RUNTIME_SOURCES src/image_windows_float.c)
endif()
set(SHMO_SOURCES
    src/arena.c
    src/array.c
    src/base.c
    src/command_line.c
    src/error_code.c
    src/file_io.c
    src/float_text.c
    src/hash.c
    src/json.c
    src/map.c
    src/string_builder.c
    src/string_utilities.c
    src/utf8.c)

# Adds a shared library of shmo. The library exports only the functions of its interface.
function(shmo_add_library name symbol)
    add_library(${name} SHARED ${ARGN})
    shmo_target_rules(${name})
    set_target_properties(${name} PROPERTIES DEFINE_SYMBOL ${symbol} C_VISIBILITY_PRESET hidden)
    target_include_directories(${name} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_compile_options(${name} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
endfunction()

# The runtime library: the functions that the output of the C compiler needs.
shmo_add_library(shmo_runtime SHMO_RUNTIME_BUILD ${SHMO_RUNTIME_SOURCES})
if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
    # MSVC does not export a function that it also knows as an intrinsic function.
    target_link_options(shmo_runtime PRIVATE
        LINKER:/EXPORT:memcpy LINKER:/EXPORT:memmove LINKER:/EXPORT:memset LINKER:/EXPORT:memcmp)
endif()

# The library: the base layer, the arena, the strings, JSON, the files, and the platform layer.
shmo_add_library(shmo SHMO_BUILD ${SHMO_SOURCES} ${SHMO_PLATFORM_SOURCES})
target_link_libraries(shmo PRIVATE shmo_runtime)
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(shmo PRIVATE kernel32)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    # The dynamic loader gives the thread-local objects of the library a place when the process
    # starts. The code then reads them without a call to the loader.
    target_compile_options(shmo PRIVATE "$<$<COMPILE_LANGUAGE:C>:-ftls-model=initial-exec>")
endif()

# The start library: the entry point of an executable that does not use the C runtime library.
add_library(shmo_start STATIC ${SHMO_START_SOURCES})
shmo_target_rules(shmo_start)
target_link_libraries(shmo_start PUBLIC shmo)
target_compile_options(shmo_start PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")

# The static libraries. A program that links them is one file that needs no library of shmo when it
# runs. They define SHMO_STATIC for themselves and for each program that links them: no function
# has a mark for import or export. The start library gives the objects that each Windows image
# needs, thus the other two static libraries do not have them. The code of an executable has fixed
# addresses, thus a program on Linux that links them must not be position-independent.
function(shmo_add_static_library name prefix names)
    list(TRANSFORM ARGN PREPEND "${shmo_SOURCE_DIR}/")
    add_library(${name} STATIC ${ARGN})
    shmo_target_rules(${name})
    set_target_properties(${name} PROPERTIES SHMO_SYMBOL_PREFIX "${prefix}")
    target_compile_definitions(${name} PUBLIC SHMO_STATIC)
    target_include_directories(${name} PUBLIC "${shmo_SOURCE_DIR}/include")
    if(NOT prefix STREQUAL "")
        target_compile_definitions(${name} PUBLIC SHMO_SYMBOL_NAMES)
        target_include_directories(${name} PUBLIC "${names}")
    endif()
    target_compile_options(${name} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
endfunction()

# The functions that get the prefix of the static libraries. SHMO_PUBLIC_FUNCTIONS has each function
# that a header declares. The first line of a declaration has the name of its function. The assembler
# files for Linux also have functions that only the source files of the library use. The functions that
# the C compiler calls keep their names, such as memcpy: a header marks them in a different way.
file(GLOB SHMO_HEADERS "${CMAKE_CURRENT_SOURCE_DIR}/include/shmo/*.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SHMO_HEADERS})
set(SHMO_INTERNAL_FUNCTIONS linux_set_thread_selector linux_system_call linux_write_thread_pointer)
set(SHMO_PUBLIC_FUNCTIONS "")
foreach(header IN LISTS SHMO_HEADERS)
    file(STRINGS "${header}" lines REGEX "^(SHMO_API|SHMO_RUNTIME_API|COMPILER_NO_RETURN) ")
    foreach(line IN LISTS lines)
        if(NOT line MATCHES "^[^(]*[ *]([a-z][a-z_0-9]*)[(]")
            message(FATAL_ERROR "The first line of this declaration in ${header} has no function name: ${line}")
        endif()
        list(APPEND SHMO_PUBLIC_FUNCTIONS ${CMAKE_MATCH_1})
    endforeach()
endforeach()

# Adds the three static libraries. The variant is the end of their names. The prefix is the start of
# the symbol name of each of their functions. For a prefix that is not empty, the function writes the
# header shmo/symbol_names.h with one macro for each function.
function(shmo_add_static_libraries variant prefix)
    if(NOT prefix MATCHES "^([A-Za-z_][A-Za-z_0-9]*)?$")
        message(FATAL_ERROR "SHMO_STATIC_SYMBOL_PREFIX must be the start of a C name. It is '${prefix}'.")
    endif()
    set(names "${CMAKE_CURRENT_BINARY_DIR}/symbol_names${variant}")
    if(NOT prefix STREQUAL "")
        set(text "/* The build of shmo made this file. It gives each function its symbol name in the static libraries. */\n")
        foreach(name IN LISTS SHMO_PUBLIC_FUNCTIONS SHMO_INTERNAL_FUNCTIONS)
            string(APPEND text "#define ${name} ${prefix}${name}\n")
        endforeach()
        file(CONFIGURE OUTPUT "${names}/shmo/symbol_names.h" CONTENT "${text}" @ONLY)
    endif()
    shmo_add_static_library(shmo_runtime_static${variant} "${prefix}" "${names}" ${SHMO_RUNTIME_STATIC_SOURCES})
    target_compile_definitions(shmo_runtime_static${variant} PRIVATE SHMO_RUNTIME_BUILD)
    shmo_add_static_library(shmo_static${variant} "${prefix}" "${names}"
        ${SHMO_SOURCES} ${SHMO_PLATFORM_STATIC_SOURCES})
    target_compile_definitions(shmo_static${variant} PRIVATE SHMO_BUILD)
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        target_link_libraries(shmo_static${variant} PUBLIC kernel32)
    endif()
    shmo_add_static_library(shmo_start_static${variant} "${prefix}" "${names}" ${SHMO_START_SOURCES})
    target_link_libraries(shmo_start_static${variant} PUBLIC shmo_static${variant})
endfunction()

shmo_add_static_libraries("" "${SHMO_STATIC_SYMBOL_PREFIX}")

if(SHMO_TESTS)
    add_subdirectory(tests)
endif()
