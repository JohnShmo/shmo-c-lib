/**
 * @file
 * The platform layer for Linux.
 *
 * The library does not use the C standard library. Thus this file calls the kernel directly
 * through `linux_system_call`. Each processor family has an assembly file that defines that
 * function.
 *
 * The dynamic loader of the system prepares the thread-local objects of the first thread
 * before the start code of the executable runs. The start code gives the address of the first
 * stack to `platform_process_run`.
 */

#include "shmo/error_code.h"
#include "shmo/file_io.h"
#include "shmo/memory_utilities.h"
#include "shmo/platform.h"

#if !PLATFORM_OS_LINUX
#error "platform_linux.c is for Linux only."
#endif

/* ---------------------------------------------------------------------------------------------
 * System calls
 * ------------------------------------------------------------------------------------------ */

/* On a 32-bit processor, the call `LINUX_CALL_SEEK` is `_llseek`. It gives a 64-bit position
 * through a pointer. On a 64-bit processor, it is `lseek`, which gives the position. */
#if PLATFORM_ARCH_X64 && (PLATFORM_POINTER_BITS == 64)
#define LINUX_CALL_READ 0
#define LINUX_CALL_WRITE 1
#define LINUX_CALL_CLOSE 3
#define LINUX_CALL_SEEK 8
#define LINUX_CALL_MEMORY_MAP 9
#define LINUX_CALL_MEMORY_PROTECT 10
#define LINUX_CALL_MEMORY_UNMAP 11
#define LINUX_CALL_DIRECTORY_ENTRIES 217
#define LINUX_CALL_EXIT_GROUP 231
#define LINUX_CALL_OPEN_AT 257
#define LINUX_CALL_UNLINK_AT 263
#define LINUX_CALL_READ_LINK_AT 267
#define LINUX_CALL_ACCESS_AT 269
#elif PLATFORM_ARCH_X86
#define LINUX_CALL_READ 3
#define LINUX_CALL_WRITE 4
#define LINUX_CALL_CLOSE 6
#define LINUX_CALL_MEMORY_UNMAP 91
#define LINUX_CALL_MEMORY_PROTECT 125
#define LINUX_CALL_SEEK 140
#define LINUX_CALL_MEMORY_MAP 192
#define LINUX_CALL_DIRECTORY_ENTRIES 220
#define LINUX_CALL_EXIT_GROUP 252
#define LINUX_CALL_OPEN_AT 295
#define LINUX_CALL_UNLINK_AT 301
#define LINUX_CALL_READ_LINK_AT 305
#define LINUX_CALL_ACCESS_AT 307
#elif PLATFORM_ARCH_ARM32
#define LINUX_CALL_READ 3
#define LINUX_CALL_WRITE 4
#define LINUX_CALL_CLOSE 6
#define LINUX_CALL_MEMORY_UNMAP 91
#define LINUX_CALL_MEMORY_PROTECT 125
#define LINUX_CALL_SEEK 140
#define LINUX_CALL_MEMORY_MAP 192
#define LINUX_CALL_DIRECTORY_ENTRIES 217
#define LINUX_CALL_EXIT_GROUP 248
#define LINUX_CALL_OPEN_AT 322
#define LINUX_CALL_UNLINK_AT 328
#define LINUX_CALL_READ_LINK_AT 332
#define LINUX_CALL_ACCESS_AT 334
#elif PLATFORM_ARCH_ARM64 || PLATFORM_ARCH_RISCV64 || PLATFORM_ARCH_RISCV32
#define LINUX_CALL_UNLINK_AT 35
#define LINUX_CALL_ACCESS_AT 48
#define LINUX_CALL_OPEN_AT 56
#define LINUX_CALL_CLOSE 57
#define LINUX_CALL_DIRECTORY_ENTRIES 61
#define LINUX_CALL_SEEK 62
#define LINUX_CALL_READ 63
#define LINUX_CALL_WRITE 64
#define LINUX_CALL_READ_LINK_AT 78
#define LINUX_CALL_EXIT_GROUP 94
#define LINUX_CALL_MEMORY_UNMAP 215
#define LINUX_CALL_MEMORY_MAP 222
#define LINUX_CALL_MEMORY_PROTECT 226
#else
#error "The Linux platform layer has no system call function for this processor."
#endif

