# The tests of shmo. Each test program defines its own function main.

# Adds a test program that does not use the C runtime library.
function(shmo_add_test_program name)
    add_executable(${name} ${ARGN})
    shmo_target_link(${name})
    target_compile_options(${name} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
endfunction()

# Adds a test program and the test that runs it.
function(shmo_add_test name test)
    shmo_add_test_program(${name} ${ARGN})
    add_test(NAME ${test} COMMAND ${name})
endfunction()

shmo_add_test(shmo_base_test base_layer_passes base_test.c)
shmo_add_test(shmo_arena_test arena_functions_pass arena_test.c)
shmo_add_test(shmo_string_test string_functions_pass string_test.c)
shmo_add_test(shmo_command_line_test command_line_functions_pass command_line_test.c)
shmo_add_test(shmo_json_test json_functions_pass json_test.c)
shmo_add_test(shmo_toml_test toml_functions_pass toml_test.c)
shmo_add_test(shmo_utf8_test utf8_functions_pass utf8_test.c)
shmo_add_test(shmo_float_text_test float_text_functions_pass float_text_test.c)
shmo_add_test(shmo_map_test map_functions_pass map_test.c)
shmo_add_test(shmo_array_test array_functions_pass array_test.c)
shmo_add_test(shmo_string_builder_test string_builder_functions_pass string_builder_test.c)

# The tests of other programs start the same test program as a child. The second test finds the
# line of the child in the output, thus the child has the standard output stream of its parent.
shmo_add_test(shmo_child_test child_functions_pass child_test.c)
if(WIN32)
    # The test of the interruptions of a terminal calls the system.
    target_link_libraries(shmo_child_test PRIVATE kernel32)
endif()
add_test(NAME child_streams_inherited COMMAND shmo_child_test --print-child)
set_tests_properties(child_streams_inherited PROPERTIES PASS_REGULAR_EXPRESSION "the child writes this line")

# A program that uses the C runtime library and its start code also uses the library. The
# program includes the headers of the C standard library next to the headers of shmo. A build
# for a different system has no C runtime library for that system.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(shmo_c_runtime_test c_runtime_test.c)
    shmo_target_link(shmo_c_runtime_test C_RUNTIME)
    target_compile_options(shmo_c_runtime_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
    add_test(NAME c_runtime_program_passes COMMAND shmo_c_runtime_test "a b" "é")

    # The debugger of this test is the test program: it traces a second process of the same program.
    add_executable(shmo_debugger_test debugger_test.c)
    shmo_target_link(shmo_debugger_test C_RUNTIME)
    target_compile_options(shmo_debugger_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
    add_test(NAME debugger_found COMMAND shmo_debugger_test)
endif()

# The tests of the platform layer start the test program with a script. The script makes a new
# working directory for each mode in the build tree, and examines the files and the output.
shmo_add_test_program(shmo_platform_test platform_test.c)

function(shmo_add_platform_test test mode)
    add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:shmo_platform_test>
        "-DEMULATOR=$<TARGET_PROPERTY:shmo_platform_test,CROSSCOMPILING_EMULATOR>"
        -DMODE=${mode}
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/platform_work
        -P ${CMAKE_CURRENT_SOURCE_DIR}/platform_run.cmake)
endfunction()

shmo_add_platform_test(platform_functions_pass functions)
shmo_add_platform_test(platform_streams_match streams)
shmo_add_platform_test(platform_input_matches input)
shmo_add_platform_test(platform_pipe_matches pipe)
shmo_add_platform_test(platform_pipe_full_stops pipe-full)
shmo_add_platform_test(platform_names_match names)
shmo_add_platform_test(platform_environment_matches environment)
shmo_add_platform_test(platform_wait_ends wait)

# The tests of the arguments start a test program and tell it which arguments to expect.
# Before the argument "--", each argument is the letter "x" and then the bytes of one expected
# argument in UTF-8 as hexadecimal digits. The arguments to examine come after "--".
shmo_add_test_program(shmo_argument_test argument_test.c)

add_test(NAME arguments_none_pass COMMAND shmo_argument_test --)
add_test(NAME arguments_plain_pass COMMAND shmo_argument_test
    x616c706861 x62657461 x2d6f x6f75742e6d71
    --
    "alpha" "beta" "-o" "out.mq")
add_test(NAME arguments_white_space_pass COMMAND shmo_argument_test
    x74776f20776f726473 x7461620968657265 x206564676520 x20
    --
    "two words" "tab\there" " edge " " ")
add_test(NAME arguments_quotation_marks_pass COMMAND shmo_argument_test
    x7361792022686922 x22 x612262 x2222 x2271756f74656420776f72647322
    --
    "say \"hi\"" "\"" "a\"b" "\"\"" "\"quoted words\"")
add_test(NAME arguments_backslashes_pass COMMAND shmo_argument_test
    x433a5c6469725c66696c652e6d71 x747261696c5c x74776f5c5c x6261636b5c226d61726b x696e2061206469725c x5c5c22
    --
    "C:\\dir\\file.mq" "trail\\" "two\\\\" "back\\\"mark" "in a dir\\" "\\\\\"")
add_test(NAME arguments_empty_pass COMMAND shmo_argument_test
    x61 x x62 x
    --
    "a" "" "b" "")
add_test(NAME arguments_characters_pass COMMAND shmo_argument_test
    xc3a9 xe4b8ade6968720e69687 xf09f9880 x61c2a062
    --
    "é" "中文 文" "😀" "a b")

# These tests make sure that the test program finds an argument that is not correct.
add_test(NAME arguments_different_bytes_fail COMMAND shmo_argument_test x61 -- b)
add_test(NAME arguments_different_count_fail COMMAND shmo_argument_test x61 -- a a)
set_tests_properties(arguments_different_bytes_fail arguments_different_count_fail PROPERTIES WILL_FAIL TRUE)

# Adds a test that starts a program with a number of arguments and examines its exit status.
# The optional last argument is EMPTY or TEXT: the standard error stream must be empty, or must
# have a message.
function(shmo_add_argument_count_test test program total status)
    add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:${program}>
        "-DEMULATOR=$<TARGET_PROPERTY:${program},CROSSCOMPILING_EMULATOR>"
        -DTOTAL=${total}
        -DSTATUS=${status}
        "-DERROR=${ARGN}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/argument_count.cmake)
endfunction()

# The largest number of arguments comes from the interface of the platform layer.
file(STRINGS ../include/shmo/platform.h argument_limit REGEX "^#define PLATFORM_ARGUMENT_COUNT_MAX [0-9]+$")
string(REGEX REPLACE "^.* ([0-9]+)$" "\\1" argument_limit "${argument_limit}")
if(NOT argument_limit MATCHES "^[0-9]+$")
    message(FATAL_ERROR "include/shmo/platform.h does not give the largest number of arguments.")
endif()
math(EXPR argument_excess "${argument_limit} + 1")

shmo_add_argument_count_test(arguments_at_limit_pass shmo_argument_test ${argument_limit} 0)
shmo_add_argument_count_test(arguments_over_limit_stop shmo_argument_test ${argument_excess} 2 EMPTY)

# The same programs with the static libraries. Such a program needs no library of shmo when it runs.
function(shmo_add_static_test name test)
    add_executable(${name} ${ARGN})
    shmo_target_link(${name} STATIC)
    target_compile_options(${name} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
    add_test(NAME ${test} COMMAND ${name})
endfunction()

shmo_add_static_test(shmo_base_static_test base_layer_static_passes base_test.c)
shmo_add_static_test(shmo_string_static_test string_functions_static_pass string_test.c)
shmo_add_static_test(shmo_child_static_test child_functions_static_pass child_test.c)

# The thread-local objects of these programs need an alignment of 4 bytes only. The second static program has
# one object more. Thus one of the two has a thread-local block whose size is not a multiple of 8 bytes.
shmo_add_test(shmo_thread_storage_test thread_storage_passes thread_storage_test.c)
shmo_add_static_test(shmo_thread_storage_static_test thread_storage_static_passes thread_storage_test.c)
shmo_add_static_test(shmo_thread_storage_odd_static_test thread_storage_odd_static_passes thread_storage_test.c)
target_compile_definitions(shmo_thread_storage_odd_static_test PRIVATE TEST_THREAD_STORAGE_ODD)
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(shmo_c_runtime_static_test c_runtime_test.c)
    shmo_target_link(shmo_c_runtime_static_test STATIC C_RUNTIME)
    target_compile_options(shmo_c_runtime_static_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
    add_test(NAME c_runtime_static_program_passes COMMAND shmo_c_runtime_static_test "a b" "é")
endif()

# Static libraries whose symbols have a prefix. The program has a function of its own for each name with no prefix.
shmo_add_static_libraries(_names names_)
set(own "/* The build of shmo made this file. Refer to symbol_names_test.c. */\n")
set(calls "")
set(table "")
foreach(name IN LISTS SHMO_PUBLIC_FUNCTIONS)
    string(APPEND own "int ${name}(void);\nint ${name}(void) { return 1; }\n")
    string(APPEND calls "    count += ${name}();\n")
    string(APPEND table "SYMBOL_NAME(${name})\n")
endforeach()
string(APPEND own "int own_functions_call(void);\nint own_functions_call(void) {\n    int count = 0;\n\n${calls}")
string(APPEND own "    return count;\n}\n")
file(CONFIGURE OUTPUT symbol_names/symbol_names_own.c CONTENT "${own}" @ONLY)
file(CONFIGURE OUTPUT symbol_names/symbol_names_table.h CONTENT "${table}" @ONLY)
add_executable(shmo_symbol_names_test symbol_names_test.c "${CMAKE_CURRENT_BINARY_DIR}/symbol_names/symbol_names_own.c")
shmo_target_link(shmo_symbol_names_test STATIC VARIANT _names)
target_include_directories(shmo_symbol_names_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/symbol_names")
target_compile_options(shmo_symbol_names_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
add_test(NAME symbol_names_pass COMMAND shmo_symbol_names_test)
# The same program with shared libraries whose symbols have the prefix.
shmo_add_shared_libraries(_names names_)
add_executable(shmo_symbol_names_shared_test symbol_names_test.c
    "${CMAKE_CURRENT_BINARY_DIR}/symbol_names/symbol_names_own.c")
shmo_target_link(shmo_symbol_names_shared_test VARIANT _names)
target_include_directories(shmo_symbol_names_shared_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/symbol_names")
target_compile_options(shmo_symbol_names_shared_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
add_test(NAME symbol_names_shared_pass COMMAND shmo_symbol_names_shared_test)
if(CMAKE_NM)
    add_test(NAME symbol_names_have_prefix COMMAND ${CMAKE_COMMAND}
        "-DNM=${CMAKE_NM}"
        "-DFILES=$<TARGET_FILE:shmo_static_names>|$<TARGET_FILE:shmo_runtime_static_names>|$<TARGET_FILE:shmo_start_static_names>"
        -DPREFIX=names_
        -P ${CMAKE_CURRENT_SOURCE_DIR}/symbol_names_run.cmake)
endif()
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(shmo_c_runtime_names_test c_runtime_test.c)
    shmo_target_link(shmo_c_runtime_names_test STATIC C_RUNTIME VARIANT _names)
    target_compile_options(shmo_c_runtime_names_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
    add_test(NAME c_runtime_names_program_passes COMMAND shmo_c_runtime_names_test "a b" "é")
endif()

# A shared library that has a copy of shmo of its own, and the programs that use it. One program does not use the C
# runtime library. One uses it, and one loads the library while it runs.
add_library(shmo_image_library SHARED image_library.c)
shmo_target_link(shmo_image_library STATIC)
set_target_properties(shmo_image_library PROPERTIES DEFINE_SYMBOL IMAGE_LIBRARY_BUILD C_VISIBILITY_PRESET hidden)
target_compile_options(shmo_image_library PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")

add_executable(shmo_image_test image_test.c)
shmo_target_link(shmo_image_test STATIC LOADER)
target_link_libraries(shmo_image_test PRIVATE shmo_image_library)
target_compile_options(shmo_image_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
add_test(NAME image_library_passes COMMAND shmo_image_test)

if(NOT CMAKE_CROSSCOMPILING)
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    foreach(form link load)
        add_executable(shmo_image_c_runtime_${form}_test image_test.c)
        shmo_target_link(shmo_image_c_runtime_${form}_test STATIC C_RUNTIME)
        target_link_libraries(shmo_image_c_runtime_${form}_test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
        target_compile_definitions(shmo_image_c_runtime_${form}_test PRIVATE TEST_C_RUNTIME)
        target_compile_options(shmo_image_c_runtime_${form}_test PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SHMO_WARNING_OPTIONS}>")
        if(WIN32)
            target_link_libraries(shmo_image_c_runtime_${form}_test PRIVATE kernel32)
        endif()
    endforeach()
    target_link_libraries(shmo_image_c_runtime_link_test PRIVATE shmo_image_library)
    target_compile_definitions(shmo_image_c_runtime_load_test PRIVATE TEST_LOAD)
    add_dependencies(shmo_image_c_runtime_load_test shmo_image_library)
    add_test(NAME image_library_c_runtime_passes COMMAND shmo_image_c_runtime_link_test)
    add_test(NAME image_library_load_passes COMMAND shmo_image_c_runtime_load_test $<TARGET_FILE:shmo_image_library>)
endif()

# A static library names no C runtime library: the program selects it.
if(WIN32)
    set(static_libraries shmo_start shmo_start_static shmo_static shmo_runtime_static
        shmo_start_names shmo_start_static_names shmo_static_names shmo_runtime_static_names)
    list(TRANSFORM static_libraries REPLACE "(.+)" "$<TARGET_FILE:\\1>")
    string(JOIN "|" static_libraries ${static_libraries})
    add_test(NAME static_libraries_name_no_library COMMAND ${CMAKE_COMMAND}
        "-DFILES=${static_libraries}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/default_libraries.cmake)
endif()

# On 32-bit x86, the C compiler of Microsoft calls more helper functions than Clang does. A program that it compiles
# must link the libraries that Clang makes. The test needs the two compilers: the prompt of Visual Studio has them.
if(WIN32 AND NOT MINGW AND CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    find_program(SHMO_MICROSOFT_COMPILER cl DOC "The C compiler of Microsoft for 32-bit x86, for a test.")
    # The linker of Microsoft finds the libraries of the system with this variable. A test can run without the prompt.
    set(SHMO_MICROSOFT_LIBRARIES "$ENV{LIB}" CACHE STRING "The variable LIB of the prompt of Visual Studio, for a test.")
    # Adds the test for the set of libraries that starts with this start library.
    function(shmo_add_mixed_test test start)
        list(TRANSFORM ARGN REPLACE "(.+)" "$<TARGET_LINKER_FILE:\\1>" OUTPUT_VARIABLE libraries)
        string(JOIN "|" libraries $<TARGET_LINKER_FILE:${start}> ${libraries})
        get_property(prefix TARGET ${start} PROPERTY SHMO_SYMBOL_PREFIX)
        string(REPLACE ";" "|" system "${SHMO_MICROSOFT_LIBRARIES}")
        add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
            "-DCL=${SHMO_MICROSOFT_COMPILER}"
            "-DSYSTEM=${system}"
            -DNAME=${test}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/base_test.c
            "-DINCLUDES=$<JOIN:$<TARGET_PROPERTY:${start},INTERFACE_INCLUDE_DIRECTORIES>,|>"
            "-DDEFINITIONS=$<JOIN:$<TARGET_PROPERTY:${start},INTERFACE_COMPILE_DEFINITIONS>,|>"
            "-DLIBRARIES=${libraries}"
            "-DPREFIX=${prefix}"
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/${test}
            -DIMAGES=$<TARGET_FILE_DIR:shmo>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/mixed_compilers.cmake)
    endfunction()
    if(SHMO_MICROSOFT_COMPILER AND SHMO_MICROSOFT_LIBRARIES)
        shmo_add_mixed_test(mixed_compilers_pass shmo_start shmo shmo_runtime)
        shmo_add_mixed_test(mixed_compilers_static_pass shmo_start_static shmo_static shmo_runtime_static)
        shmo_add_mixed_test(mixed_compilers_names_pass shmo_start_static_names shmo_static_names
            shmo_runtime_static_names)
    endif()
endif()
