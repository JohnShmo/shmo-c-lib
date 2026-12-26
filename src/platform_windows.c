/**
 * @file
 * The platform layer for Windows.
 *
 * Windows gives the arguments of the process as one text. The C runtime library usually
 * divides that text. This file does that work with the functions of command_line.h.
 */

#include "shmo/command_line.h"
#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/platform.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* ---------------------------------------------------------------------------------------------
 * Arguments
 * ------------------------------------------------------------------------------------------ */

/* The largest number of 16-bit units in a command line. Windows keeps the size of the
 * command line in bytes as a 16-bit number. */
#define WINDOWS_COMMAND_LINE_UNITS_MAX 32767

/* The largest number of bytes that the arguments can have in UTF-8. One 16-bit unit gives
 * a maximum of 3 bytes. A zero byte follows each argument. */
#define WINDOWS_ARGUMENT_TEXT_SIZE ((WINDOWS_COMMAND_LINE_UNITS_MAX * 3) + PLATFORM_ARGUMENT_COUNT_MAX)

/* The number of `string` objects that have sufficient bytes for the text of the arguments. */
#define WINDOWS_ARGUMENT_TEXT_STRINGS ((WINDOWS_ARGUMENT_TEXT_SIZE + sizeof(string) - 1) / sizeof(string))

STATIC_ASSERT(sizeof(WCHAR) == sizeof(u16), command_line_unit_size);

/* The memory for the list of arguments and for the bytes of the arguments. */
static string windows_argument_storage[PLATFORM_ARGUMENT_COUNT_MAX + WINDOWS_ARGUMENT_TEXT_STRINGS];

/*
 * Divides the command line of the process. A process that has too many arguments gets a list with
 * `NULL` data and the error code `ERROR_CODE_ARGUMENTS_TOO_MANY`.
 */
static string_list windows_collect_arguments(void) {
    const u16* text = (const u16*)GetCommandLineW();
    usize size = 0;

    while (text[size] != 0) {
        size += 1;
    }
    if (command_line_split_count(text, size) > PLATFORM_ARGUMENT_COUNT_MAX) {
        error_code_set(ERROR_CODE_ARGUMENTS_TOO_MANY);
        return string_list_make(NULL, 0);
    }
    return command_line_split(SPAN_FROM_ARRAY(windows_argument_storage), text, size);
}

/* ---------------------------------------------------------------------------------------------
 * Process
 * ------------------------------------------------------------------------------------------ */

void platform_process_run(platform_main_function function, const void* stack) {
    UNUSED(stack);
    ASSERT_ALWAYS(function != NULL);
    platform_process_exit(function(windows_collect_arguments()));
}

void platform_process_exit(i32 exit_code) { ExitProcess((UINT)exit_code); }

bool32 platform_process_has_debugger(void) { return IsDebuggerPresent() != 0; }

/* ---------------------------------------------------------------------------------------------
 * Text and errors
 * ------------------------------------------------------------------------------------------ */

/* The number of 16-bit units for a path. A path in UTF-8 has at least as many bytes as units.
 * The two units after the path hold the pattern that `FindFirstFileW` needs. */
#define WINDOWS_PATH_UNITS (PLATFORM_PATH_SIZE_MAX + 3)

/* The largest number of 16-bit units in the value of an environment variable, with the terminator. */
#define WINDOWS_VARIABLE_UNITS 32768

/* The number of bytes of console text that one conversion to UTF-16 gets. */
#define WINDOWS_CONSOLE_CHUNK_SIZE 4096

/* The largest number of bytes for one call of `ReadFile` or `WriteFile`. */
#define WINDOWS_TRANSFER_SIZE_MAX 0x40000000u

/* Gives the error code that agrees with an error of the system. */
static error_code windows_get_error_code(DWORD error) {
    error_code code;

    switch (error) {
        /* Windows gives the directory error for a path below a file. */
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_DIRECTORY:
        case ERROR_BAD_NETPATH:
        case ERROR_BAD_NET_NAME:
            code = ERROR_CODE_FILE_NOT_FOUND;
            break;
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_WRITE_PROTECT:
            code = ERROR_CODE_FILE_ACCESS_DENIED;
            break;
        case ERROR_INVALID_NAME:
        case ERROR_BAD_PATHNAME:
        case ERROR_NO_UNICODE_TRANSLATION:
            code = ERROR_CODE_PATH_INVALID;
            break;
        case ERROR_FILENAME_EXCED_RANGE:
            code = ERROR_CODE_PATH_TOO_LONG;
            break;
        case ERROR_FILE_EXISTS:
        case ERROR_ALREADY_EXISTS:
            code = ERROR_CODE_PATH_EXISTS;
            break;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:
            code = ERROR_CODE_STORAGE_FULL;
            break;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
        case ERROR_COMMITMENT_LIMIT:
            code = ERROR_CODE_MEMORY_UNAVAILABLE;
            break;
        case ERROR_ENVVAR_NOT_FOUND:
            code = ERROR_CODE_VARIABLE_NOT_FOUND;
            break;
        case ERROR_INVALID_HANDLE:
            code = ERROR_CODE_ARGUMENT_INVALID;
            break;
        default:
            code = ERROR_CODE_SYSTEM_FAILED;
            break;
    }
    return code;
}

/* Sets the error code that agrees with an error of the system. */
static void windows_set_error(DWORD error) { error_code_set(windows_get_error_code(error)); }

