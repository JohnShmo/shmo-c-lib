# Starts the test program of the platform layer in a new working directory, and examines the result.
#
# Give these values with the option -D before the option -P:
#   PROGRAM  The file of the program shmo_platform_test.
#   MODE     The tests to do: functions, streams, input, pipe, pipe-full, names, environment, or wait.
#   WORK     The directory that holds the working directory of each mode.
#
# EMULATOR is optional. It is the command that starts a program for a different system.
# The file of the program and the arguments come after it.
#
# Each mode removes its working directory and makes it again. Thus each run starts with the same
# files. The program gets only relative paths, because a program in WSL has a different path
# for the same directory.

foreach(name PROGRAM MODE WORK)
    if(NOT DEFINED ${name})
        message(FATAL_ERROR "Give ${name} with the option -D.")
    endif()
endforeach()

set(directory "${WORK}/${MODE}")
set(output_file "${WORK}/${MODE}-output.bin")
set(error_file "${WORK}/${MODE}-error.bin")
file(REMOVE_RECURSE "${directory}")
file(MAKE_DIRECTORY "${directory}")

# The names of the files have characters of 2, 3, and 4 bytes in UTF-8.
set(characters "é中😀")

if(MODE STREQUAL "functions")
    set(arguments "")
    file(MAKE_DIRECTORY "${directory}/fixture/inner")
    file(WRITE "${directory}/fixture/alpha.txt" "alpha")
    file(WRITE "${directory}/fixture/MixedCase.TXT" "")
    file(WRITE "${directory}/fixture/été.txt" "accent")
    file(WRITE "${directory}/fixture/中.txt" "middle")
    file(WRITE "${directory}/fixture/😀.txt" "face")
    file(WRITE "${directory}/fixture/inner/deep.txt" "deep")
    # A junction needs no right of an administrator, but a symbolic link does. A file system with no links gives no link.
    if(CMAKE_HOST_WIN32 AND NOT EMULATOR)
        file(TO_NATIVE_PATH "${directory}" native)
        execute_process(COMMAND cmd /c mklink /J "${native}\\link" "${native}\\fixture" OUTPUT_QUIET ERROR_QUIET)
        execute_process(COMMAND cmd /c mklink /J "${native}\\lost" "${native}\\nothing" OUTPUT_QUIET ERROR_QUIET)
        execute_process(COMMAND cmd /c mklink "${native}\\symbol.txt" "${native}\\fixture\\alpha.txt"
            OUTPUT_QUIET ERROR_QUIET)
    elseif(NOT CMAKE_HOST_WIN32)
        file(CREATE_LINK fixture "${directory}/link" RESULT ignored SYMBOLIC)
        file(CREATE_LINK nothing "${directory}/lost" RESULT ignored SYMBOLIC)
        file(CREATE_LINK fixture/alpha.txt "${directory}/symbol.txt" RESULT ignored SYMBOLIC)
    endif()
elseif(MODE STREQUAL "streams")
    set(arguments --streams)
elseif(MODE STREQUAL "input")
    set(arguments --input)
    # The text has no line end, because CMake writes a line end as CR LF on Windows.
    file(WRITE "${directory}/input.txt" "input text ${characters}")
    set(input_option INPUT_FILE "${directory}/input.txt")
    # The script for WSL gives its standard input stream to the program only with this option.
    if(EMULATOR MATCHES "wsl_run\\.py")
        list(APPEND EMULATOR --input)
    endif()
elseif(MODE MATCHES "^pipe")
    set(arguments --${MODE})
    # The text is larger than the bytes that one read of a pipe gives.
    string(REPEAT "0123456789abcde${characters}" 9000 text)
    file(WRITE "${directory}/input.txt" "${text}")
    set(input_command COMMAND "${CMAKE_COMMAND}" -E cat "${directory}/input.txt")
    if(EMULATOR MATCHES "wsl_run\\.py")
        list(APPEND EMULATOR --input)
    endif()
elseif(MODE STREQUAL "names")
    set(arguments --names)
    # The text has no line end, because CMake writes a line end as CR LF on Windows.
    file(WRITE "${directory}/${characters}-in.txt" "from cmake")
elseif(MODE STREQUAL "environment")
    set(arguments --environment)
    set(ENV{SHMO_PLATFORM_VALUE} "${characters} value=1")
    # WSL gives a Windows variable to a Linux program only if WSLENV names the variable.
    if(DEFINED ENV{WSLENV} AND NOT "$ENV{WSLENV}" STREQUAL "")
        set(ENV{WSLENV} "$ENV{WSLENV}:SHMO_PLATFORM_VALUE")
    else()
        set(ENV{WSLENV} "SHMO_PLATFORM_VALUE")
    endif()
elseif(MODE STREQUAL "wait")
    set(arguments --wait)
else()
    message(FATAL_ERROR "MODE must be functions, streams, input, pipe, pipe-full, names, environment, or wait.")
endif()

string(TIMESTAMP start "%s" UTC)

execute_process(${input_command}
    COMMAND ${EMULATOR} "${PROGRAM}" ${arguments}
    WORKING_DIRECTORY "${directory}"
    ${input_option}
    OUTPUT_FILE "${output_file}"
    ERROR_FILE "${error_file}"
    RESULT_VARIABLE status)
string(TIMESTAMP end "%s" UTC)

if(NOT status STREQUAL "0")
    file(READ "${error_file}" error_text)
    message(FATAL_ERROR "The exit status is ${status}. The expected exit status is 0.\n${error_text}")
endif()

# Compares the bytes of a file with the expected bytes as hexadecimal digits.
function(platform_bytes_compare file expected)
    file(READ "${file}" actual HEX)
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "The bytes of ${file} are not the expected bytes.\n"
            "Expected: ${expected}\nFound:    ${actual}")
    endif()
endfunction()

if(MODE STREQUAL "streams")
    # "output line\n", the characters and "\n", and 4096 copies of "0123456789abcdef".
    string(REPEAT "30313233343536373839616263646566" 4096 pattern)
    platform_bytes_compare("${output_file}" "6f7574707574206c696e650ac3a9e4b8adf09f98800a${pattern}")
    # "error line\n", the Greek letter lambda and "\n", and "end\n".
    platform_bytes_compare("${error_file}" "6572726f72206c696e650acebb0a656e640a")
elseif(MODE STREQUAL "input")
    # "20:", then "input text " and the characters.
    platform_bytes_compare("${output_file}" "32303a696e707574207465787420c3a9e4b8adf09f9880")
elseif(MODE STREQUAL "pipe")
    file(READ "${directory}/input.txt" expected HEX)
    platform_bytes_compare("${output_file}" "${expected}")
elseif(MODE STREQUAL "pipe-full")
    # "full"
    platform_bytes_compare("${output_file}" "66756c6c")
elseif(MODE STREQUAL "names")
    set(written "${directory}/${characters}-out.txt")
    if(NOT EXISTS "${written}")
        message(FATAL_ERROR "The program did not make the file ${written}.")
    endif()
    # "from program\n"
    platform_bytes_compare("${written}" "66726f6d2070726f6772616d0a")
elseif(MODE STREQUAL "wait")
    # The program waits longer than one second, thus the number of the second is not the same.
    if(end EQUAL start)
        message(FATAL_ERROR "The program did not wait.")
    endif()
endif()
