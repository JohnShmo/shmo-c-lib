# Compiles a test program with the C compiler of Microsoft, and links it with the libraries of shmo that a
# different compiler made. Then runs the program.
#
# Each list has the character | between its parts.
#
# CL            The C compiler of Microsoft
# SYSTEM        The directories of the libraries of the system: a list
# SOURCE        The source file of the test program
# INCLUDES      The directories of the headers: a list
# DEFINITIONS   The macros of the libraries: a list
# LIBRARIES     The libraries of shmo: a list
# PREFIX        The prefix of the symbols of the libraries
# NAME          The name of the program
# WORK          The directory for the files of the test
# IMAGES        The directory of the shared libraries, for the program
#
# On 32-bit x86, the compiler calls helper functions for 64-bit integers. With no optimization, it calls a different
# set of them. Thus the script makes the program two times.

file(MAKE_DIRECTORY "${WORK}")
foreach(list IN ITEMS SYSTEM INCLUDES DEFINITIONS LIBRARIES)
    string(REPLACE "|" ";" ${list} "${${list}}")
endforeach()
list(TRANSFORM INCLUDES PREPEND /I)
list(TRANSFORM DEFINITIONS PREPEND /D)
set(ENV{LIB} "${SYSTEM}")
set(start "${PREFIX}platform_process_start")
foreach(level Od O2)
    set(program "${IMAGES}/${NAME}_${level}.exe")
    execute_process(
        COMMAND "${CL}" /nologo /W4 /WX /GS- /${level} ${DEFINITIONS} ${INCLUDES} "${SOURCE}"
            "/Fo${WORK}/${level}.obj" "/Fe${program}"
            /link /NODEFAULTLIB /SUBSYSTEM:CONSOLE /ENTRY:${start} /INCLUDE:_${start}
            ${LIBRARIES} kernel32.lib
        RESULT_VARIABLE status
        OUTPUT_VARIABLE output
        ERROR_VARIABLE output)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "The program for /${level} does not build:\n${output}")
    endif()
    execute_process(COMMAND "${program}" RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "The program for /${level} gives the exit status ${status}:\n${output}")
    endif()
endforeach()