/* Examines the text of a path. Sets the error code and gives FALSE if the path is not correct. */
static bool32 windows_path_check(string path) {
    if ((path.data == NULL) && (path.size > 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (path.size == 0) {
        error_code_set(ERROR_CODE_PATH_INVALID);
        return FALSE;
    }
    if (path.size > PLATFORM_PATH_SIZE_MAX) {
        error_code_set(ERROR_CODE_PATH_TOO_LONG);
        return FALSE;
    }
    for (usize index = 0; index < path.size; index += 1) {
        if (path.data[index] == '\0') {
            error_code_set(ERROR_CODE_PATH_INVALID);
            return FALSE;
        }
    }
    return TRUE;
}

/* Changes a path into UTF-16 with a terminator. `units` has `WINDOWS_PATH_UNITS` units.
 * Gives the number of units without the terminator, or 0 on failure. */
static usize windows_path_convert(WCHAR* units, string path) {
    int count;

    if (!windows_path_check(path)) {
        return 0;
    }
    count =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data, (int)path.size, units, WINDOWS_PATH_UNITS - 1);
    if (count <= 0) {
        error_code_set(ERROR_CODE_PATH_INVALID);
        return 0;
    }
    units[count] = 0;
    return (usize)count;
}

/* Gives the number of bytes of UTF-16 text in UTF-8. If UTF-8 cannot hold a unit of the text,
 * the result is `PLATFORM_SIZE_INVALID` with the code `ERROR_CODE_PATH_INVALID`. */
static usize windows_text_size(const WCHAR* units, usize count) {
    int size;

    if (count == 0) {
        return 0;
    }
    size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, units, (int)count, NULL, 0, NULL, NULL);
    if (size <= 0) {
        error_code_set(ERROR_CODE_PATH_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    return (usize)size;
}

/* Writes UTF-16 text into a destination as UTF-8. Gives the result, or `NULL` data on failure. */
static string windows_write_text(span destination, const WCHAR* units, usize count) {
    usize size;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    size = windows_text_size(units, count);
    if (size == PLATFORM_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    if (size > destination.size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return string_make(NULL, 0);
    }
    if (size > 0) {
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, units, (int)count, (char*)destination.data, (int)size, NULL,
                            NULL);
    }
    return string_make((const char*)destination.data, size);
}

/* Writes UTF-16 text into memory from an arena as UTF-8. `size` is the result of `windows_text_size`. Gives the result,
 * or `NULL` data on failure. */
static string windows_write_text_in_arena(arena* memory, const WCHAR* units, usize count, usize size) {
    char* output;

    if (size == PLATFORM_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    output = (char*)arena_allocate_uninitialized(memory, size, 1);
    if (output == NULL) {
        return string_make(NULL, 0);
    }
    if (size > 0) {
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, units, (int)count, output, (int)size, NULL, NULL);
    }
    return string_make(output, size);
}

/* Gives the attributes of a path that `windows_path_convert` made, or `INVALID_FILE_ATTRIBUTES`. */
static DWORD windows_get_attributes(const WCHAR* units) { return GetFileAttributesW(units); }

/*
 * Tells if a path names nothing because it has a separator after the name of a file. Each other system gives the result
 * of a path below a file. Windows gives the error of a name that is not correct. But it ignores the separator if a part
 * of the path is a junction. The parameter `units` has the `count` units of a path that `windows_path_convert` made.
 */
static bool32 windows_path_is_after_file(WCHAR* units, usize count) {
    usize end = count;
    DWORD attributes;
    WCHAR separator;

    while ((end > 0) && ((units[end - 1] == L'/') || (units[end - 1] == L'\\'))) {
        end -= 1;
    }
    if ((end == 0) || (end == count)) {
        return FALSE;
    }
    separator = units[end];
    units[end] = 0;
    attributes = windows_get_attributes(units);
    units[end] = separator;
    return (attributes != INVALID_FILE_ATTRIBUTES) && ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

/* Tells if a path that `windows_path_convert` made names a directory. */
static bool32 windows_path_is_directory(const WCHAR* units) {
    DWORD attributes = windows_get_attributes(units);

    return (attributes != INVALID_FILE_ATTRIBUTES) && ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

/* ---------------------------------------------------------------------------------------------
 * Files
 * ------------------------------------------------------------------------------------------ */

static io_file windows_make_file(HANDLE handle) {
    io_file file;

    file.handle = handle;
    return file;
}

io_file io_open(string path, io_file_mode mode) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count = windows_path_convert(units, path);
    DWORD access;
    DWORD share;
    DWORD creation;
    HANDLE handle;

    if (count == 0) {
        return windows_make_file(NULL);
    }
    if (mode == IO_FILE_MODE_READ) {
        access = GENERIC_READ;
        share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
        creation = OPEN_EXISTING;
    } else if (mode == IO_FILE_MODE_WRITE) {
        access = GENERIC_WRITE;
        share = FILE_SHARE_READ | FILE_SHARE_DELETE;
        creation = CREATE_ALWAYS;
    } else {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return windows_make_file(NULL);
    }

    if (windows_path_is_after_file(units, count)) {
        error_code_set(ERROR_CODE_FILE_NOT_FOUND);
        return windows_make_file(NULL);
    }
    handle = CreateFileW(units, access, share, NULL, creation, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();

        /* Windows gives the same error for a directory and for a file that it does not permit. */
        if ((error == ERROR_ACCESS_DENIED) && windows_path_is_directory(units)) {
            error_code_set(ERROR_CODE_FILE_IS_DIRECTORY);
        } else {
            windows_set_error(error);
        }
        return windows_make_file(NULL);
    }
    return windows_make_file(handle);
}

bool32 io_close(io_file file) {
    if (file.handle == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (!CloseHandle((HANDLE)file.handle)) {
        windows_set_error(GetLastError());
        return FALSE;
    }
    return TRUE;
}

usize io_read_size(io_file file) {
    LARGE_INTEGER size;
    LARGE_INTEGER position;
    LARGE_INTEGER zero;
    u64 remaining;

    if (file.handle == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    if (GetFileType((HANDLE)file.handle) != FILE_TYPE_DISK) {
        error_code_set(ERROR_CODE_FILE_SIZE_UNKNOWN);
        return PLATFORM_SIZE_INVALID;
    }
    zero.QuadPart = 0;
    if (!GetFileSizeEx((HANDLE)file.handle, &size) ||
        !SetFilePointerEx((HANDLE)file.handle, zero, &position, FILE_CURRENT)) {
        windows_set_error(GetLastError());
        return PLATFORM_SIZE_INVALID;
    }
    remaining = (size.QuadPart > position.QuadPart) ? (u64)(size.QuadPart - position.QuadPart) : 0;
#if PLATFORM_POINTER_BITS == 32
    if (remaining >= PLATFORM_SIZE_INVALID) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return PLATFORM_SIZE_INVALID;
    }
#endif
    return (usize)remaining;
}

/* The bytes of console input that a read converted to UTF-8 and did not give yet. A console
 * gives a full line of text. A small destination then gets the line in parts. The extra unit
 * holds the second unit of a surrogate pair. */
static char windows_console_bytes[(WINDOWS_CONSOLE_CHUNK_SIZE + 1) * 3];

/* The position of the first byte that a read did not give, and the end of the bytes. */
static usize windows_console_start = 0;
static usize windows_console_end = 0;

/* Tells if the next unit of the console is the first unit of a line. */
static bool32 windows_console_line_start = TRUE;

/* Reads text from a console in UTF-16, and gives it as UTF-8. A unit that is not a correct
 * character shows as U+FFFD. The character Ctrl+Z at the start of a line ends the input. */
static string windows_console_read(span destination, HANDLE console) {
    WCHAR units[WINDOWS_CONSOLE_CHUNK_SIZE + 1];
    usize size;

    if (windows_console_start == windows_console_end) {
        DWORD count = 0;
        int bytes;

        if (!ReadConsoleW(console, units, WINDOWS_CONSOLE_CHUNK_SIZE, &count, NULL)) {
            windows_set_error(GetLastError());
            return string_make(NULL, 0);
        }

        /* A surrogate pair stays together. */
        if ((count > 0) && (units[count - 1] >= 0xD800) && (units[count - 1] <= 0xDBFF)) {
            DWORD extra = 0;

            if (!ReadConsoleW(console, units + count, 1, &extra, NULL)) {
                windows_set_error(GetLastError());
                return string_make(NULL, 0);
            }
            count += extra;
        }
        if ((count == 0) || (windows_console_line_start && (units[0] == 0x1A))) {
            return string_make((const char*)destination.data, 0);
        }
        windows_console_line_start = (units[count - 1] == '\n');
        bytes = WideCharToMultiByte(CP_UTF8, 0, units, (int)count, windows_console_bytes,
                                    (int)sizeof(windows_console_bytes), NULL, NULL);
        if (bytes <= 0) {
            error_code_set(ERROR_CODE_SYSTEM_FAILED);
            return string_make(NULL, 0);
        }
        windows_console_start = 0;
        windows_console_end = (usize)bytes;
    }
    size = MIN(destination.size, windows_console_end - windows_console_start);
    memory_copy(destination.data, windows_console_bytes + windows_console_start, size);
    windows_console_start += size;
    return string_make((const char*)destination.data, size);
}

string io_read(span destination, io_file file) {
    DWORD request = (DWORD)MIN(destination.size, WINDOWS_TRANSFER_SIZE_MAX);
    DWORD count = 0;
    DWORD mode;

    if ((file.handle == NULL) || (destination.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (request == 0) {
        return string_make((const char*)destination.data, 0);
    }
    if (GetConsoleMode((HANDLE)file.handle, &mode)) {
        return windows_console_read(destination, (HANDLE)file.handle);
    }
    if (!ReadFile((HANDLE)file.handle, destination.data, request, &count, NULL)) {
        DWORD error = GetLastError();

        /* A pipe whose writer closed it has no more bytes. */
        if (error == ERROR_BROKEN_PIPE) {
            return string_make((const char*)destination.data, 0);
        }
        error_code_set(((error == ERROR_ACCESS_DENIED) || (error == ERROR_INVALID_HANDLE)) ? ERROR_CODE_ARGUMENT_INVALID
                                                                                           : ERROR_CODE_SYSTEM_FAILED);
        return string_make(NULL, 0);
    }
    return string_make((const char*)destination.data, count);
}

/* Writes text to a console in UTF-16. A byte that is not correct UTF-8 shows as U+FFFD. */
static bool32 windows_console_write(HANDLE console, string bytes) {
    WCHAR units[WINDOWS_CONSOLE_CHUNK_SIZE];
    usize start = 0;

    while (start < bytes.size) {
        usize end = start + MIN(bytes.size - start, WINDOWS_CONSOLE_CHUNK_SIZE);
        int count;
        int written = 0;

        /* A chunk ends before a character, not in it. If the text is not correct UTF-8, the last
         * three bytes can have no start of a character. The chunk then keeps all bytes. */
        if (end < bytes.size) {
            usize cut = end;

            while ((cut > start) && ((end - cut) < 3) && (((u8)bytes.data[cut] & 0xC0) == 0x80)) {
                cut -= 1;
            }
            if ((cut > start) && (((u8)bytes.data[cut] & 0xC0) != 0x80)) {
                end = cut;
            }
        }
        count =
            MultiByteToWideChar(CP_UTF8, 0, bytes.data + start, (int)(end - start), units, WINDOWS_CONSOLE_CHUNK_SIZE);
        if (count <= 0) {
            error_code_set(ERROR_CODE_SYSTEM_FAILED);
            return FALSE;
        }
        while (written < count) {
            DWORD done = 0;

            if (!WriteConsoleW(console, units + written, (DWORD)(count - written), &done, NULL) || (done == 0)) {
                windows_set_error(GetLastError());
                return FALSE;
            }
            written += (int)done;
        }
        start = end;
    }
    return TRUE;
}

bool32 io_write(io_file file, string bytes) {
    DWORD mode;
    usize total = 0;

    if ((file.handle == NULL) || ((bytes.data == NULL) && (bytes.size > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (bytes.size == 0) {
        return TRUE;
    }
    if (GetConsoleMode((HANDLE)file.handle, &mode)) {
        return windows_console_write((HANDLE)file.handle, bytes);
    }
    while (total < bytes.size) {
        DWORD request = (DWORD)MIN(bytes.size - total, WINDOWS_TRANSFER_SIZE_MAX);
        DWORD count = 0;

        if (!WriteFile((HANDLE)file.handle, bytes.data + total, request, &count, NULL)) {
            DWORD error = GetLastError();

            if ((error == ERROR_ACCESS_DENIED) || (error == ERROR_INVALID_HANDLE)) {
                error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            } else if ((error == ERROR_DISK_FULL) || (error == ERROR_HANDLE_DISK_FULL)) {
                error_code_set(ERROR_CODE_STORAGE_FULL);
            } else {
                error_code_set(ERROR_CODE_SYSTEM_FAILED);
            }
            return FALSE;
        }
        if (count == 0) {
            error_code_set(ERROR_CODE_SYSTEM_FAILED);
            return FALSE;
        }
        total += count;
    }
    return TRUE;
}

bool32 io_remove(string path) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count = windows_path_convert(units, path);

    if (count == 0) {
        return FALSE;
    }
    if (windows_path_is_after_file(units, count)) {
        error_code_set(ERROR_CODE_FILE_NOT_FOUND);
        return FALSE;
    }
    if (!DeleteFileW(units)) {
        DWORD error = GetLastError();

        if ((error == ERROR_ACCESS_DENIED) && windows_path_is_directory(units)) {
            error_code_set(ERROR_CODE_FILE_IS_DIRECTORY);
        } else {
            windows_set_error(error);
        }
        return FALSE;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Standard streams
 * ------------------------------------------------------------------------------------------ */

io_file io_get_stream(io_stream stream) {
    HANDLE handle;

    if (stream == IO_STREAM_INPUT) {
        handle = GetStdHandle(STD_INPUT_HANDLE);
    } else if (stream == IO_STREAM_OUTPUT) {
        handle = GetStdHandle(STD_OUTPUT_HANDLE);
    } else if (stream == IO_STREAM_ERROR) {
        handle = GetStdHandle(STD_ERROR_HANDLE);
    } else {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return windows_make_file(NULL);
    }
    if ((handle == NULL) || (handle == INVALID_HANDLE_VALUE)) {
        error_code_set(ERROR_CODE_STREAM_UNAVAILABLE);
        return windows_make_file(NULL);
    }
    return windows_make_file(handle);
}

/* ---------------------------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------------------------ */

/* Gets a block of addresses with the kind of allocation and the access rights of its pages. */
static span windows_get_memory(usize size, DWORD allocation, DWORD protection) {
    void* data;

    if (size == 0) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return memory_make_span(NULL, 0);
    }
    data = VirtualAlloc(NULL, size, allocation, protection);
    if (data == NULL) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return memory_make_span(NULL, 0);
    }
    return memory_make_span(data, size);
}

span platform_allocate_memory(usize size) { return windows_get_memory(size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); }

span platform_reserve_memory(usize size) { return windows_get_memory(size, MEM_RESERVE, PAGE_NOACCESS); }

bool32 platform_memory_commit(span block, usize size) {
    if ((block.data == NULL) || (size == 0) || (size > block.size)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (VirtualAlloc(block.data, size, MEM_COMMIT, PAGE_READWRITE) == NULL) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return FALSE;
    }
    return TRUE;
}

bool32 platform_memory_release(span block) {
    if ((block.data == NULL) || !VirtualFree(block.data, 0, MEM_RELEASE)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Paths and directories
 * ------------------------------------------------------------------------------------------ */

/* The state of an open directory. `FindFirstFileW` gives the first entry, thus the state keeps
 * the next entry until a read takes it. */
typedef struct windows_directory {
    HANDLE search;
    bool32 has_entry;
    /* The code of an error of the system that stopped the search, or `ERROR_CODE_NONE`. Each later read gives it. */
    error_code failure;
    WIN32_FIND_DATAW entry;
} windows_directory;

platform_path_kind platform_get_path_kind(string path) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count = windows_path_convert(units, path);
    DWORD attributes;

    if (count == 0) {
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    if (windows_path_is_after_file(units, count)) {
        return PLATFORM_PATH_KIND_NONE;
    }
    attributes = windows_get_attributes(units);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();

        if ((error == ERROR_FILE_NOT_FOUND) || (error == ERROR_PATH_NOT_FOUND) || (error == ERROR_DIRECTORY) ||
            (error == ERROR_BAD_NETPATH) || (error == ERROR_BAD_NET_NAME)) {
            return PLATFORM_PATH_KIND_NONE;
        }
        windows_set_error(error);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    return ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) ? PLATFORM_PATH_KIND_DIRECTORY : PLATFORM_PATH_KIND_FILE;
}

bool32 platform_make_directory(string path) {
    WCHAR units[WINDOWS_PATH_UNITS];

    if (windows_path_convert(units, path) == 0) {
        return FALSE;
    }
    if (!CreateDirectoryW(units, NULL)) {
        DWORD error = GetLastError();

        /* Windows does not permit a new directory at the root of a drive, which exists. */
        if ((error == ERROR_ACCESS_DENIED) && windows_path_is_directory(units)) {
            error = ERROR_ALREADY_EXISTS;
        }
        windows_set_error(error);
        return FALSE;
    }
    return TRUE;
}

usize platform_open_directory_size(string path) {
    if (!windows_path_check(path)) {
        return PLATFORM_SIZE_INVALID;
    }
    return sizeof(windows_directory);
}

static platform_directory windows_make_directory(windows_directory* state) {
    platform_directory directory;

    directory.handle = state;
    return directory;
}

/* Tells if a name is `.` or `..`. */
static bool32 windows_name_is_special(const WCHAR* name) {
    return (name[0] == L'.') && ((name[1] == 0) || ((name[1] == L'.') && (name[2] == 0)));
}

/*
 * Takes the next entry of the search. After the last entry, the state has no entry. An error of the system also
 * ends the search, and the state keeps its code. The function does not set the error code of the thread: the call
 * that gave the entry before has its result.
 */
static void windows_directory_advance(windows_directory* state) {
    if (!FindNextFileW(state->search, &state->entry)) {
        DWORD error = GetLastError();

        state->has_entry = FALSE;
        if (error != ERROR_NO_MORE_FILES) {
            state->failure = windows_get_error_code(error);
        }
    }
}

/* Moves to the next entry that is not `.` or `..`. */
static void windows_directory_skip(windows_directory* state) {
    while (state->has_entry && windows_name_is_special(state->entry.cFileName)) {
        windows_directory_advance(state);
    }
}

/* Starts the search for the entries of a directory. `units` has the `count` units of a path that `windows_path_convert`
 * made. Gives FALSE with the error code on failure. */
static bool32 windows_directory_open(windows_directory* state, WCHAR* units, usize count) {
    DWORD attributes;

    if (windows_path_is_after_file(units, count)) {
        error_code_set(ERROR_CODE_FILE_NOT_FOUND);
        return FALSE;
    }
    attributes = windows_get_attributes(units);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        windows_set_error(GetLastError());
        return FALSE;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        error_code_set(ERROR_CODE_PATH_NOT_DIRECTORY);
        return FALSE;
    }

    /*
     * The pattern `*` after the path selects each entry. A drive with no separator is the work directory of that
     * drive, thus it gets no separator. Windows does not change `/` in a path with the prefix `\\?\`.
     */
    if ((units[count - 1] != L'/') && (units[count - 1] != L'\\') && (units[count - 1] != L':')) {
        units[count] = L'\\';
        count += 1;
    }
    units[count] = L'*';
    units[count + 1] = 0;

    state->search = FindFirstFileW(units, &state->entry);
    state->has_entry = TRUE;
    state->failure = ERROR_CODE_NONE;
    if (state->search == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();

        /* The root of a drive has no entries `.` and `..`, thus it can have no entries. */
        if (error != ERROR_FILE_NOT_FOUND) {
            windows_set_error(error);
            return FALSE;
        }
        state->has_entry = FALSE;
    }
    windows_directory_skip(state);
    if (state->failure != ERROR_CODE_NONE) {
        if (state->search != INVALID_HANDLE_VALUE) {
            FindClose(state->search);
        }
        error_code_set(state->failure);
        return FALSE;
    }
    return TRUE;
}

platform_directory platform_open_directory(span destination, string path) {
    WCHAR units[WINDOWS_PATH_UNITS];
    windows_directory state;
    usize count = windows_path_convert(units, path);

    if (count == 0) {
        return windows_make_directory(NULL);
    }
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return windows_make_directory(NULL);
    }
    if (destination.size < sizeof(windows_directory)) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return windows_make_directory(NULL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(windows_directory)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return windows_make_directory(NULL);
    }
    if (!windows_directory_open(&state, units, count)) {
        return windows_make_directory(NULL);
    }
    memory_copy(destination.data, &state, sizeof(state));
    return windows_make_directory((windows_directory*)destination.data);
}

platform_directory platform_open_directory_in_arena(arena* memory, string path) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count = windows_path_convert(units, path);
    windows_directory* state;
    usize mark;

    if (count == 0) {
        return windows_make_directory(NULL);
    }
    if (memory == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return windows_make_directory(NULL);
    }
    mark = arena_get_mark(memory);
    state = ARENA_ALLOCATE(memory, windows_directory);
    if ((state != NULL) && !windows_directory_open(state, units, count)) {
        arena_reset(memory, mark);
        state = NULL;
    }
    return windows_make_directory(state);
}

/* Gives the number of units in the name of the next entry. */
static usize windows_directory_name_units(const windows_directory* state) {
    usize count = 0;

    while ((count < MAX_PATH) && (state->entry.cFileName[count] != 0)) {
        count += 1;
    }
    return count;
}

usize platform_directory_read_size(platform_directory directory) {
    windows_directory* state = (windows_directory*)directory.handle;

    if (state == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    if (state->failure != ERROR_CODE_NONE) {
        error_code_set(state->failure);
        return PLATFORM_SIZE_INVALID;
    }
    if (!state->has_entry) {
        return 0;
    }
    return windows_text_size(state->entry.cFileName, windows_directory_name_units(state));
}

/*
 * Goes to the entry after an entry whose name a read gave. A destination or an arena that is too small keeps the entry.
 * A name that UTF-8 cannot hold has no result in a larger one also, thus the search goes to the entry after it.
 */
static string windows_directory_give(windows_directory* state, string name) {
    if ((name.data != NULL) || (error_code_get() == ERROR_CODE_PATH_INVALID)) {
        windows_directory_advance(state);
        windows_directory_skip(state);
    }
    return name;
}

string platform_directory_read(span destination, platform_directory directory) {
    windows_directory* state = (windows_directory*)directory.handle;

    if ((state == NULL) || (destination.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (state->failure != ERROR_CODE_NONE) {
        error_code_set(state->failure);
        return string_make(NULL, 0);
    }
    if (!state->has_entry) {
        return string_make((const char*)destination.data, 0);
    }
    return windows_directory_give(
        state, windows_write_text(destination, state->entry.cFileName, windows_directory_name_units(state)));
}

string platform_directory_read_in_arena(arena* memory, platform_directory directory) {
    windows_directory* state = (windows_directory*)directory.handle;
    usize size = platform_directory_read_size(directory);
    usize count = ((state != NULL) && state->has_entry) ? windows_directory_name_units(state) : 0;

    if ((state == NULL) || !state->has_entry) {
        return windows_write_text_in_arena(memory, NULL, 0, size);
    }
    return windows_directory_give(state, windows_write_text_in_arena(memory, state->entry.cFileName, count, size));
}

bool32 platform_directory_close(platform_directory directory) {
    windows_directory* state = (windows_directory*)directory.handle;

    if (state == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if ((state->search != INVALID_HANDLE_VALUE) && !FindClose(state->search)) {
        windows_set_error(GetLastError());
        return FALSE;
    }
    state->search = INVALID_HANDLE_VALUE;
    state->has_entry = FALSE;
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * The process
 * ------------------------------------------------------------------------------------------ */

/* Gets the path of the executable in UTF-16. `units` has `WINDOWS_PATH_UNITS` units.
 * Gives the number of units, or 0 on failure. */
static usize windows_process_path_units(WCHAR* units) {
    DWORD count = GetModuleFileNameW(NULL, units, WINDOWS_PATH_UNITS);

    if (count == 0) {
        windows_set_error(GetLastError());
        return 0;
    }
    if ((count >= WINDOWS_PATH_UNITS) || (count > PLATFORM_PATH_SIZE_MAX)) {
        error_code_set(ERROR_CODE_PATH_TOO_LONG);
        return 0;
    }
    for (DWORD index = 0; index < count; index += 1) {
        if (units[index] == L'\\') {
            units[index] = L'/';
        }
    }
    return count;
}

/* Gives the number of bytes of a path in UTF-8, or `PLATFORM_SIZE_INVALID` on failure. A path that has no units comes
 * from a function that failed: its error code stays. */
static usize windows_path_text_size(const WCHAR* units, usize count) {
    usize size;

    if (count == 0) {
        return PLATFORM_SIZE_INVALID;
    }
    size = windows_text_size(units, count);
    if ((size != PLATFORM_SIZE_INVALID) && (size > PLATFORM_PATH_SIZE_MAX)) {
        error_code_set(ERROR_CODE_PATH_TOO_LONG);
        return PLATFORM_SIZE_INVALID;
    }
    return size;
}

usize platform_get_process_path_size(void) {
    WCHAR units[WINDOWS_PATH_UNITS];

    return windows_path_text_size(units, windows_process_path_units(units));
}

string platform_get_process_path(span destination) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    count = windows_process_path_units(units);
    if (windows_path_text_size(units, count) == PLATFORM_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    return windows_write_text(destination, units, count);
}

string platform_get_process_path_in_arena(arena* memory) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count = windows_process_path_units(units);

    return windows_write_text_in_arena(memory, units, count, windows_path_text_size(units, count));
}

/* Gets the value of an environment variable in UTF-16. `value` has `WINDOWS_VARIABLE_UNITS`
 * units. Gives the number of units, or `PLATFORM_SIZE_INVALID` on failure. */
static usize windows_variable_units(WCHAR* value, string name) {
    WCHAR units[WINDOWS_PATH_UNITS];
    int count;
    DWORD size;

    if ((name.data == NULL) || (name.size == 0) || (name.size > PLATFORM_PATH_SIZE_MAX)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    for (usize index = 0; index < name.size; index += 1) {
        if ((name.data[index] == '\0') || (name.data[index] == '=')) {
            error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            return PLATFORM_SIZE_INVALID;
        }
    }
    count =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data, (int)name.size, units, WINDOWS_PATH_UNITS - 1);
    if (count <= 0) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    units[count] = 0;

    /* A variable with an empty value also gives 0. Only the error tells the two cases apart. */
    SetLastError(ERROR_SUCCESS);
    size = GetEnvironmentVariableW(units, value, WINDOWS_VARIABLE_UNITS);
    if (size == 0) {
        DWORD error = GetLastError();

        if (error != ERROR_SUCCESS) {
            windows_set_error(error);
            return PLATFORM_SIZE_INVALID;
        }
    }
    if (size >= WINDOWS_VARIABLE_UNITS) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
        return PLATFORM_SIZE_INVALID;
    }
    return size;
}

/* Gives the number of bytes of the value of a variable in UTF-8. `count` is the result of `windows_variable_units`. */
static usize windows_variable_text_size(const WCHAR* value, usize count) {
    usize size;

    if (count == PLATFORM_SIZE_INVALID) {
        return PLATFORM_SIZE_INVALID;
    }
    size = windows_text_size(value, count);
    if (size == PLATFORM_SIZE_INVALID) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
    }
    return size;
}

usize platform_get_environment_size(string name) {
    WCHAR value[WINDOWS_VARIABLE_UNITS];

    return windows_variable_text_size(value, windows_variable_units(value, name));
}

string platform_get_environment(span destination, string name) {
    WCHAR value[WINDOWS_VARIABLE_UNITS];
    usize count;
    string result;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    count = windows_variable_units(value, name);
    if (count == PLATFORM_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    result = windows_write_text(destination, value, count);
    if ((result.data == NULL) && (error_code_get() == ERROR_CODE_PATH_INVALID)) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
    }
    return result;
}

string platform_get_environment_in_arena(arena* memory, string name) {
    WCHAR value[WINDOWS_VARIABLE_UNITS];
    usize count = windows_variable_units(value, name);

    return windows_write_text_in_arena(memory, value, count, windows_variable_text_size(value, count));
}

/* ---------------------------------------------------------------------------------------------
 * Arguments of a program with the C runtime library
 * ------------------------------------------------------------------------------------------ */

/* The C runtime library gives the arguments in the code page of the system, not in UTF-8. Thus
 * the function divides the command line of the process as `platform_process_run` does. */
string_list platform_make_process_arguments(i32 count, const char* const* texts) {
    UNUSED(texts);
    if (count < 0) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_list_make(NULL, 0);
    }
    return windows_collect_arguments();
}

/* ---------------------------------------------------------------------------------------------
 * Other programs
 * ------------------------------------------------------------------------------------------ */

/* The extension that a program name with no `.` gets. */
static const WCHAR WINDOWS_PROGRAM_EXTENSION[] = L".exe";
#define WINDOWS_PROGRAM_EXTENSION_UNITS 4

static bool32 windows_unit_is_separator(WCHAR unit) { return (unit == L'/') || (unit == L'\\'); }

/* Tells if the last part of a path in UTF-16 has a `.`. */
static bool32 windows_name_has_extension(const WCHAR* units, usize count) {
    for (usize index = count; index > 0; index -= 1) {
        if (windows_unit_is_separator(units[index - 1])) {
            return FALSE;
        }
        if (units[index - 1] == L'.') {
            return TRUE;
        }
    }
    return FALSE;
}

/* Tells if a path in UTF-16 names a thing that is not a directory. */
static bool32 windows_path_is_file(const WCHAR* units) {
    DWORD attributes = windows_get_attributes(units);

    return (attributes != INVALID_FILE_ATTRIBUTES) && ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

/* Writes a directory, a separator, and a name into `units`, which has `WINDOWS_PATH_UNITS` units.
 * Gives FALSE if the path is too long. */
static bool32 windows_join_path(WCHAR* units, const WCHAR* directory, usize directory_count, const WCHAR* name,
                                usize name_count) {
    usize count = directory_count;
    bool32 separator = (directory_count > 0) && !windows_unit_is_separator(directory[directory_count - 1]);

    if ((directory_count + (separator ? 1u : 0u) + name_count) >= WINDOWS_PATH_UNITS) {
        return FALSE;
    }
    memory_copy(units, directory, directory_count * sizeof(WCHAR));
    if (separator) {
        units[count] = L'\\';
        count += 1;
    }
    memory_copy(units + count, name, name_count * sizeof(WCHAR));
    units[count + name_count] = 0;
    return TRUE;
}

/* Finds the executable file of a program in UTF-16. `result` has `WINDOWS_PATH_UNITS` units.
 * The character `/` divides the parts of the result. Gives the number of units, or 0 on failure. */
static usize windows_program_units(WCHAR* result, string name) {
    WCHAR name_units[WINDOWS_PATH_UNITS];
    WCHAR directories[WINDOWS_VARIABLE_UNITS];
    usize name_count = windows_path_convert(name_units, name);
    bool32 is_path = FALSE;
    usize count = 0;
    DWORD size;

    if (name_count == 0) {
        return 0;
    }
    if (!windows_name_has_extension(name_units, name_count)) {
        if ((name_count + WINDOWS_PROGRAM_EXTENSION_UNITS) >= WINDOWS_PATH_UNITS) {
            error_code_set(ERROR_CODE_PATH_TOO_LONG);
            return 0;
        }
        memory_copy(name_units + name_count, WINDOWS_PROGRAM_EXTENSION, sizeof(WINDOWS_PROGRAM_EXTENSION));
        name_count += WINDOWS_PROGRAM_EXTENSION_UNITS;
    }
    for (usize index = 0; index < name_count; index += 1) {
        is_path = is_path || windows_unit_is_separator(name_units[index]);
    }

    if (is_path) {
        if (!windows_path_is_file(name_units)) {
            error_code_set(ERROR_CODE_FILE_NOT_FOUND);
            return 0;
        }
        memory_copy(result, name_units, (name_count + 1) * sizeof(WCHAR));
        count = name_count;
    } else {
        usize start = 0;

        size = GetEnvironmentVariableW(L"PATH", directories, WINDOWS_VARIABLE_UNITS);
        if ((size == 0) || (size >= WINDOWS_VARIABLE_UNITS)) {
            error_code_set(ERROR_CODE_FILE_NOT_FOUND);
            return 0;
        }
        while ((count == 0) && (start < size)) {
            usize end = start;
            usize first = start;
            usize last;

            while ((end < size) && (directories[end] != L';')) {
                end += 1;
            }
            last = end;
            /* A directory of PATH can have quotation marks around it. */
            if (((last - first) >= 2) && (directories[first] == L'"') && (directories[last - 1] == L'"')) {
                first += 1;
                last -= 1;
            }
            if ((last > first) &&
                windows_join_path(result, directories + first, last - first, name_units, name_count) &&
                windows_path_is_file(result)) {
                while (result[count] != 0) {
                    count += 1;
                }
            }
            start = end + 1;
        }
        if (count == 0) {
            error_code_set(ERROR_CODE_FILE_NOT_FOUND);
            return 0;
        }
    }
    for (usize index = 0; index < count; index += 1) {
        if (result[index] == L'\\') {
            result[index] = L'/';
        }
    }
    return count;
}

usize platform_find_program_size(string name) {
    WCHAR units[WINDOWS_PATH_UNITS];

    return windows_path_text_size(units, windows_program_units(units, name));
}

string platform_find_program(span destination, string name) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    count = windows_program_units(units, name);
    if (windows_path_text_size(units, count) == PLATFORM_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    return windows_write_text(destination, units, count);
}

string platform_find_program_in_arena(arena* memory, string name) {
    WCHAR units[WINDOWS_PATH_UNITS];
    usize count = windows_program_units(units, name);

    return windows_write_text_in_arena(memory, units, count, windows_path_text_size(units, count));
}

/*
 * Tells if a path names a batch file: its last part ends with `.bat` or `.cmd`, in each case of the letters.
 * Windows ignores spaces and periods at the end of a file name, thus the function does also.
 */
static bool32 windows_path_is_batch(string path) {
    static const char EXTENSIONS[2][4] = {{'.', 'b', 'a', 't'}, {'.', 'c', 'm', 'd'}};
    usize end = path.size;

    while ((end > 0) && ((path.data[end - 1] == ' ') || (path.data[end - 1] == '.'))) {
        end -= 1;
    }
    if (end < sizeof(EXTENSIONS[0])) {
        return FALSE;
    }
    for (usize index = 0; index < ARRAY_COUNT(EXTENSIONS); index += 1) {
        bool32 equal = TRUE;

        for (usize position = 0; position < sizeof(EXTENSIONS[0]); position += 1) {
            char byte = path.data[end - sizeof(EXTENSIONS[0]) + position];

            if ((byte >= 'A') && (byte <= 'Z')) {
                byte = (char)(byte - 'A' + 'a');
            }
            equal = equal && (byte == EXTENSIONS[index][position]);
        }
        if (equal) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Gives the number of bytes of the command line of a child, or `PLATFORM_SIZE_INVALID` on
 * failure. The command line starts with the path. */
static usize windows_child_line_size(string path, string_list arguments) {
    usize size;

    if (!windows_path_check(path)) {
        return PLATFORM_SIZE_INVALID;
    }
    /* Windows starts a batch file with its command interpreter. That program reads the command line with rules
     * of its own. Thus the child does not get the arguments as they are, and an argument can run as a command. */
    if (windows_path_is_batch(path)) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
        return PLATFORM_SIZE_INVALID;
    }
    size = command_line_join_size(path, arguments);
    if (size == COMMAND_LINE_SIZE_INVALID) {
        if (error_code_get() == ERROR_CODE_SIZE_OVERFLOW) {
            error_code_set(ERROR_CODE_INPUT_TOO_LARGE);
        }
        return PLATFORM_SIZE_INVALID;
    }
    if ((size / sizeof(WCHAR)) > WINDOWS_COMMAND_LINE_UNITS_MAX) {
        error_code_set(ERROR_CODE_INPUT_TOO_LARGE);
        return PLATFORM_SIZE_INVALID;
    }
    return size;
}

usize platform_child_start_size(string path, string_list arguments) { return windows_child_line_size(path, arguments); }

/* Gives a copy of a standard handle that the child can inherit, or NULL. */
static HANDLE windows_handle_inheritable(DWORD stream) {
    HANDLE handle = GetStdHandle(stream);
    HANDLE copy = NULL;

    if ((handle == NULL) || (handle == INVALID_HANDLE_VALUE)) {
        return NULL;
    }
    if (!DuplicateHandle(GetCurrentProcess(), handle, GetCurrentProcess(), &copy, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
        return NULL;
    }
    return copy;
}

static void windows_handle_close(HANDLE handle) {
    if (handle != NULL) {
        CloseHandle(handle);
    }
}

static platform_child windows_make_child(HANDLE handle) {
    platform_child child;

    child.handle = handle;
    return child;
}

/* Starts a program with a command line that starts with its path. The system can change the bytes of the line. */
static platform_child windows_child_run(string path, const u16* line) {
    WCHAR application[WINDOWS_PATH_UNITS];
    STARTUPINFOW startup;
    PROCESS_INFORMATION information;
    usize count;
    BOOL started;
    DWORD error;

    if (line == NULL) {
        return windows_make_child(NULL);
    }
    count = windows_path_convert(application, path);
    if (count == 0) {
        return windows_make_child(NULL);
    }
    for (usize index = 0; index < count; index += 1) {
        if (application[index] == L'/') {
            application[index] = L'\\';
        }
    }

    memory_zero(&startup, sizeof(startup));
    memory_zero(&information, sizeof(information));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = windows_handle_inheritable(STD_INPUT_HANDLE);
    startup.hStdOutput = windows_handle_inheritable(STD_OUTPUT_HANDLE);
    startup.hStdError = windows_handle_inheritable(STD_ERROR_HANDLE);

    /* The child inherits the copies of the standard handles. The files of the library are not
     * inheritable, thus the child gets no other handle of them. */
    started = CreateProcessW(application, (WCHAR*)line, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &information);
    error = GetLastError();
    windows_handle_close(startup.hStdInput);
    windows_handle_close(startup.hStdOutput);
    windows_handle_close(startup.hStdError);
    if (!started) {
        windows_set_error(error);
        return windows_make_child(NULL);
    }
    CloseHandle(information.hThread);
    return windows_make_child(information.hProcess);
}

platform_child platform_child_start(span destination, string path, string_list arguments) {
    usize size;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return windows_make_child(NULL);
    }
    size = windows_child_line_size(path, arguments);
    if (size == PLATFORM_SIZE_INVALID) {
        return windows_make_child(NULL);
    }
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return windows_make_child(NULL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(void*)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return windows_make_child(NULL);
    }
    return windows_child_run(path, command_line_join(destination, path, arguments));
}

platform_child platform_child_start_in_arena(arena* memory, string path, string_list arguments) {
    platform_child child;
    usize mark;

    if (memory == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return windows_make_child(NULL);
    }
    if (windows_child_line_size(path, arguments) == PLATFORM_SIZE_INVALID) {
        return windows_make_child(NULL);
    }
    mark = arena_get_mark(memory);
    child = windows_child_run(path, command_line_join_in_arena(memory, path, arguments));
    arena_reset(memory, mark);
    return child;
}

bool32 platform_child_wait(platform_child child, i32* exit_status) {
    DWORD status = 0;
    bool32 success;

    if ((child.handle == NULL) || (exit_status == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        if (child.handle != NULL) {
            CloseHandle(child.handle);
        }
        return FALSE;
    }
    success =
        (WaitForSingleObject(child.handle, INFINITE) == WAIT_OBJECT_0) && GetExitCodeProcess(child.handle, &status);
    CloseHandle(child.handle);
    if (!success) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
        return FALSE;
    }
    *exit_status = (i32)status;
    return TRUE;
}
