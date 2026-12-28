# Compares the symbols of static libraries with the prefix that they must have.
#
# Give these values with the option -D before the option -P:
#   NM      The program that lists the symbols of a library.
#   FILES   The libraries, with the character | between each two of them.
#   PREFIX  The prefix.
#
# A symbol with no prefix is correct in these conditions only:
#   - The C compiler calls the function by its name, or a linker needs the object.
#   - The C compiler made the symbol for a constant or for a reference to a different object.
# On 32-bit x86 Windows, each C name has one more underscore at its start.

set(kept
    "_?mem(cpy|move|set|cmp)|_*chkstk(_ms)?|_*(all|aull)(div|rem|mul|shl|shr|dvrm)(@[0-9]+)?"
    "|_*(u?div|u?mod|u?divmod|mul|fix|float|ashl|ashr|lshr|fixuns|floatun|floatuns)[sdt][ifg].*|__aeabi_.*"
    "|_*(dtoui3|dtoul3|dtol3|ftoul3|ftol3|ultod3|ltod3|ultof3|ltof3|ftoui3)(_legacy)?(@[0-9]+)?"
    "|_*fltused|_*tls_(array|end|index|start|used)|@feat[.]00|__main|[.]refptr[.].*"
    "|[?][?]_C@.*|_*(real|xmm|ymm)@.*")
string(CONCAT kept ${kept})
string(REPLACE "|" ";" files "${FILES}")
set(count 0)
set(wrong "")
foreach(file IN LISTS files)
    execute_process(COMMAND "${NM}" -g "${file}" RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "'${NM}' cannot read ${file}:\n${error}")
    endif()
    string(REGEX MATCHALL "[0-9a-fA-F]+ [A-TV-Z] [^\r\n]+" lines "${output}")
    foreach(line IN LISTS lines)
        string(REGEX REPLACE "^[0-9a-fA-F]+ [A-Z] " "" name "${line}")
        if(name MATCHES "^_?${PREFIX}")
            math(EXPR count "${count} + 1")
        elseif(NOT name MATCHES "^(${kept})$")
            string(APPEND wrong " ${name}")
        endif()
    endforeach()
endforeach()
if(NOT wrong STREQUAL "")
    message(FATAL_ERROR "These symbols do not start with '${PREFIX}':${wrong}")
endif()
if(count LESS 100)
    message(FATAL_ERROR "Only ${count} symbols start with '${PREFIX}'.")
endif()