/* The flags of the open call. ARM and ARM64 have their own value for a directory. A 32-bit
 * processor needs a flag for a file of 2 GiB or more. */
#define LINUX_OPEN_READ 0
#define LINUX_OPEN_WRITE 01
#define LINUX_OPEN_CREATE 0100
#define LINUX_OPEN_TRUNCATE 01000
#define LINUX_OPEN_CLOSE_ON_EXEC 02000000
#if PLATFORM_ARCH_ARM32 || PLATFORM_ARCH_ARM64
#define LINUX_OPEN_DIRECTORY 040000
#else
#define LINUX_OPEN_DIRECTORY 0200000
#endif
#if PLATFORM_ARCH_ARM32
#define LINUX_OPEN_LARGE_FILE 0400000
#elif PLATFORM_POINTER_BITS == 32
#define LINUX_OPEN_LARGE_FILE 0100000
#else
#define LINUX_OPEN_LARGE_FILE 0
#endif

/* The access rights of a file that the open call makes, before the mask of the process. */
#define LINUX_FILE_RIGHTS 0666

/* The value of a directory argument that selects the work directory. */
#define LINUX_DIRECTORY_WORK (-100)

/* The base of a seek. */
#define LINUX_SEEK_START 0
#define LINUX_SEEK_CURRENT 1
#define LINUX_SEEK_END 2

/* The arguments of the memory map call for memory that has no file. The protect call takes the
 * same access rights. */
#define LINUX_MAP_NO_ACCESS 0x0
#define LINUX_MAP_READ_WRITE 0x3
#define LINUX_MAP_PRIVATE_NO_FILE 0x22

/* The kernel gives an error code as a negative number that is not smaller than this value. */
#define LINUX_ERROR_FIRST (-4095)

/* The error numbers of the kernel. A system call gives the negative value. */
#define LINUX_ERROR_PERMISSION 1
#define LINUX_ERROR_NO_ENTRY 2
#define LINUX_ERROR_INTERRUPTED 4
#define LINUX_ERROR_BAD_FILE 9
#define LINUX_ERROR_NO_MEMORY 12
#define LINUX_ERROR_ACCESS 13
#define LINUX_ERROR_NOT_DIRECTORY 20
#define LINUX_ERROR_IS_DIRECTORY 21
#define LINUX_ERROR_INVALID 22
#define LINUX_ERROR_FILE_TOO_LARGE 27
#define LINUX_ERROR_NO_SPACE 28
#define LINUX_ERROR_SEEK_PIPE 29
#define LINUX_ERROR_READ_ONLY 30
#define LINUX_ERROR_NAME_TOO_LONG 36
#define LINUX_ERROR_OVERFLOW 75
#define LINUX_ERROR_QUOTA 122

/* The largest number of bytes that the kernel transfers in one read or write call. */
#define LINUX_TRANSFER_SIZE_MAX 0x7FFFF000u

/**
 * Calls the Linux kernel.
 *
 * @param number The number of the system call. Each processor family has its own numbers.
 * @param first The first argument.
 * @param second The second argument.
 * @param third The third argument.
 * @param fourth The fourth argument.
 * @param fifth The fifth argument.
 * @param sixth The sixth argument.
 * @return The result of the system call. A negative number is an error code.
 */
iptr linux_system_call(iptr number, iptr first, iptr second, iptr third, iptr fourth, iptr fifth, iptr sixth);

/* ---------------------------------------------------------------------------------------------
 * Process
 * ------------------------------------------------------------------------------------------ */

/* The memory for the list of arguments. The bytes of the arguments stay on the first stack. */
static String linuxArgumentStorage[PLATFORM_ARGUMENT_COUNT_MAX];

/* The environment of the process: C strings of the form `NAME=value` on the first stack, with a
 * null pointer after the last. `platform_process_run` sets it. */
