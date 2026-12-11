# Starts a program with a number of arguments, and examines its exit status.
#
# Give these values with the option -D before the option -P:
#   PROGRAM  The file of the program.
#   TOTAL    The number of arguments of the process. The name of the program is one of them.
#   STATUS   The exit status that the program must give.
#
# EMULATOR is optional. It is the command that starts a program for a different system.
# The file of the program and the arguments come after it.
#
# ERROR is optional. EMPTY means that the standard error stream of the program must be empty.
# TEXT means that the program must write to the standard error stream.
#
# The first two arguments are "--count" and the number of arguments.
# The test program for the arguments examines them.

foreach(name PROGRAM TOTAL STATUS)
    if(NOT DEFINED ${name})
        message(FATAL_ERROR "Give ${name} with the option -D.")
    endif()
endforeach()

if(TOTAL LESS 3)
    message(FATAL_ERROR "TOTAL must not be smaller than 3.")
endif()

math(EXPR fill "${TOTAL} - 3")
string(REPEAT ";x" ${fill} filler)

execute_process(COMMAND ${EMULATOR} "${PROGRAM}" --count ${TOTAL} ${filler}
    RESULT_VARIABLE status
    ERROR_VARIABLE error_text)

if(NOT status STREQUAL STATUS)
    message(FATAL_ERROR "The exit status is ${status}. The expected exit status is ${STATUS}.")
endif()

if(ERROR STREQUAL "EMPTY" AND NOT error_text STREQUAL "")
    message(FATAL_ERROR "The standard error stream must be empty. It contains:\n${error_text}")
elseif(ERROR STREQUAL "TEXT" AND error_text STREQUAL "")
    message(FATAL_ERROR "The standard error stream is empty. The program must write a message.")
endif()
