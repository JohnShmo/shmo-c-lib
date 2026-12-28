# Makes sure that static libraries name no default library. The C compiler of Microsoft writes such a name into each
# object, for example LIBCMT. The linker then takes that library also, and a program that uses a different form of the
# C runtime library gets the warning LNK4098.
#
# FILES   The libraries, with the character | between each two of them.
#
# The names are readable text in a library, and no tool is necessary to find them.

string(REPLACE "|" ";" files "${FILES}")
foreach(file IN LISTS files)
    file(STRINGS "${file}" names REGEX "[/-][Dd][Ee][Ff][Aa][Uu][Ll][Tt][Ll][Ii][Bb]:")
    if(names)
        list(GET names 0 name)
        message(FATAL_ERROR "${file} names a default library:\n${name}")
    endif()
endforeach()