static const char* const* linuxEnvironment = NULL;

/* The environment of the C library. It exists only in a process that uses the C library. Then
 * the start code of the C library runs, and not `platform_process_run`. The C library also
 * changes it when the program sets a variable. */
extern COMPILER_WEAK char** environ;

/* The kernel puts the number of arguments at the start of the first stack. A pointer to each
 * argument follows, and then a null pointer. The pointers to the environment variables come
 * after it. */
void platform_process_run(PlatformMainFunction function, const void* stack) {
    const uptr* words = (const uptr*)stack;
    usize count;
    const char* const* texts;
    StringList arguments;

    ASSERT_ALWAYS((function != NULL) && (words != NULL));
    count = (usize)words[0];
    texts = (const char* const*)(words + 1);
    linuxEnvironment = texts + count + 1;
    if (count > PLATFORM_ARGUMENT_COUNT_MAX) {
        platform_process_exit(PLATFORM_EXIT_ARGUMENTS_REFUSED);
    }
    arguments = string_list_from_terminated(SPAN_FROM_ARRAY(linuxArgumentStorage), texts, count);
    if (arguments.data == NULL) {
        platform_process_exit(PLATFORM_EXIT_ARGUMENTS_REFUSED);
    }
    platform_process_exit(function(arguments));
}

void platform_process_exit(i32 exitCode) {
    linux_system_call(LINUX_CALL_EXIT_GROUP, exitCode, 0, 0, 0, 0, 0);
    UNREACHABLE();
}

/* ---------------------------------------------------------------------------------------------
 * Paths and errors
 * ------------------------------------------------------------------------------------------ */

/* Tells if the result of a system call is an error. */
static bool32 linux_result_is_error(iptr result) { return (result < 0) && (result >= LINUX_ERROR_FIRST); }

/* Sets the error code that agrees with the error of a system call. */
static void linux_error_set(iptr result) {
    ErrorCode code;

    switch (-result) {
        case LINUX_ERROR_NO_ENTRY:
        case LINUX_ERROR_NOT_DIRECTORY:
            code = ERROR_CODE_FILE_NOT_FOUND;
            break;
        case LINUX_ERROR_PERMISSION:
        case LINUX_ERROR_ACCESS:
        case LINUX_ERROR_READ_ONLY:
            code = ERROR_CODE_FILE_ACCESS_DENIED;
            break;
        case LINUX_ERROR_IS_DIRECTORY:
            code = ERROR_CODE_FILE_IS_DIRECTORY;
            break;
        case LINUX_ERROR_NAME_TOO_LONG:
            code = ERROR_CODE_PATH_TOO_LONG;
            break;
        case LINUX_ERROR_NO_SPACE:
        case LINUX_ERROR_QUOTA:
        case LINUX_ERROR_FILE_TOO_LARGE:
            code = ERROR_CODE_STORAGE_FULL;
            break;
        case LINUX_ERROR_NO_MEMORY:
            code = ERROR_CODE_MEMORY_UNAVAILABLE;
            break;
        case LINUX_ERROR_BAD_FILE:
            code = ERROR_CODE_ARGUMENT_INVALID;
            break;
        case LINUX_ERROR_SEEK_PIPE:
            code = ERROR_CODE_FILE_SIZE_UNKNOWN;
            break;
        case LINUX_ERROR_OVERFLOW:
            code = ERROR_CODE_SIZE_OVERFLOW;
            break;
        default:
            code = ERROR_CODE_SYSTEM_FAILED;
            break;
    }
    error_code_set(code);
}

/* Examines the text of a path, and writes it with a terminator into `text`, which has
 * `PLATFORM_PATH_SIZE_MAX + 1` bytes. Sets the error code and gives FALSE on failure. */
static bool32 linux_path_convert(char* text, String path) {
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
        text[index] = path.data[index];
    }
    text[path.size] = '\0';
    return TRUE;
}

/* Opens a path that `linux_path_convert` made. Starts the call again after an interruption.
 * Gives the file descriptor, or the error of the kernel. */
