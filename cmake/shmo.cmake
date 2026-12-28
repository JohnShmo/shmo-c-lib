# The build rules of the library shmo, and of the programs and libraries that use it.
#
# Include this file in the top directory of a project, before add_subdirectory of the library.
# The file enables the languages that the library needs, and defines shmo_target_rules and
# shmo_target_link. Refer to docs/build.md.

include_guard(GLOBAL)

# The assembler is the C compiler. It must make code for the same target.
if(CMAKE_C_COMPILER_TARGET AND NOT CMAKE_ASM_COMPILER_TARGET)
    set(CMAKE_ASM_COMPILER_TARGET ${CMAKE_C_COMPILER_TARGET})
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    if(CMAKE_C_COMPILER_ID STREQUAL "MSVC" AND CMAKE_C_COMPILER_ARCHITECTURE_ID MATCHES "^(X86|x64)$")
        enable_language(ASM_MASM)
    elseif(NOT CMAKE_C_COMPILER_ID STREQUAL "MSVC")
        enable_language(ASM)
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    enable_language(ASM)
else()
    message(FATAL_ERROR
        "shmo has no platform layer for this system. "
        "Found: ${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR}.")
endif()

# A Windows computer cannot start a Linux executable. There, the tests start each executable
# with a script that uses the Windows Subsystem for Linux.
if(CMAKE_HOST_WIN32 AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        set(CMAKE_CROSSCOMPILING_EMULATOR "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../tests/wsl_run.py")
    endif()
endif()

# The size of the stack of an executable in bytes on Windows. On Linux, the kernel sets the size
# of the stack and increases the stack when it is necessary.
set(SHMO_STACK_SIZE 0x100000 CACHE STRING "The size of the stack of an executable on Windows, in bytes.")

# The prefix for the name of each function in the static libraries, such as `tool_`. With an empty
# prefix, each symbol has the name that the source code uses.
set(SHMO_STATIC_SYMBOL_PREFIX "" CACHE STRING "The prefix of the symbols of the static libraries.")

# Gives the C compiler and the linker of a target the options of an image that does not use the
# C runtime library. The function does not link a library. shmo_target_link calls it.
# The optional second argument is the prefix of the symbols of the libraries that the target links.
#
# The option /GS- removes the buffer security check of MSVC. That check calls the C runtime
# library. On Windows, a stack frame of one page or more calls the stack probe function, which
# the image imports from shmo_runtime.
#
# The option /Zl keeps the name of a C runtime library out of the objects of a static library. The
# program that links the library selects the form of the C runtime library, or uses none.
function(shmo_target_rules target)
    set(start platform_process_start)
    if(ARGC GREATER 1)
        set(start ${ARGV1}platform_process_start)
    endif()
    get_target_property(type ${target} TYPE)
    set_target_properties(${target} PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
        MSVC_RUNTIME_LIBRARY ""
        MSVC_RUNTIME_CHECKS "")

    if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:/GS->")
        if(type STREQUAL "STATIC_LIBRARY")
            target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:/Zl>")
        endif()
    else()
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:-ffreestanding;-fno-stack-protector>")
        get_target_property(fixed ${target} SHMO_FIXED_ADDRESSES)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND (type STREQUAL "EXECUTABLE" OR fixed))
            # The code of an executable has fixed addresses.
            target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:-fno-pie>")
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND type STREQUAL "STATIC_LIBRARY")
            # The code can go into a shared library, and it reads its thread-local objects without a call
            # to the dynamic loader. Thus it can also go into a program that has no dynamic loader.
            target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:C>:-fPIC;-ftls-model=initial-exec>")
        endif()
    endif()

    # On 32-bit x86, the name of a C function has an underscore before it in an object file.
    # The option /ENTRY adds the underscore, and the other options do not.
    set(entry ${start})
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows" AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(entry _${start})
    endif()

    if(CMAKE_C_COMPILER_LINKER_FRONTEND_VARIANT STREQUAL "MSVC")
        if(type STREQUAL "EXECUTABLE")
            target_link_options(${target} PRIVATE
                LINKER:/NODEFAULTLIB
                LINKER:/ENTRY:${start}
                LINKER:/INCLUDE:${entry}
                LINKER:/STACK:${SHMO_STACK_SIZE})
        elseif(type STREQUAL "SHARED_LIBRARY")
            target_link_options(${target} PRIVATE LINKER:/NODEFAULTLIB LINKER:/NOENTRY)
        endif()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        if(type STREQUAL "EXECUTABLE")
            target_link_options(${target} PRIVATE
                -nostdlib
                LINKER:--entry=${entry}
                LINKER:--undefined=${entry}
                "SHELL:-Xlinker --stack=${SHMO_STACK_SIZE}")
        elseif(type STREQUAL "SHARED_LIBRARY")
            target_link_options(${target} PRIVATE -nostdlib LINKER:--entry=0)
        endif()
    else()
        if(type STREQUAL "EXECUTABLE")
            target_link_options(${target} PRIVATE
                -nostdlib
                -no-pie
                LINKER:--entry=${start}
                LINKER:--undefined=${start})
            if(CMAKE_SYSTEM_PROCESSOR MATCHES "^riscv")
                # The start code of the C library sets the global pointer register. The executable
                # does not contain that code, thus the linker must not use the register.
                target_link_options(${target} PRIVATE LINKER:--no-relax)
            endif()
        elseif(type STREQUAL "SHARED_LIBRARY")
            target_link_options(${target} PRIVATE -nostdlib LINKER:-z,defs)
        endif()
    endif()

    # The dynamic loader of Linux finds the libraries in the directory of the image.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND type MATCHES "^(EXECUTABLE|SHARED_LIBRARY)$")
        set_target_properties(${target} PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    endif()
endfunction()

# Links a target to the library shmo.
#
# Without C_RUNTIME, the target does not use the C runtime library: it gets the rules of
# shmo_target_rules, the runtime library shmo_runtime, and the start library shmo_start. An
# executable then starts at platform_process_start and defines `i32 main(StringList args)`.
#
# With C_RUNTIME, the target uses the C runtime library and its start code. It gets only the
# library shmo.
#
# With STATIC, the target gets the static libraries in place of the shared libraries, and needs no
# library of shmo when it runs. With C_RUNTIME, it gets only shmo_static.
#
# The target can be a shared library. It then has a copy of shmo of its own, and it exports no
# function of shmo.
#
# With STATIC, the option LOADER is for an executable that also links a shared library. On Linux, the
# dynamic loader then starts it.
#
# The option VARIANT gives the end of the names of the libraries: a set whose symbols have a prefix.
function(shmo_target_link target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "C_RUNTIME;STATIC;LOADER" "VARIANT" "")
    get_target_property(type ${target} TYPE)
    # The end of the names of the static libraries whose code can go to each address, if the usual ones cannot.
    if(arg_STATIC AND TARGET shmo_static${arg_VARIANT}_pic)
        set(fixed TRUE)
        if(type STREQUAL "SHARED_LIBRARY")
            string(APPEND arg_VARIANT _pic)
        endif()
    else()
        set(fixed FALSE)
    endif()
    set_target_properties(${target} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    if(arg_STATIC)
        if(arg_C_RUNTIME)
            target_link_libraries(${target} PRIVATE shmo_static${arg_VARIANT})
            if(fixed AND type STREQUAL "EXECUTABLE")
                set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE OFF)
                target_link_options(${target} PRIVATE -no-pie)
            endif()
            return()
        endif()
        set(libraries shmo_start_static${arg_VARIANT} shmo_static${arg_VARIANT} shmo_runtime_static${arg_VARIANT})
        get_property(prefix TARGET shmo_start_static${arg_VARIANT} PROPERTY SHMO_SYMBOL_PREFIX)
        shmo_target_rules(${target} "${prefix}")
        if(CMAKE_C_COMPILER_LINKER_FRONTEND_VARIANT STREQUAL "MSVC")
            target_link_libraries(${target} PRIVATE ${libraries})
        else()
            # A GNU linker reads each static library one time. The start library has the objects that
            # the other two need on Windows, thus the linker reads the three as a group.
            list(JOIN libraries "," libraries)
            target_link_libraries(${target} PRIVATE "$<LINK_GROUP:RESCAN,${libraries}>")
        endif()
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND type STREQUAL "EXECUTABLE" AND NOT arg_LOADER)
            # The program has no interpreter. The kernel starts it, and the start code of shmo makes its
            # thread-local block.
            target_link_options(${target} PRIVATE LINKER:--no-dynamic-linker)
        endif()
        return()
    endif()
    target_link_libraries(${target} PRIVATE shmo${arg_VARIANT})
    if(arg_C_RUNTIME)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set_target_properties(${target} PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
            target_link_libraries(${target} PRIVATE kernel32)
        endif()
        return()
    endif()
    get_property(prefix TARGET shmo_start${arg_VARIANT} PROPERTY SHMO_SYMBOL_PREFIX)
    shmo_target_rules(${target} "${prefix}")
    target_link_libraries(${target} PRIVATE shmo_start${arg_VARIANT} shmo_runtime${arg_VARIANT})
endfunction()