static iptr linux_open(const char* text, iptr flags) {
    iptr result;

    do {
        result = linux_system_call(LINUX_CALL_OPEN_AT, LINUX_DIRECTORY_WORK, (iptr)text,
                                   flags | LINUX_OPEN_CLOSE_ON_EXEC | LINUX_OPEN_LARGE_FILE, LINUX_FILE_RIGHTS, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    return result;
}

static void linux_close(iptr descriptor) { linux_system_call(LINUX_CALL_CLOSE, descriptor, 0, 0, 0, 0, 0); }

/* Gives the kind of a path that `linux_path_convert` made. The code needs no `stat` struct,
 * because its layout is different for each processor. */
static PlatformPathKind linux_path_kind(const char* text) {
    iptr result = linux_system_call(LINUX_CALL_ACCESS_AT, LINUX_DIRECTORY_WORK, (iptr)text, 0, 0, 0, 0);

    if ((result == -LINUX_ERROR_NO_ENTRY) || (result == -LINUX_ERROR_NOT_DIRECTORY)) {
        return PLATFORM_PATH_KIND_NONE;
    }
    if (linux_result_is_error(result)) {
        linux_error_set(result);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }

    /* The kernel examines the flag for a directory before the access rights. Thus a directory
     * that the process cannot read gives the access error, and not the directory error. */
    result = linux_open(text, LINUX_OPEN_READ | LINUX_OPEN_DIRECTORY);
    if ((result == -LINUX_ERROR_ACCESS) || (result == -LINUX_ERROR_PERMISSION)) {
        return PLATFORM_PATH_KIND_DIRECTORY;
    }
    if (result == -LINUX_ERROR_NOT_DIRECTORY) {
        return PLATFORM_PATH_KIND_FILE;
    }
    if (linux_result_is_error(result)) {
        linux_error_set(result);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    linux_close(result);
    return PLATFORM_PATH_KIND_DIRECTORY;
}

/* ---------------------------------------------------------------------------------------------
 * Files
 *
 * The handle of a file is the file descriptor plus 1. Thus the descriptor 0 has a handle that
 * is not `NULL`.
 * ------------------------------------------------------------------------------------------ */

static IoFile linux_file_make(iptr descriptor) {
    IoFile file;

    file.handle = (void*)(uptr)(descriptor + 1);
    return file;
}

static iptr linux_file_descriptor(IoFile file) { return (iptr)(uptr)file.handle - 1; }

/* The number of bytes for the probe that finds a directory. One entry of a directory has more bytes. */
#define LINUX_PROBE_SIZE 64

IoFile io_open(String path, IoFileMode mode) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    iptr flags;
    iptr result;

    if (!linux_path_convert(text, path)) {
        return linux_file_make(-1);
    }
    if (mode == IO_FILE_MODE_READ) {
        flags = LINUX_OPEN_READ;
    } else if (mode == IO_FILE_MODE_WRITE) {
        flags = LINUX_OPEN_WRITE | LINUX_OPEN_CREATE | LINUX_OPEN_TRUNCATE;
    } else {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return linux_file_make(-1);
    }

    result = linux_open(text, flags);
    if (linux_result_is_error(result)) {
        linux_error_set(result);
        return linux_file_make(-1);
    }

    /* The kernel opens a directory for a read. A directory gives entries to the probe, and each
     * other file gives the directory error. */
    if (mode == IO_FILE_MODE_READ) {
        u64 probe[LINUX_PROBE_SIZE / sizeof(u64)];
        iptr entries = linux_system_call(LINUX_CALL_DIRECTORY_ENTRIES, result, (iptr)probe, sizeof(probe), 0, 0, 0);

        if (entries != -LINUX_ERROR_NOT_DIRECTORY) {
            linux_close(result);
            error_code_set(ERROR_CODE_FILE_IS_DIRECTORY);
            return linux_file_make(-1);
        }
    }
    return linux_file_make(result);
}

bool32 io_close(IoFile file) {
    iptr result;

    if (file.handle == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_CLOSE, linux_file_descriptor(file), 0, 0, 0, 0, 0);
    if (linux_result_is_error(result) && (result != -LINUX_ERROR_INTERRUPTED)) {
        error_code_set((result == -LINUX_ERROR_BAD_FILE) ? ERROR_CODE_ARGUMENT_INVALID : ERROR_CODE_SYSTEM_FAILED);
        return FALSE;
    }
    return TRUE;
}

/* Moves the position of a file. Gives FALSE and sets the error code on failure. */
static bool32 linux_seek(iptr descriptor, i64 offset, iptr base, i64* position) {
#if PLATFORM_POINTER_BITS == 32
    iptr result = linux_system_call(LINUX_CALL_SEEK, descriptor, (iptr)(u32)((u64)offset >> 32),
                                    (iptr)(u32)((u64)offset & U32_MAX), (iptr)position, base, 0);
#else
    iptr result = linux_system_call(LINUX_CALL_SEEK, descriptor, (iptr)offset, base, 0, 0, 0);

    if (!linux_result_is_error(result)) {
        *position = (i64)result;
    }
#endif
    if (linux_result_is_error(result)) {
        linux_error_set(result);
        return FALSE;
    }
    return TRUE;
}

usize io_read_size(IoFile file) {
    iptr descriptor;
    i64 position;
    i64 end;
    i64 unused;
    u64 remaining;

    if (file.handle == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    descriptor = linux_file_descriptor(file);
    if (!linux_seek(descriptor, 0, LINUX_SEEK_CURRENT, &position) || !linux_seek(descriptor, 0, LINUX_SEEK_END, &end) ||
        !linux_seek(descriptor, position, LINUX_SEEK_START, &unused)) {
        return PLATFORM_SIZE_INVALID;
    }
    remaining = (end > position) ? (u64)(end - position) : 0;
#if PLATFORM_POINTER_BITS == 32
    if (remaining >= PLATFORM_SIZE_INVALID) {
        error_code_set(ERROR_CODE_SIZE_OVERFLOW);
        return PLATFORM_SIZE_INVALID;
    }
#endif
    return (usize)remaining;
}

String io_read(Span destination, IoFile file) {
    usize request = MIN(destination.size, LINUX_TRANSFER_SIZE_MAX);
    iptr result;

    if ((file.handle == NULL) || (destination.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (request == 0) {
        return string_make((const char*)destination.data, 0);
    }
    do {
        result = linux_system_call(LINUX_CALL_READ, linux_file_descriptor(file), (iptr)destination.data, (iptr)request,
                                   0, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    if (linux_result_is_error(result)) {
        error_code_set((result == -LINUX_ERROR_BAD_FILE) ? ERROR_CODE_ARGUMENT_INVALID : ERROR_CODE_SYSTEM_FAILED);
        return string_make(NULL, 0);
    }
    return string_make((const char*)destination.data, (usize)result);
}

bool32 io_write(IoFile file, String bytes) {
    usize total = 0;
    iptr descriptor;

    if ((file.handle == NULL) || ((bytes.data == NULL) && (bytes.size > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    descriptor = linux_file_descriptor(file);
    while (total < bytes.size) {
        usize request = MIN(bytes.size - total, LINUX_TRANSFER_SIZE_MAX);
        iptr result =
            linux_system_call(LINUX_CALL_WRITE, descriptor, (iptr)(bytes.data + total), (iptr)request, 0, 0, 0);

        if (result == -LINUX_ERROR_INTERRUPTED) {
            continue;
        }
        if (linux_result_is_error(result)) {
            if (result == -LINUX_ERROR_BAD_FILE) {
                error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            } else if ((result == -LINUX_ERROR_NO_SPACE) || (result == -LINUX_ERROR_QUOTA) ||
                       (result == -LINUX_ERROR_FILE_TOO_LARGE)) {
                error_code_set(ERROR_CODE_STORAGE_FULL);
            } else {
                error_code_set(ERROR_CODE_SYSTEM_FAILED);
            }
            return FALSE;
        }
        if (result == 0) {
            error_code_set(ERROR_CODE_SYSTEM_FAILED);
            return FALSE;
        }
        total += (usize)result;
    }
    return TRUE;
}

bool32 io_remove(String path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    iptr result;

    if (!linux_path_convert(text, path)) {
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_UNLINK_AT, LINUX_DIRECTORY_WORK, (iptr)text, 0, 0, 0, 0);
    if (linux_result_is_error(result)) {
        /* POSIX gives the permission error for a directory. Linux gives the directory error. */
        if ((result == -LINUX_ERROR_PERMISSION) && (linux_path_kind(text) == PLATFORM_PATH_KIND_DIRECTORY)) {
            error_code_set(ERROR_CODE_FILE_IS_DIRECTORY);
        } else {
            linux_error_set(result);
        }
        return FALSE;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Standard streams
 * ------------------------------------------------------------------------------------------ */

IoFile io_stream_get(IoStream stream) {
    if (stream == IO_STREAM_INPUT) {
        return linux_file_make(0);
    }
    if (stream == IO_STREAM_OUTPUT) {
        return linux_file_make(1);
    }
    if (stream == IO_STREAM_ERROR) {
        return linux_file_make(2);
    }
    error_code_set(ERROR_CODE_ARGUMENT_INVALID);
    return linux_file_make(-1);
}

/* ---------------------------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------------------------ */

/* The kernel rounds the size up to a page. A size that is near the limit of a `usize` then
 * becomes zero, thus the function refuses such a size before the call. */
#define LINUX_MEMORY_SIZE_MAX (USIZE_MAX - 0xFFFFu)

/* Maps private memory that has no file, with the access rights of its pages. */
static Span linux_memory_map(usize size, iptr protection) {
    iptr result;

    if (size == 0) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return memory_span_make(NULL, 0);
    }
    if (size > LINUX_MEMORY_SIZE_MAX) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return memory_span_make(NULL, 0);
    }
    result = linux_system_call(LINUX_CALL_MEMORY_MAP, 0, (iptr)size, protection, LINUX_MAP_PRIVATE_NO_FILE, -1, 0);
    if (linux_result_is_error(result)) {
        error_code_set((result == -LINUX_ERROR_NO_MEMORY) || (result == -LINUX_ERROR_INVALID)
                           ? ERROR_CODE_MEMORY_UNAVAILABLE
                           : ERROR_CODE_SYSTEM_FAILED);
        return memory_span_make(NULL, 0);
    }
    return memory_span_make((void*)result, size);
}

Span platform_memory_allocate(usize size) { return linux_memory_map(size, LINUX_MAP_READ_WRITE); }

Span platform_memory_reserve(usize size) { return linux_memory_map(size, LINUX_MAP_NO_ACCESS); }

bool32 platform_memory_commit(Span block, usize size) {
    iptr result;

    if ((block.data == NULL) || (size == 0) || (size > block.size)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_MEMORY_PROTECT, (iptr)block.data, (iptr)size, LINUX_MAP_READ_WRITE, 0, 0, 0);
    if (linux_result_is_error(result)) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return FALSE;
    }
    return TRUE;
}

bool32 platform_memory_release(Span block) {
    iptr result;

    if ((block.data == NULL) || (block.size == 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_MEMORY_UNMAP, (iptr)block.data, (iptr)block.size, 0, 0, 0, 0);
    if (linux_result_is_error(result)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Paths and directories
 * ------------------------------------------------------------------------------------------ */

/* The number of bytes for the entries that one call gives. One entry has a maximum of 280 bytes. */
#define LINUX_DIRECTORY_BUFFER_SIZE 2048

/* The bytes of one entry before its name: the inode number (8), the offset (8), the size of the
 * entry (2), and the type (1). The layout is the same for each processor. */
#define LINUX_ENTRY_SIZE_OFFSET 16
#define LINUX_ENTRY_NAME_OFFSET 19

/* The state of an open directory. The buffer holds the entries of the last call. */
typedef struct LinuxDirectory {
    iptr descriptor;
    u32 position;
    u32 end;
    bool32 finished;
    uptr buffer[LINUX_DIRECTORY_BUFFER_SIZE / sizeof(uptr)];
} LinuxDirectory;

PlatformPathKind platform_path_kind_get(String path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (!linux_path_convert(text, path)) {
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    return linux_path_kind(text);
}

usize platform_directory_open_size(String path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (!linux_path_convert(text, path)) {
        return PLATFORM_SIZE_INVALID;
    }
    return sizeof(LinuxDirectory);
}

static PlatformDirectory linux_directory_make(LinuxDirectory* state) {
    PlatformDirectory directory;

    directory.handle = state;
    return directory;
}

PlatformDirectory platform_directory_open(Span destination, String path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    LinuxDirectory* state;
    iptr result;

    if (!linux_path_convert(text, path)) {
        return linux_directory_make(NULL);
    }
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return linux_directory_make(NULL);
    }
    if (destination.size < sizeof(LinuxDirectory)) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return linux_directory_make(NULL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(LinuxDirectory)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return linux_directory_make(NULL);
    }

    result = linux_open(text, LINUX_OPEN_READ | LINUX_OPEN_DIRECTORY);
    if (result == -LINUX_ERROR_NOT_DIRECTORY) {
        /* The error is the same for a file and for a path below a file. */
        PlatformPathKind kind = linux_path_kind(text);

        if (kind != PLATFORM_PATH_KIND_UNKNOWN) {
            error_code_set((kind == PLATFORM_PATH_KIND_FILE) ? ERROR_CODE_PATH_NOT_DIRECTORY
                                                             : ERROR_CODE_FILE_NOT_FOUND);
        }
        return linux_directory_make(NULL);
    }
    if (linux_result_is_error(result)) {
        linux_error_set(result);
        return linux_directory_make(NULL);
    }

    state = (LinuxDirectory*)destination.data;
    state->descriptor = result;
    state->position = 0;
    state->end = 0;
    state->finished = FALSE;
    return linux_directory_make(state);
}

/* Gives the size of the entry at the position of the buffer. */
static u16 linux_entry_size(const LinuxDirectory* state) {
    u16 size;

    memory_copy(&size, (const u8*)state->buffer + state->position + LINUX_ENTRY_SIZE_OFFSET, sizeof(size));
    return size;
}

/* Gives the name of the entry at the position of the buffer. */
static String linux_entry_name(const LinuxDirectory* state) {
    return string_from_terminated((const char*)state->buffer + state->position + LINUX_ENTRY_NAME_OFFSET);
}

/* Moves the position to the next entry that is not `.` or `..`, and gets more entries from the
 * kernel when the buffer has no more. Gives FALSE and sets the error code on failure. */
static bool32 linux_directory_next(LinuxDirectory* state) {
    while (!state->finished) {
        if (state->position < state->end) {
            String name = linux_entry_name(state);

            if (!string_match(name, STRING_LITERAL(".")) && !string_match(name, STRING_LITERAL(".."))) {
                return TRUE;
            }
            state->position += linux_entry_size(state);
        } else {
            iptr result = linux_system_call(LINUX_CALL_DIRECTORY_ENTRIES, state->descriptor, (iptr)state->buffer,
                                            sizeof(state->buffer), 0, 0, 0);

            if (linux_result_is_error(result)) {
                linux_error_set(result);
                return FALSE;
            }
            state->position = 0;
            state->end = (u32)result;
            state->finished = (result == 0);
        }
    }
    return TRUE;
}

usize platform_directory_read_size(PlatformDirectory directory) {
    LinuxDirectory* state = (LinuxDirectory*)directory.handle;

    if (state == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    if (!linux_directory_next(state)) {
        return PLATFORM_SIZE_INVALID;
    }
    return state->finished ? 0 : linux_entry_name(state).size;
}

String platform_directory_read(Span destination, PlatformDirectory directory) {
    LinuxDirectory* state = (LinuxDirectory*)directory.handle;
    String name;

    if ((state == NULL) || (destination.data == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    if (!linux_directory_next(state)) {
        return string_make(NULL, 0);
    }
    if (state->finished) {
        return string_make((const char*)destination.data, 0);
    }
    name = linux_entry_name(state);
    if (name.size > destination.size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return string_make(NULL, 0);
    }
    memory_copy(destination.data, name.data, name.size);
    state->position += linux_entry_size(state);
    return string_make((const char*)destination.data, name.size);
}

bool32 platform_directory_close(PlatformDirectory directory) {
    LinuxDirectory* state = (LinuxDirectory*)directory.handle;
    iptr result;

    if (state == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_CLOSE, state->descriptor, 0, 0, 0, 0, 0);
    state->finished = TRUE;
    if (linux_result_is_error(result) && (result != -LINUX_ERROR_INTERRUPTED)) {
        error_code_set((result == -LINUX_ERROR_BAD_FILE) ? ERROR_CODE_ARGUMENT_INVALID : ERROR_CODE_SYSTEM_FAILED);
        return FALSE;
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * The process
 * ------------------------------------------------------------------------------------------ */

/* Reads the path of the executable into `text`, which has `PLATFORM_PATH_SIZE_MAX + 1` bytes.
 * Gives the number of bytes, or `PLATFORM_SIZE_INVALID` on failure. */
static usize linux_process_path_read(char* text) {
    iptr result = linux_system_call(LINUX_CALL_READ_LINK_AT, LINUX_DIRECTORY_WORK, (iptr) "/proc/self/exe", (iptr)text,
                                    PLATFORM_PATH_SIZE_MAX + 1, 0, 0);

    if (linux_result_is_error(result)) {
        error_code_set((result == -LINUX_ERROR_NAME_TOO_LONG) ? ERROR_CODE_PATH_TOO_LONG : ERROR_CODE_SYSTEM_FAILED);
        return PLATFORM_SIZE_INVALID;
    }

    /* The kernel cuts a path that does not fit, thus a full buffer shows a path that is too long. */
    if ((usize)result > PLATFORM_PATH_SIZE_MAX) {
        error_code_set(ERROR_CODE_PATH_TOO_LONG);
        return PLATFORM_SIZE_INVALID;
    }
    return (usize)result;
}

usize platform_process_path_get_size(void) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_process_path_read(text);
}

String platform_process_path_get(Span destination) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    usize size;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    size = linux_process_path_read(text);
    if (size == PLATFORM_SIZE_INVALID) {
        return string_make(NULL, 0);
    }
    if (size > destination.size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return string_make(NULL, 0);
    }
    memory_copy(destination.data, text, size);
    return string_make((const char*)destination.data, size);
}

/* Finds the value of an environment variable. Gives a `String` that has `NULL` data on failure. */
static String linux_variable_find(String name) {
    const char* const* entries;

    if ((name.data == NULL) || (name.size == 0) || (name.size > PLATFORM_PATH_SIZE_MAX)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    for (usize index = 0; index < name.size; index += 1) {
        if ((name.data[index] == '\0') || (name.data[index] == '=')) {
            error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            return string_make(NULL, 0);
        }
    }
    entries = (&environ != NULL) ? (const char* const*)environ : linuxEnvironment;
    if (entries != NULL) {
        for (const char* const* entry = entries; *entry != NULL; entry += 1) {
            String text = string_from_terminated(*entry);
            String key;
            String value;

            if (string_cut(text, STRING_LITERAL("="), &key, &value) && string_match(key, name)) {
                return value;
            }
        }
    }
    error_code_set(ERROR_CODE_VARIABLE_NOT_FOUND);
    return string_make(NULL, 0);
}

usize platform_environment_get_size(String name) {
    String value = linux_variable_find(name);

    return (value.data == NULL) ? PLATFORM_SIZE_INVALID : value.size;
}

String platform_environment_get(Span destination, String name) {
    String value;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    value = linux_variable_find(name);
    if (value.data == NULL) {
        return value;
    }
    if (value.size > destination.size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return string_make(NULL, 0);
    }
    memory_copy(destination.data, value.data, value.size);
    return string_make((const char*)destination.data, value.size);
}
