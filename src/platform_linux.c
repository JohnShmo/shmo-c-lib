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
#define LINUX_CALL_MAKE_DIRECTORY_AT 258
#define LINUX_CALL_UNLINK_AT 263
#define LINUX_CALL_READ_LINK_AT 267
#define LINUX_CALL_ACCESS_AT 269
#define LINUX_CALL_CLONE 56
#define LINUX_CALL_EXECUTE 59
#define LINUX_CALL_WAIT_ID 247
#define LINUX_CALL_PIPE 293
#define LINUX_CALL_DUPLICATE 292
#define LINUX_CALL_RENAME_AT 264
#define LINUX_CALL_WORKING_DIRECTORY 79
#define LINUX_CALL_CHANGE_DIRECTORY 80
#define LINUX_CALL_SIGNAL_ACTION 13
#define LINUX_CALL_POLL 271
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
#define LINUX_CALL_MAKE_DIRECTORY_AT 296
#define LINUX_CALL_UNLINK_AT 301
#define LINUX_CALL_READ_LINK_AT 305
#define LINUX_CALL_ACCESS_AT 307
#define LINUX_CALL_CLONE 120
#define LINUX_CALL_EXECUTE 11
#define LINUX_CALL_WAIT_ID 284
#define LINUX_CALL_PIPE 331
#define LINUX_CALL_DUPLICATE 330
#define LINUX_CALL_RENAME_AT 302
#define LINUX_CALL_WORKING_DIRECTORY 183
#define LINUX_CALL_CHANGE_DIRECTORY 12
#define LINUX_CALL_SIGNAL_ACTION 174
#define LINUX_CALL_POLL 309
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
#define LINUX_CALL_MAKE_DIRECTORY_AT 323
#define LINUX_CALL_UNLINK_AT 328
#define LINUX_CALL_READ_LINK_AT 332
#define LINUX_CALL_ACCESS_AT 334
#define LINUX_CALL_CLONE 120
#define LINUX_CALL_EXECUTE 11
#define LINUX_CALL_WAIT_ID 280
#define LINUX_CALL_PIPE 359
#define LINUX_CALL_DUPLICATE 358
#define LINUX_CALL_RENAME_AT 329
#define LINUX_CALL_WORKING_DIRECTORY 183
#define LINUX_CALL_CHANGE_DIRECTORY 12
#define LINUX_CALL_SIGNAL_ACTION 174
#define LINUX_CALL_POLL 336
#elif PLATFORM_ARCH_ARM64 || PLATFORM_ARCH_RISCV64 || PLATFORM_ARCH_RISCV32
#define LINUX_CALL_MAKE_DIRECTORY_AT 34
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
#define LINUX_CALL_CLONE 220
#define LINUX_CALL_EXECUTE 221
#define LINUX_CALL_WAIT_ID 95
#define LINUX_CALL_PIPE 59
#define LINUX_CALL_DUPLICATE 24
/* RISC-V has only the call with flags. The first five arguments are the same, and the flags are zero. */
#if PLATFORM_ARCH_ARM64
#define LINUX_CALL_RENAME_AT 38
#else
#define LINUX_CALL_RENAME_AT 276
#endif
#define LINUX_CALL_WORKING_DIRECTORY 17
#define LINUX_CALL_CHANGE_DIRECTORY 49
#define LINUX_CALL_SIGNAL_ACTION 134
/* The 32-bit RISC-V processor has only the call with a 64-bit time. */
#if PLATFORM_ARCH_RISCV32
#define LINUX_CALL_POLL 414
#else
#define LINUX_CALL_POLL 73
#endif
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

/* The access rights of a new directory, before the mask of the process. */
#define LINUX_DIRECTORY_RIGHTS 0777

/* The value of a directory argument that selects the working directory. */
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
#define LINUX_ERROR_EXISTS 17
#define LINUX_ERROR_NOT_DIRECTORY 20
#define LINUX_ERROR_IS_DIRECTORY 21
#define LINUX_ERROR_INVALID 22
#define LINUX_ERROR_FILE_TOO_LARGE 27
#define LINUX_ERROR_NO_SPACE 28
#define LINUX_ERROR_SEEK_PIPE 29
#define LINUX_ERROR_READ_ONLY 30
#define LINUX_ERROR_RANGE 34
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

static bool32 linux_result_is_error(iptr result);

/* ---------------------------------------------------------------------------------------------
 * Process
 * ------------------------------------------------------------------------------------------ */

/* The memory for the list of arguments. The bytes of the arguments stay on the first stack. */
static string linux_argument_storage[PLATFORM_ARGUMENT_COUNT_MAX];

/* The environment of the process: C strings of the form `NAME=value` on the first stack, with a
 * null pointer after the last. `platform_process_run` sets it. A shared library that has a copy of
 * this code has no such start: refer to `linux_environment_open`. */
static const char* const* linux_environment = NULL;

/* The environment of the C library. It exists only in a process that uses the C library. Then
 * the start code of the C library runs, and not `platform_process_run`. The C library also
 * changes it when the program sets a variable. */
extern COMPILER_WEAK char** environ;

/* ---------------------------------------------------------------------------------------------
 * Thread-local objects of a program that the dynamic loader does not start
 * ------------------------------------------------------------------------------------------ */

/* The types of the entries of the auxiliary vector after the environment on the first stack. */
#define LINUX_AUXILIARY_END 0
#define LINUX_AUXILIARY_PROGRAM_HEADERS 3
#define LINUX_AUXILIARY_PROGRAM_HEADER_SIZE 4
#define LINUX_AUXILIARY_PROGRAM_HEADER_COUNT 5

/* The types of the program headers of an executable. */
#define LINUX_SEGMENT_INTERPRETER 3
#define LINUX_SEGMENT_PROGRAM_HEADERS 6
#define LINUX_SEGMENT_THREAD_STORAGE 7

/* The exit status of a program whose thread-local block the platform layer cannot make. */
#define LINUX_EXIT_THREAD_STORAGE_FAILED 127

/* A program header of an executable. A 32-bit processor has a different layout. */
#if PLATFORM_POINTER_BITS == 64
typedef struct linux_program_header {
    u32 type;
    u32 flags;
    u64 offset;
    u64 address;
    u64 physical_address;
    u64 file_size;
    u64 memory_size;
    u64 alignment;
} linux_program_header;
#else
typedef struct linux_program_header {
    u32 type;
    u32 offset;
    u32 address;
    u32 physical_address;
    u32 file_size;
    u32 memory_size;
    u32 flags;
    u32 alignment;
} linux_program_header;
#endif

/*
 * The layout of the thread-local block. On x86, the block is below the thread pointer, and the
 * thread pointer points to a word that holds its own address. On the other processors, the block
 * is above the thread pointer, after a control block of a fixed size.
 */
#if PLATFORM_ARCH_X64 || PLATFORM_ARCH_X86
#define LINUX_THREAD_BLOCK_BELOW 1
#define LINUX_THREAD_CONTROL_SIZE (2u * sizeof(void*))
#elif PLATFORM_ARCH_ARM64
#define LINUX_THREAD_BLOCK_BELOW 0
#define LINUX_THREAD_CONTROL_SIZE 16u
#elif PLATFORM_ARCH_ARM32
#define LINUX_THREAD_BLOCK_BELOW 0
#define LINUX_THREAD_CONTROL_SIZE 8u
#else
#define LINUX_THREAD_BLOCK_BELOW 0
#define LINUX_THREAD_CONTROL_SIZE 0u
#endif

#if PLATFORM_ARCH_X64
/* The call `arch_prctl` and its operation that sets the base of the segment in fs. */
#define LINUX_CALL_ARCHITECTURE_CONTROL 158
#define LINUX_ARCHITECTURE_SET_FS 0x1002
#elif PLATFORM_ARCH_X86
/* The call `set_thread_area`, and the flags of its segment: 32-bit, a limit in pages, usable. */
#define LINUX_CALL_THREAD_AREA_SET 243
#define LINUX_THREAD_AREA_FLAGS 0x51u
#define LINUX_THREAD_AREA_LIMIT 0xFFFFFu

/* The description of a segment that `set_thread_area` reads. */
typedef struct LinuxSegment {
    u32 entry;
    u32 base;
    u32 limit;
    u32 flags;
} LinuxSegment;

/* Loads a segment selector into gs. platform_linux_x86.S defines it. */
void linux_set_thread_selector(u32 selector);
#elif PLATFORM_ARCH_ARM32
/* The private call of ARM that sets the thread pointer. */
#define LINUX_CALL_THREAD_POINTER_SET 0x0F0005
#else
/* Writes the thread pointer register. The assembly file of the processor defines it. */
void linux_write_thread_pointer(uptr pointer);
#endif

static uptr linux_align_up(uptr value, uptr alignment) { return (value + alignment - 1u) & ~(alignment - 1u); }

/* Sets the thread pointer of the thread. Gives FALSE on failure. */
static bool32 linux_set_thread_pointer(uptr pointer) {
#if PLATFORM_ARCH_X64
    return !linux_result_is_error(
        linux_system_call(LINUX_CALL_ARCHITECTURE_CONTROL, LINUX_ARCHITECTURE_SET_FS, (iptr)pointer, 0, 0, 0, 0));
#elif PLATFORM_ARCH_X86
    LinuxSegment segment;

    segment.entry = U32_MAX;
    segment.base = (u32)pointer;
    segment.limit = LINUX_THREAD_AREA_LIMIT;
    segment.flags = LINUX_THREAD_AREA_FLAGS;
    if (linux_result_is_error(linux_system_call(LINUX_CALL_THREAD_AREA_SET, (iptr)&segment, 0, 0, 0, 0, 0))) {
        return FALSE;
    }
    /* The selector names the entry of the table, and the privilege level 3 of a program. */
    linux_set_thread_selector((segment.entry << 3) | 3u);
    return TRUE;
#elif PLATFORM_ARCH_ARM32
    return !linux_result_is_error(linux_system_call(LINUX_CALL_THREAD_POINTER_SET, (iptr)pointer, 0, 0, 0, 0, 0));
#else
    linux_write_thread_pointer(pointer);
    return TRUE;
#endif
}

/*
 * Makes the thread-local block of the first thread, if the dynamic loader did not make it. The
 * dynamic loader starts each program that has an interpreter. A program that links only static
 * libraries has none, and the kernel starts it directly. The function then finds the segment of
 * the thread-local objects, makes the block, copies the initial values, and sets the thread
 * pointer. It does not use a thread-local object, thus it does not set the error code.
 *
 * @param environment The pointers to the environment variables on the first stack. The
 *        auxiliary vector follows the null pointer after them.
 * @return FALSE if the block is necessary and the function cannot make it.
 */
static bool32 linux_start_thread_storage(const char* const* environment) {
    const uptr* auxiliary;
    const linux_program_header* headers = NULL;
    const linux_program_header* storage = NULL;
    uptr header_size = 0;
    uptr header_count = 0;
    uptr bias = 0;
    uptr segment_alignment;
    uptr alignment;
    uptr size;
    uptr base;
    uptr pointer;
    uptr start;
    iptr result;

    while (*environment != NULL) {
        environment += 1;
    }
    for (auxiliary = (const uptr*)(environment + 1); auxiliary[0] != LINUX_AUXILIARY_END; auxiliary += 2) {
        if (auxiliary[0] == LINUX_AUXILIARY_PROGRAM_HEADERS) {
            headers = (const linux_program_header*)auxiliary[1];
        } else if (auxiliary[0] == LINUX_AUXILIARY_PROGRAM_HEADER_SIZE) {
            header_size = auxiliary[1];
        } else if (auxiliary[0] == LINUX_AUXILIARY_PROGRAM_HEADER_COUNT) {
            header_count = auxiliary[1];
        }
    }
    if ((headers == NULL) || (header_size != sizeof(linux_program_header))) {
        return TRUE;
    }
    for (uptr index = 0; index < header_count; index += 1) {
        const linux_program_header* header = &headers[index];

        if (header->type == LINUX_SEGMENT_INTERPRETER) {
            return TRUE;
        }
        if (header->type == LINUX_SEGMENT_PROGRAM_HEADERS) {
            bias = (uptr)headers - (uptr)header->address;
        } else if (header->type == LINUX_SEGMENT_THREAD_STORAGE) {
            storage = header;
        }
    }
    if ((storage == NULL) || (storage->memory_size == 0)) {
        return TRUE;
    }

    segment_alignment = (storage->alignment > 1u) ? (uptr)storage->alignment : 1u;
    if ((segment_alignment & (segment_alignment - 1u)) != 0) {
        return FALSE;
    }
    /* The thread pointer has the alignment of the segment, and that of a pointer at least. */
    alignment = (segment_alignment > sizeof(void*)) ? segment_alignment : sizeof(void*);
    /* The block, the control block, and room to align the two. */
    size = linux_align_up((uptr)storage->memory_size, alignment) +
           linux_align_up(LINUX_THREAD_CONTROL_SIZE, alignment) + alignment;
    result =
        linux_system_call(LINUX_CALL_MEMORY_MAP, 0, (iptr)size, LINUX_MAP_READ_WRITE, LINUX_MAP_PRIVATE_NO_FILE, -1, 0);
    if (linux_result_is_error(result)) {
        return FALSE;
    }
    base = linux_align_up((uptr)result, alignment);
#if LINUX_THREAD_BLOCK_BELOW
    /* The linker puts the block below the thread pointer, at a multiple of the alignment of the segment itself. */
    pointer = base + linux_align_up((uptr)storage->memory_size, alignment);
    start = pointer - linux_align_up((uptr)storage->memory_size, segment_alignment);
    *(uptr*)pointer = pointer;
#else
    pointer = base;
    start = pointer + linux_align_up(LINUX_THREAD_CONTROL_SIZE, alignment);
#endif
    /* The memory map gives zero bytes. Thus only the initial values need a copy. */
    memory_copy((void*)start, (const void*)((uptr)storage->address + bias), (usize)storage->file_size);
    return linux_set_thread_pointer(pointer);
}

/* The kernel puts the number of arguments at the start of the first stack. A pointer to each
 * argument follows, and then a null pointer. The pointers to the environment variables come
 * after it. */
void platform_process_run(platform_main_function function, const void* stack) {
    const uptr* words = (const uptr*)stack;
    usize count;
    const char* const* texts;
    string_list arguments;

    ASSERT_ALWAYS((function != NULL) && (words != NULL));
    count = (usize)words[0];
    texts = (const char* const*)(words + 1);
    linux_environment = texts + count + 1;
    /* The code reads no thread-local object before the block exists. */
    if (!linux_start_thread_storage(linux_environment)) {
        platform_process_exit(LINUX_EXIT_THREAD_STORAGE_FAILED);
    }
    if (count > PLATFORM_ARGUMENT_COUNT_MAX) {
        error_code_set(ERROR_CODE_ARGUMENTS_TOO_MANY);
        arguments = string_list_make(NULL, 0);
    } else {
        arguments = string_list_from_terminated(SPAN_FROM_ARRAY(linux_argument_storage), texts, count);
    }
    platform_process_exit(function(arguments));
}

void platform_process_exit(i32 exit_code) {
    linux_system_call(LINUX_CALL_EXIT_GROUP, exit_code, 0, 0, 0, 0, 0);
    UNREACHABLE();
}

/* The signals that the terminal sends for Ctrl+C and for Ctrl+\. */
#define LINUX_SIGNAL_INTERRUPT 2
#define LINUX_SIGNAL_QUIT 3

/* The value of the first member of an action: the process ignores the signal. */
#define LINUX_SIGNAL_IGNORE 1

/* The number of bytes in a set of signals. */
#define LINUX_SIGNAL_SET_SIZE 8

/* The number of words that hold the action of a signal on each processor. The function is the first word. The sequence
 * of the other members is different, and each of them is zero here. */
#define LINUX_SIGNAL_ACTION_WORDS 8

bool32 platform_process_ignore_interrupts(void) {
    static const iptr SIGNALS[] = {LINUX_SIGNAL_INTERRUPT, LINUX_SIGNAL_QUIT};
    const iptr ACTION[LINUX_SIGNAL_ACTION_WORDS] = {LINUX_SIGNAL_IGNORE};

    for (usize index = 0; index < ARRAY_COUNT(SIGNALS); index += 1) {
        if (linux_result_is_error(linux_system_call(LINUX_CALL_SIGNAL_ACTION, SIGNALS[index], (iptr)ACTION, 0,
                                                    LINUX_SIGNAL_SET_SIZE, 0, 0))) {
            error_code_set(ERROR_CODE_SYSTEM_FAILED);
            return FALSE;
        }
    }
    return TRUE;
}

/* ---------------------------------------------------------------------------------------------
 * Paths and errors
 * ------------------------------------------------------------------------------------------ */

/* Tells if the result of a system call is an error. */
static bool32 linux_result_is_error(iptr result) { return (result < 0) && (result >= LINUX_ERROR_FIRST); }

/* Sets the error code that agrees with the error of a system call. */
static void linux_set_error(iptr result) {
    error_code code;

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
        case LINUX_ERROR_EXISTS:
            code = ERROR_CODE_PATH_EXISTS;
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
static bool32 linux_path_convert(char* text, string path) {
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

/* Opens a path in an open directory. Starts the call again after an interruption. Gives the file descriptor, or the
 * error of the kernel. */
static iptr linux_open_in(iptr directory, const char* text, iptr flags) {
    iptr result;

    do {
        result = linux_system_call(LINUX_CALL_OPEN_AT, directory, (iptr)text,
                                   flags | LINUX_OPEN_CLOSE_ON_EXEC | LINUX_OPEN_LARGE_FILE, LINUX_FILE_RIGHTS, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    return result;
}

/* Opens a path that `linux_path_convert` made, from the working directory. */
static iptr linux_open(const char* text, iptr flags) { return linux_open_in(LINUX_DIRECTORY_WORK, text, flags); }

static void linux_close(iptr descriptor) { linux_system_call(LINUX_CALL_CLOSE, descriptor, 0, 0, 0, 0, 0); }

/* Tells if a path in an open directory is a directory or a different thing. The path goes through a link. */
static platform_path_kind linux_directory_test(iptr directory, const char* text) {
    /* The kernel examines the flag for a directory before the access rights. Thus a directory
     * that the process cannot read gives the access error, and not the directory error. */
    iptr result = linux_open_in(directory, text, LINUX_OPEN_READ | LINUX_OPEN_DIRECTORY);

    if ((result == -LINUX_ERROR_ACCESS) || (result == -LINUX_ERROR_PERMISSION)) {
        return PLATFORM_PATH_KIND_DIRECTORY;
    }
    if (result == -LINUX_ERROR_NOT_DIRECTORY) {
        return PLATFORM_PATH_KIND_FILE;
    }
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    linux_close(result);
    return PLATFORM_PATH_KIND_DIRECTORY;
}

/* Gives the kind of a path that `linux_path_convert` made. The code needs no `stat` struct,
 * because its layout is different for each processor. */
static platform_path_kind linux_path_kind(const char* text) {
    iptr result = linux_system_call(LINUX_CALL_ACCESS_AT, LINUX_DIRECTORY_WORK, (iptr)text, 0, 0, 0, 0);

    if ((result == -LINUX_ERROR_NO_ENTRY) || (result == -LINUX_ERROR_NOT_DIRECTORY)) {
        return PLATFORM_PATH_KIND_NONE;
    }
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    return linux_directory_test(LINUX_DIRECTORY_WORK, text);
}

/* ---------------------------------------------------------------------------------------------
 * Files
 *
 * The handle of a file is the file descriptor plus 1. Thus the descriptor 0 has a handle that
 * is not `NULL`.
 * ------------------------------------------------------------------------------------------ */

static io_file linux_make_file(iptr descriptor) {
    io_file file;

    file.handle = (void*)(uptr)(descriptor + 1);
    return file;
}

static iptr linux_file_descriptor(io_file file) { return (iptr)(uptr)file.handle - 1; }

/* The number of bytes for the probe that finds a directory. One entry of a directory has more bytes. */
#define LINUX_PROBE_SIZE 64

io_file io_open(string path, io_file_mode mode) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    iptr flags;
    iptr result;

    if (!linux_path_convert(text, path)) {
        return linux_make_file(-1);
    }
    if (mode == IO_FILE_MODE_READ) {
        flags = LINUX_OPEN_READ;
    } else if (mode == IO_FILE_MODE_WRITE) {
        flags = LINUX_OPEN_WRITE | LINUX_OPEN_CREATE | LINUX_OPEN_TRUNCATE;
    } else {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return linux_make_file(-1);
    }

    result = linux_open(text, flags);
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return linux_make_file(-1);
    }

    /* The kernel opens a directory for a read. A directory gives entries to the probe, and each
     * other file gives the directory error. */
    if (mode == IO_FILE_MODE_READ) {
        u64 probe[LINUX_PROBE_SIZE / sizeof(u64)];
        iptr entries = linux_system_call(LINUX_CALL_DIRECTORY_ENTRIES, result, (iptr)probe, sizeof(probe), 0, 0, 0);

        if (entries != -LINUX_ERROR_NOT_DIRECTORY) {
            linux_close(result);
            error_code_set(ERROR_CODE_FILE_IS_DIRECTORY);
            return linux_make_file(-1);
        }
    }
    return linux_make_file(result);
}

bool32 io_close(io_file file) {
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
    if (result == -LINUX_ERROR_INVALID) {
        /* The base and the offset are correct. Thus the file has no end that the kernel knows, as some files of /proc.
         */
        error_code_set(ERROR_CODE_FILE_SIZE_UNKNOWN);
        return FALSE;
    }
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return FALSE;
    }
    return TRUE;
}

usize io_read_size(io_file file) {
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

string io_read(span destination, io_file file) {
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

/* The `pollfd` struct of the kernel. */
typedef struct linux_poll_file {
    i32 descriptor;
    i16 events;
    i16 results;
} linux_poll_file;

#define LINUX_POLL_READ 0x001
#define LINUX_POLL_DESCRIPTOR_INVALID 0x020

/* A number of the time of `ppoll`: the seconds, and then the nanoseconds. A 32-bit processor with the older call has
 * 32-bit numbers. */
#if (PLATFORM_POINTER_BITS == 32) && !PLATFORM_ARCH_RISCV32
typedef i32 linux_poll_number;
#else
typedef i64 linux_poll_number;
#endif

bool32 io_is_ready(io_file file) { return io_wait_ready(file, 0); }

bool32 io_wait_ready(io_file file, u32 milliseconds) {
    linux_poll_file entry;
    /* The kernel writes the rest of the time here. Thus a call that a signal stopped goes on with it. */
    linux_poll_number time[2];
    iptr result;

    if (file.handle == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    entry.descriptor = (i32)linux_file_descriptor(file);
    entry.events = LINUX_POLL_READ;
    time[0] = (linux_poll_number)(milliseconds / 1000);
    time[1] = (linux_poll_number)(milliseconds % 1000) * 1000000;
    do {
        entry.results = 0;
        result = linux_system_call(LINUX_CALL_POLL, (iptr)&entry, 1, (iptr)time, 0, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    if (linux_result_is_error(result)) {
        return TRUE;
    }
    if ((entry.results & LINUX_POLL_DESCRIPTOR_INVALID) != 0) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    return entry.results != 0;
}

bool32 io_write(io_file file, string bytes) {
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

bool32 io_remove(string path) {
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
            linux_set_error(result);
        }
        return FALSE;
    }
    return TRUE;
}

bool32 io_rename(string path, string new_path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    char new_text[PLATFORM_PATH_SIZE_MAX + 1];
    iptr result;

    if (!linux_path_convert(text, path) || !linux_path_convert(new_text, new_path)) {
        return FALSE;
    }
    if ((linux_path_kind(text) == PLATFORM_PATH_KIND_DIRECTORY) ||
        (linux_path_kind(new_text) == PLATFORM_PATH_KIND_DIRECTORY)) {
        error_code_set(ERROR_CODE_FILE_IS_DIRECTORY);
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_RENAME_AT, LINUX_DIRECTORY_WORK, (iptr)text, LINUX_DIRECTORY_WORK,
                               (iptr)new_text, 0, 0);
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return FALSE;
    }
    return TRUE;
}

bool32 io_open_pipe(io_file* reader, io_file* writer) {
    i32 pipe[2] = {-1, -1};
    bool32 success = FALSE;

    if ((reader == NULL) || (writer == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
    } else if (linux_result_is_error(
                   linux_system_call(LINUX_CALL_PIPE, (iptr)pipe, LINUX_OPEN_CLOSE_ON_EXEC, 0, 0, 0, 0))) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
    } else {
        success = TRUE;
    }
    if (reader != NULL) {
        *reader = linux_make_file(pipe[0]);
    }
    if (writer != NULL) {
        *writer = linux_make_file(pipe[1]);
    }
    return success;
}

/* ---------------------------------------------------------------------------------------------
 * Standard streams
 * ------------------------------------------------------------------------------------------ */

io_file io_get_stream(io_stream stream) {
    if (stream == IO_STREAM_INPUT) {
        return linux_make_file(0);
    }
    if (stream == IO_STREAM_OUTPUT) {
        return linux_make_file(1);
    }
    if (stream == IO_STREAM_ERROR) {
        return linux_make_file(2);
    }
    error_code_set(ERROR_CODE_ARGUMENT_INVALID);
    return linux_make_file(-1);
}

/* ---------------------------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------------------------ */

/* The kernel rounds the size up to a page. A size that is near the limit of a `usize` then
 * becomes zero, thus the function refuses such a size before the call. */
#define LINUX_MEMORY_SIZE_MAX (USIZE_MAX - 0xFFFFu)

/* Maps private memory that has no file, with the access rights of its pages. */
static span linux_map_memory(usize size, iptr protection) {
    iptr result;

    if (size == 0) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return memory_make_span(NULL, 0);
    }
    if (size > LINUX_MEMORY_SIZE_MAX) {
        error_code_set(ERROR_CODE_MEMORY_UNAVAILABLE);
        return memory_make_span(NULL, 0);
    }
    result = linux_system_call(LINUX_CALL_MEMORY_MAP, 0, (iptr)size, protection, LINUX_MAP_PRIVATE_NO_FILE, -1, 0);
    if (linux_result_is_error(result)) {
        error_code_set((result == -LINUX_ERROR_NO_MEMORY) || (result == -LINUX_ERROR_INVALID)
                           ? ERROR_CODE_MEMORY_UNAVAILABLE
                           : ERROR_CODE_SYSTEM_FAILED);
        return memory_make_span(NULL, 0);
    }
    return memory_make_span((void*)result, size);
}

span platform_allocate_memory(usize size) { return linux_map_memory(size, LINUX_MAP_READ_WRITE); }

span platform_reserve_memory(usize size) { return linux_map_memory(size, LINUX_MAP_NO_ACCESS); }

bool32 platform_memory_commit(span block, usize size) {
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

bool32 platform_memory_release(span block) {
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
#define LINUX_ENTRY_TYPE_OFFSET 18
#define LINUX_ENTRY_NAME_OFFSET 19

/* The types of an entry. Each other type is a thing that is not a directory, such as a pipe. */
#define LINUX_ENTRY_TYPE_UNKNOWN 0
#define LINUX_ENTRY_TYPE_DIRECTORY 4
#define LINUX_ENTRY_TYPE_LINK 10

/* The state of an open directory. The buffer holds the entries of the last call. */
typedef struct linux_directory {
    iptr descriptor;
    u32 position;
    u32 end;
    bool32 finished;
    uptr buffer[LINUX_DIRECTORY_BUFFER_SIZE / sizeof(uptr)];
} linux_directory;

platform_path_kind platform_get_path_kind(string path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (!linux_path_convert(text, path)) {
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    return linux_path_kind(text);
}

/* Copies text into memory from an arena. `size` can be `PLATFORM_SIZE_INVALID`, the result of a function that failed.
 */
static string linux_write_text_in_arena(arena* memory, const char* text, usize size) {
    char* output = (size != PLATFORM_SIZE_INVALID) ? (char*)arena_allocate_uninitialized(memory, size, 1) : NULL;

    if (output == NULL) {
        return string_make(NULL, 0);
    }
    if (size > 0) {
        memory_copy(output, text, size);
    }
    return string_make(output, size);
}

bool32 platform_make_directory(string path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    iptr result;

    if (!linux_path_convert(text, path)) {
        return FALSE;
    }
    result = linux_system_call(LINUX_CALL_MAKE_DIRECTORY_AT, LINUX_DIRECTORY_WORK, (iptr)text, LINUX_DIRECTORY_RIGHTS,
                               0, 0, 0);
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return FALSE;
    }
    return TRUE;
}

usize platform_open_directory_size(string path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (!linux_path_convert(text, path)) {
        return PLATFORM_SIZE_INVALID;
    }
    return sizeof(linux_directory);
}

static platform_directory linux_make_directory(linux_directory* state) {
    platform_directory directory;

    directory.handle = state;
    return directory;
}

/* Opens the directory of a path with a terminator, and prepares its state. Gives FALSE with the error code on failure.
 */
static bool32 linux_directory_open(linux_directory* state, const char* text) {
    iptr result = linux_open(text, LINUX_OPEN_READ | LINUX_OPEN_DIRECTORY);

    if (result == -LINUX_ERROR_NOT_DIRECTORY) {
        /* The error is the same for a file and for a path below a file. */
        platform_path_kind kind = linux_path_kind(text);

        if (kind != PLATFORM_PATH_KIND_UNKNOWN) {
            error_code_set((kind == PLATFORM_PATH_KIND_FILE) ? ERROR_CODE_PATH_NOT_DIRECTORY
                                                             : ERROR_CODE_FILE_NOT_FOUND);
        }
        return FALSE;
    }
    if (linux_result_is_error(result)) {
        linux_set_error(result);
        return FALSE;
    }
    state->descriptor = result;
    state->position = 0;
    state->end = 0;
    state->finished = FALSE;
    return TRUE;
}

platform_directory platform_open_directory(span destination, string path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    linux_directory* state;

    if (!linux_path_convert(text, path)) {
        return linux_make_directory(NULL);
    }
    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return linux_make_directory(NULL);
    }
    if (destination.size < sizeof(linux_directory)) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return linux_make_directory(NULL);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(linux_directory)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return linux_make_directory(NULL);
    }
    state = (linux_directory*)destination.data;
    return linux_make_directory(linux_directory_open(state, text) ? state : NULL);
}

platform_directory platform_open_directory_in_arena(arena* memory, string path) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    linux_directory* state;
    usize mark;

    if (!linux_path_convert(text, path)) {
        return linux_make_directory(NULL);
    }
    if (memory == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return linux_make_directory(NULL);
    }
    mark = arena_get_mark(memory);
    state = (linux_directory*)arena_allocate_uninitialized(memory, sizeof(linux_directory),
                                                           COMPILER_ALIGN_OF(linux_directory));
    if ((state != NULL) && !linux_directory_open(state, text)) {
        arena_reset(memory, mark);
        state = NULL;
    }
    return linux_make_directory(state);
}

/* Gives the size of the entry at the position of the buffer. */
static u16 linux_entry_size(const linux_directory* state) {
    u16 size;

    memory_copy(&size, (const u8*)state->buffer + state->position + LINUX_ENTRY_SIZE_OFFSET, sizeof(size));
    return size;
}

/* Gives the name of the entry at the position of the buffer. */
static string linux_entry_name(const linux_directory* state) {
    return string_from_terminated((const char*)state->buffer + state->position + LINUX_ENTRY_NAME_OFFSET);
}

/* Moves the position to the next entry that is not `.` or `..`, and gets more entries from the
 * kernel when the buffer has no more. Gives FALSE and sets the error code on failure. */
static bool32 linux_directory_next(linux_directory* state) {
    while (!state->finished) {
        if (state->position < state->end) {
            string name = linux_entry_name(state);

            if (!string_match(name, STRING_LITERAL(".")) && !string_match(name, STRING_LITERAL(".."))) {
                return TRUE;
            }
            state->position += linux_entry_size(state);
        } else {
            iptr result = linux_system_call(LINUX_CALL_DIRECTORY_ENTRIES, state->descriptor, (iptr)state->buffer,
                                            sizeof(state->buffer), 0, 0, 0);

            if (linux_result_is_error(result)) {
                linux_set_error(result);
                return FALSE;
            }
            state->position = 0;
            state->end = (u32)result;
            state->finished = (result == 0);
        }
    }
    return TRUE;
}

usize platform_directory_read_size(platform_directory directory) {
    linux_directory* state = (linux_directory*)directory.handle;

    if (state == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    if (!linux_directory_next(state)) {
        return PLATFORM_SIZE_INVALID;
    }
    return state->finished ? 0 : linux_entry_name(state).size;
}

/* Gives the kind of an entry whose file system does not know its type. The path does not go through a link. */
static platform_path_kind linux_entry_find_kind(iptr directory, const char* name) {
    char target[1];
    iptr result = linux_system_call(LINUX_CALL_READ_LINK_AT, directory, (iptr)name, (iptr)target, sizeof(target), 0, 0);

    if (!linux_result_is_error(result)) {
        return PLATFORM_PATH_KIND_LINK;
    }
    /* The kernel gives the error of an argument for each thing that is not a link. */
    if (result != -LINUX_ERROR_INVALID) {
        linux_set_error(result);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    return linux_directory_test(directory, name);
}

platform_path_kind platform_directory_read_kind(platform_directory directory) {
    linux_directory* state = (linux_directory*)directory.handle;

    if (state == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    if (!linux_directory_next(state)) {
        return PLATFORM_PATH_KIND_UNKNOWN;
    }
    if (state->finished) {
        return PLATFORM_PATH_KIND_NONE;
    }
    switch (((const u8*)state->buffer)[state->position + LINUX_ENTRY_TYPE_OFFSET]) {
        case LINUX_ENTRY_TYPE_UNKNOWN:
            return linux_entry_find_kind(state->descriptor, linux_entry_name(state).data);
        case LINUX_ENTRY_TYPE_DIRECTORY:
            return PLATFORM_PATH_KIND_DIRECTORY;
        case LINUX_ENTRY_TYPE_LINK:
            return PLATFORM_PATH_KIND_LINK;
        default:
            return PLATFORM_PATH_KIND_FILE;
    }
}

string platform_directory_read(span destination, platform_directory directory) {
    linux_directory* state = (linux_directory*)directory.handle;
    string name;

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

string platform_directory_read_in_arena(arena* memory, platform_directory directory) {
    linux_directory* state = (linux_directory*)directory.handle;
    usize size = platform_directory_read_size(directory);
    string name;

    if ((state == NULL) || (size == PLATFORM_SIZE_INVALID)) {
        return string_make(NULL, 0);
    }
    if (state->finished) {
        return linux_write_text_in_arena(memory, "", 0);
    }
    name = linux_write_text_in_arena(memory, linux_entry_name(state).data, size);
    if (name.data != NULL) {
        state->position += linux_entry_size(state);
    }
    return name;
}

bool32 platform_directory_close(platform_directory directory) {
    linux_directory* state = (linux_directory*)directory.handle;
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

/* The number of bytes of `/proc/self/status` that hold the line `TracerPid`. The lines before it have fewer than 256
 * bytes, because the kernel gives the name of the process 64 bytes or fewer. */
#define LINUX_STATUS_SIZE 1024

/* The line gives the process that traces this one, or 0. The kernel writes a line end in the name of the process as two
 * characters, `\` and `n`. Thus no name of a process can contain the line. */
bool32 platform_process_has_debugger(void) {
    static const char LABEL[] = "\nTracerPid:\t";
    char text[LINUX_STATUS_SIZE];
    string label = string_make(LABEL, sizeof(LABEL) - 1);
    iptr descriptor = linux_open("/proc/self/status", LINUX_OPEN_READ);
    iptr result;

    if (linux_result_is_error(descriptor)) {
        return FALSE;
    }
    do {
        result = linux_system_call(LINUX_CALL_READ, descriptor, (iptr)text, (iptr)sizeof(text), 0, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    linux_close(descriptor);
    if (linux_result_is_error(result)) {
        return FALSE;
    }
    for (usize start = 0; (start + label.size) < (usize)result; start += 1) {
        if (memory_compare(text + start, label.data, label.size) == 0) {
            return text[start + label.size] != '0';
        }
    }
    return FALSE;
}

/* Reads the path of the executable into `text`, which has `PLATFORM_PATH_SIZE_MAX + 1` bytes.
 * Gives the number of bytes, or `PLATFORM_SIZE_INVALID` on failure. */
static usize linux_read_process_path(char* text) {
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

/* Reads the path of the working directory into `text`, which has `PLATFORM_PATH_SIZE_MAX + 1` bytes.
 * Gives the number of bytes, or `PLATFORM_SIZE_INVALID` on failure. */
static usize linux_read_working_directory(char* text) {
    iptr result = linux_system_call(LINUX_CALL_WORKING_DIRECTORY, (iptr)text, PLATFORM_PATH_SIZE_MAX + 1, 0, 0, 0, 0);

    if (linux_result_is_error(result)) {
        if ((result == -LINUX_ERROR_RANGE) || (result == -LINUX_ERROR_NAME_TOO_LONG)) {
            error_code_set(ERROR_CODE_PATH_TOO_LONG);
        } else {
            error_code_set((result == -LINUX_ERROR_NO_ENTRY) ? ERROR_CODE_FILE_NOT_FOUND : ERROR_CODE_SYSTEM_FAILED);
        }
        return PLATFORM_SIZE_INVALID;
    }
    /* The text starts with `(unreachable)` if the directory is not below the root directory of the process. */
    if ((result < 2) || (text[0] != '/')) {
        error_code_set(ERROR_CODE_FILE_NOT_FOUND);
        return PLATFORM_SIZE_INVALID;
    }
    return (usize)result - 1;
}

/* Copies a text into a destination. `size` is `PLATFORM_SIZE_INVALID` if the function that made the text failed. Gives
 * the result, or `NULL` data on failure. */
static string linux_write_text(span destination, const char* text, usize size) {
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

usize platform_get_process_path_size(void) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_read_process_path(text);
}

string platform_get_process_path(span destination) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    return linux_write_text(destination, text, linux_read_process_path(text));
}

string platform_get_process_path_in_arena(arena* memory) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_write_text_in_arena(memory, text, linux_read_process_path(text));
}

usize platform_get_working_directory_size(void) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_read_working_directory(text);
}

string platform_get_working_directory(span destination) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    return linux_write_text(destination, text, linux_read_working_directory(text));
}

string platform_get_working_directory_in_arena(arena* memory) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_write_text_in_arena(memory, text, linux_read_working_directory(text));
}

/* The file in which the kernel gives the environment that the process got at its start. Each variable has a null byte
 * after it. */
static const char LINUX_ENVIRONMENT_PATH[] = "/proc/self/environ";

/* The first size of the memory for the text of that file. */
#define LINUX_ENVIRONMENT_SIZE 65536u

/* The environment of the process: `count` entries. `block` is the memory of a text that the code read for it. */
typedef struct linux_variables {
    const char* const* entries;
    usize count;
    span block;
} linux_variables;

/* Gives the number of variables in an environment. */
static usize linux_environment_count(const char* const* entries) {
    usize count = 0;

    while ((entries != NULL) && (entries[count] != NULL)) {
        count += 1;
    }
    return count;
}

/* Maps memory for the environment, and sets no error code. Gives a span that has `NULL` data on failure. */
static span linux_environment_map(usize size) {
    iptr result =
        linux_system_call(LINUX_CALL_MEMORY_MAP, 0, (iptr)size, LINUX_MAP_READ_WRITE, LINUX_MAP_PRIVATE_NO_FILE, -1, 0);

    return linux_result_is_error(result) ? memory_make_span(NULL, 0) : memory_make_span((void*)result, size);
}

static void linux_environment_unmap(span block) {
    if (block.data != NULL) {
        linux_system_call(LINUX_CALL_MEMORY_UNMAP, (iptr)block.data, (iptr)block.size, 0, 0, 0, 0);
    }
}

/* Reads the file of the environment into new memory, with a null byte after its text. Gives the size of the text, or 0
 * for no text and on failure. The block then has `NULL` data. */
static usize linux_environment_read(span* block) {
    iptr descriptor = linux_open(LINUX_ENVIRONMENT_PATH, LINUX_OPEN_READ);
    usize size = 0;

    *block = memory_make_span(NULL, 0);
    if (linux_result_is_error(descriptor)) {
        return 0;
    }
    *block = linux_environment_map(LINUX_ENVIRONMENT_SIZE);
    while (block->data != NULL) {
        /* The last byte stays zero: a text without a null byte at its end then has one. */
        iptr result = linux_system_call(LINUX_CALL_READ, descriptor, (iptr)block->data + (iptr)size,
                                        (iptr)(block->size - size - 1u), 0, 0, 0);

        if (result > 0) {
            size += (usize)result;
        } else if (result != -LINUX_ERROR_INTERRUPTED) {
            size = (result == 0) ? size : 0u;
            break;
        }
        if (size == (block->size - 1u)) {
            span larger = linux_environment_map(block->size * 2u);

            if (larger.data != NULL) {
                memory_copy(larger.data, block->data, size);
            }
            linux_environment_unmap(*block);
            *block = larger;
        }
    }
    linux_close(descriptor);
    if ((size == 0) || (block->data == NULL)) {
        linux_environment_unmap(*block);
        *block = memory_make_span(NULL, 0);
        return 0;
    }
    return size;
}

/*
 * Gives the environment of the process. The code after `platform_process_run` has it, and so does the C library. An
 * image with a copy of this code can have neither: a shared library in a program with no C library is an example. The
 * function then reads the file of the kernel at each call. Thus the threads of the process share no state.
 * `linux_environment_close` gives its memory back. With no file, the environment is empty. No error code changes.
 */
static linux_variables linux_environment_open(void) {
    linux_variables variables;
    span text;
    usize size;
    char** entries;

    variables.entries = (&environ != NULL) ? (const char* const*)environ : linux_environment;
    variables.block = memory_make_span(NULL, 0);
    if ((variables.entries != NULL) || (&environ != NULL)) {
        variables.count = linux_environment_count(variables.entries);
        return variables;
    }
    variables.count = 0;
    size = linux_environment_read(&text);
    for (usize index = 0; index < size; index += 1) {
        variables.count += (((const char*)text.data)[index] == '\0') ? 1u : 0u;
    }
    /* One entry more for a last variable with no null byte, and one for the null pointer. */
    variables.block =
        (size > 0) ? linux_environment_map(((variables.count + 2u) * sizeof(char*)) + size + 1u) : variables.block;
    entries = (char**)variables.block.data;
    if (entries != NULL) {
        char* copy = (char*)(entries + variables.count + 2u);

        memory_copy(copy, text.data, size);
        variables.count = 0;
        for (usize start = 0; start < size; start += string_from_terminated(copy + start).size + 1u) {
            entries[variables.count] = copy + start;
            variables.count += 1;
        }
    } else {
        variables.count = 0;
    }
    variables.entries = (const char* const*)entries;
    linux_environment_unmap(text);
    return variables;
}

static void linux_environment_close(linux_variables variables) { linux_environment_unmap(variables.block); }

/* Finds the value of an environment variable. Gives a `string` that has `NULL` data on failure. */
static string linux_find_variable(const linux_variables* variables, string name) {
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
    for (usize index = 0; index < variables->count; index += 1) {
        string text = string_from_terminated(variables->entries[index]);
        string key;
        string value;

        if (string_cut(text, STRING_LITERAL("="), &key, &value) && string_match(key, name)) {
            return value;
        }
    }
    error_code_set(ERROR_CODE_VARIABLE_NOT_FOUND);
    return string_make(NULL, 0);
}

usize platform_get_environment_size(string name) {
    linux_variables variables = linux_environment_open();
    string value = linux_find_variable(&variables, name);
    usize size = (value.data == NULL) ? PLATFORM_SIZE_INVALID : value.size;

    linux_environment_close(variables);
    return size;
}

string platform_get_environment(span destination, string name) {
    linux_variables variables;
    string value;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    variables = linux_environment_open();
    value = linux_find_variable(&variables, name);
    if (value.size > destination.size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        value = string_make(NULL, 0);
    }
    if (value.data != NULL) {
        memory_copy(destination.data, value.data, value.size);
        value.data = (const char*)destination.data;
    }
    linux_environment_close(variables);
    return value;
}

string platform_get_environment_in_arena(arena* memory, string name) {
    linux_variables variables = linux_environment_open();
    string value = linux_find_variable(&variables, name);

    value = linux_write_text_in_arena(memory, value.data, (value.data != NULL) ? value.size : PLATFORM_SIZE_INVALID);
    linux_environment_close(variables);
    return value;
}

/* Gives the text of an entry of the environment. A text with no name is not a variable: it gives an empty text. */
static string linux_variable_text(const char* entry) {
    string text = string_from_terminated(entry);
    usize name = string_find(text, STRING_LITERAL("="));

    return ((name == STRING_INDEX_NONE) || (name == 0)) ? STRING_LITERAL("") : text;
}

/* Gives the size of the list of the variables: the `string` objects, and the bytes of the texts. */
static usize linux_variables_size(const linux_variables* variables) {
    usize size = 0;

    for (usize index = 0; index < variables->count; index += 1) {
        string text = linux_variable_text(variables->entries[index]);

        size += (text.size > 0) ? (sizeof(string) + text.size) : 0u;
    }
    return size;
}

/* Writes the list of the variables into a block of `size` bytes, which `linux_variables_size` gave. */
static string_list linux_variables_write(void* block, usize size, const linux_variables* variables) {
    string* strings = (string*)block;
    char* end = (char*)block + size;
    usize count = 0;

    /* The texts fill the block from its end, in the reverse sequence. Thus their sizes need no second count. */
    for (usize index = 0; index < variables->count; index += 1) {
        string text = linux_variable_text(variables->entries[index]);

        if (text.size > 0) {
            end -= text.size;
            memory_copy(end, text.data, text.size);
            strings[count] = string_make(end, text.size);
            count += 1;
        }
    }
    return string_list_make(strings, count);
}

usize platform_list_environment_size(void) {
    linux_variables variables = linux_environment_open();
    usize size = linux_variables_size(&variables);

    linux_environment_close(variables);
    return size;
}

string_list platform_list_environment(span destination) {
    string_list result = string_list_make(NULL, 0);
    linux_variables variables;
    usize size;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return result;
    }
    variables = linux_environment_open();
    size = linux_variables_size(&variables);
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
    } else if (((uptr)destination.data % COMPILER_ALIGN_OF(string)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
    } else {
        result = linux_variables_write(destination.data, size, &variables);
    }
    linux_environment_close(variables);
    return result;
}

string_list platform_list_environment_in_arena(arena* memory) {
    linux_variables variables = linux_environment_open();
    usize size = linux_variables_size(&variables);
    void* block = arena_allocate_uninitialized(memory, size, COMPILER_ALIGN_OF(string));
    string_list result = (block != NULL) ? linux_variables_write(block, size, &variables) : string_list_make(NULL, 0);

    linux_environment_close(variables);
    return result;
}

/* ---------------------------------------------------------------------------------------------
 * Arguments of a program with the C runtime library
 * ------------------------------------------------------------------------------------------ */

string_list platform_make_process_arguments(i32 count, const char* const* texts) {
    if ((count < 0) || ((texts == NULL) && (count > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_list_make(NULL, 0);
    }
    if ((usize)count > PLATFORM_ARGUMENT_COUNT_MAX) {
        error_code_set(ERROR_CODE_ARGUMENTS_TOO_MANY);
        return string_list_make(NULL, 0);
    }
    return string_list_from_terminated(SPAN_FROM_ARRAY(linux_argument_storage), texts, (usize)count);
}

/* ---------------------------------------------------------------------------------------------
 * Other programs
 * ------------------------------------------------------------------------------------------ */

/* The signal that the kernel sends to the parent when a child stops. Its number is the same on
 * each processor of the layer. */
#define LINUX_SIGNAL_CHILD 17

/* The arguments of `waitid` for one process that stopped. */
#define LINUX_WAIT_PROCESS 1
#define LINUX_WAIT_EXITED 4

/* The causes in the code of the signal information of a child that stopped. */
#define LINUX_CHILD_EXITED 1

/* The access right to execute a file. */
#define LINUX_ACCESS_EXECUTE 1

/* The size of the signal information that `waitid` writes, in 32-bit units. The union of the
 * information starts after three 32-bit numbers. On a 64-bit processor, it starts at the next
 * 8 bytes. The status of a child is the third number of the union. */
#define LINUX_SIGNAL_INFORMATION_UNITS 32
#define LINUX_SIGNAL_INFORMATION_CODE 2
#if PLATFORM_POINTER_BITS == 64
#define LINUX_SIGNAL_INFORMATION_STATUS 6
#else
#define LINUX_SIGNAL_INFORMATION_STATUS 5
#endif

/* The exit status of a child whose program did not start. The parent gives the error of the
 * kernel instead. */
#define LINUX_CHILD_EXECUTE_FAILED 127

/* Tells if a path names a file that the process can execute. */
static bool32 linux_path_is_program(const char* text) {
    iptr result =
        linux_system_call(LINUX_CALL_ACCESS_AT, LINUX_DIRECTORY_WORK, (iptr)text, LINUX_ACCESS_EXECUTE, 0, 0, 0);

    return !linux_result_is_error(result) && (linux_path_kind(text) == PLATFORM_PATH_KIND_FILE);
}

/* Finds the executable file of a program in a list of directories, which have `:` between them. `text` gets the path.
 * Gives the size of the path, or `PLATFORM_SIZE_INVALID` on failure. */
static usize linux_find_program_in(char* text, string name, string directories) {
    usize start = 0;

    while (start <= directories.size) {
        usize end = start;
        string directory;

        while ((end < directories.size) && (directories.data[end] != ':')) {
            end += 1;
        }
        directory = string_make(directories.data + start, end - start);
        /* A relative directory starts at the working directory, and an empty one is that directory. Each of them could
         * put a program of an unknown folder in the place of a program of the system. */
        if (string_starts_with(directory, STRING_LITERAL("/")) &&
            ((directory.size + 1 + name.size) <= PLATFORM_PATH_SIZE_MAX)) {
            usize size = directory.size + 1 + name.size;

            memory_copy(text, directory.data, directory.size);
            text[directory.size] = '/';
            memory_copy(text + directory.size + 1, name.data, name.size);
            text[size] = '\0';
            if (linux_path_is_program(text)) {
                return size;
            }
        }
        start = end + 1;
    }
    error_code_set(ERROR_CODE_FILE_NOT_FOUND);
    return PLATFORM_SIZE_INVALID;
}

/* Finds the executable file of a program. `text` has `PLATFORM_PATH_SIZE_MAX + 1` bytes and gets
 * the path with a terminator. Gives the size of the path, or `PLATFORM_SIZE_INVALID` on failure. */
static usize linux_find_program(char* text, string name) {
    linux_variables variables;
    string directories;
    usize size;

    if (!linux_path_convert(text, name)) {
        return PLATFORM_SIZE_INVALID;
    }
    if (string_find(name, STRING_LITERAL("/")) != STRING_INDEX_NONE) {
        if (linux_path_kind(text) != PLATFORM_PATH_KIND_FILE) {
            error_code_set(ERROR_CODE_FILE_NOT_FOUND);
            return PLATFORM_SIZE_INVALID;
        }
        return name.size;
    }
    variables = linux_environment_open();
    directories = linux_find_variable(&variables, STRING_LITERAL("PATH"));
    if (directories.data != NULL) {
        size = linux_find_program_in(text, name, directories);
    } else {
        error_code_set(ERROR_CODE_FILE_NOT_FOUND);
        size = PLATFORM_SIZE_INVALID;
    }
    linux_environment_close(variables);
    return size;
}

usize platform_find_program_size(string name) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_find_program(text, name);
}

string platform_find_program(span destination, string name) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return string_make(NULL, 0);
    }
    return linux_write_text(destination, text, linux_find_program(text, name));
}

string platform_find_program_in_arena(arena* memory, string name) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];

    return linux_write_text_in_arena(memory, text, linux_find_program(text, name));
}

/* Examines one text for the child, and adds its bytes and its terminator to the size. Gives
 * FALSE with the error code if the text is not permitted. */
static bool32 linux_add_child_text(usize* size, string text) {
    if ((text.data == NULL) && (text.size > 0)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    for (usize index = 0; index < text.size; index += 1) {
        if (text.data[index] == '\0') {
            error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            return FALSE;
        }
    }
    if (text.size >= (USIZE_MAX - *size)) {
        error_code_set(ERROR_CODE_INPUT_TOO_LARGE);
        return FALSE;
    }
    *size += text.size + 1;
    return TRUE;
}

/* Gives the name of a variable `NAME=value`. */
static string linux_variable_name(string variable) {
    string name = variable;
    string value;

    (void)string_cut(variable, STRING_LITERAL("="), &name, &value);
    return name;
}

/* Gives the number of pointers in the work block of a child: the path, the arguments, and a null pointer. With more
 * variables, the pointers of the environment and a null pointer follow. Each variable of the process has a place. */
static usize linux_child_pointer_count(const linux_variables* environment, string_list arguments,
                                       string_list variables) {
    usize count = arguments.size + 2;

    return (variables.size == 0) ? count : (count + environment->count + variables.size + 1);
}

/* Gives the size of the work block of a child with this environment. The block has the pointers, and then the texts
 * with their terminators. */
static usize linux_child_size(const linux_variables* environment, string path, string_list arguments,
                              platform_child_options options) {
    char text[PLATFORM_PATH_SIZE_MAX + 1];
    string_list variables = options.variables;
    usize size;

    if (!linux_path_convert(text, path) ||
        ((options.directory.size > 0) && !linux_path_convert(text, options.directory))) {
        return PLATFORM_SIZE_INVALID;
    }
    if (((arguments.data == NULL) && (arguments.size > 0)) || ((variables.data == NULL) && (variables.size > 0))) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return PLATFORM_SIZE_INVALID;
    }
    /* The pointers of the environment of the process are in memory already, thus their number is not large. */
    if ((arguments.size > (USIZE_MAX / (4 * sizeof(char*)))) || (variables.size > (USIZE_MAX / (4 * sizeof(char*))))) {
        error_code_set(ERROR_CODE_INPUT_TOO_LARGE);
        return PLATFORM_SIZE_INVALID;
    }
    size = linux_child_pointer_count(environment, arguments, variables) * sizeof(char*);
    if (!linux_add_child_text(&size, path)) {
        return PLATFORM_SIZE_INVALID;
    }
    for (usize index = 0; index < arguments.size; index += 1) {
        if (!linux_add_child_text(&size, arguments.data[index])) {
            return PLATFORM_SIZE_INVALID;
        }
    }
    for (usize index = 0; index < variables.size; index += 1) {
        usize name_size;

        if (!linux_add_child_text(&size, variables.data[index])) {
            return PLATFORM_SIZE_INVALID;
        }
        name_size = linux_variable_name(variables.data[index]).size;
        if ((name_size == 0) || (name_size == variables.data[index].size)) {
            error_code_set(ERROR_CODE_ARGUMENT_INVALID);
            return PLATFORM_SIZE_INVALID;
        }
    }
    return size;
}

/* Writes a text and its terminator at the position, and gives the position after it. */
static char* linux_write_child_text(char* position, string text) {
    memory_copy(position, text.data, text.size);
    position[text.size] = '\0';
    return position + text.size + 1;
}

static platform_child linux_make_child(iptr identity) {
    platform_child child;

    child.handle = (void*)(uptr)identity;
    return child;
}

/* Waits for a child, and gives its signal information. Gives FALSE on failure. */
static bool32 linux_child_reap(iptr identity, u32* information) {
    iptr result;

    memory_zero(information, LINUX_SIGNAL_INFORMATION_UNITS * sizeof(u32));
    do {
        result = linux_system_call(LINUX_CALL_WAIT_ID, LINUX_WAIT_PROCESS, identity, (iptr)information,
                                   LINUX_WAIT_EXITED, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    return !linux_result_is_error(result);
}

/* Makes `target` a copy of a descriptor. Gives the error of the kernel, or zero. A copy on itself is an error for the
 * kernel, and it is not necessary. */
static iptr linux_descriptor_copy(iptr descriptor, iptr target, iptr flags) {
    iptr result = 0;

    if (descriptor != target) {
        do {
            result = linux_system_call(LINUX_CALL_DUPLICATE, descriptor, target, flags, 0, 0, 0);
        } while (result == -LINUX_ERROR_INTERRUPTED);
    }
    return linux_result_is_error(result) ? result : 0;
}

/* The number of the standard streams. */
#define LINUX_STREAM_COUNT 3

/* Sets the standard streams of the child. A stream can be the source of a different one, thus a stream gets its source
 * only when no other stream needs the old one. If each stream waits for a different one, `spare` keeps the first of
 * them. It is a descriptor that the child does not use. Gives the error of the kernel, or zero. */
static iptr linux_child_streams_set(platform_child_options options, iptr spare) {
    void* handles[LINUX_STREAM_COUNT];
    iptr sources[LINUX_STREAM_COUNT];

    handles[0] = options.input;
    handles[1] = options.output;
    handles[2] = options.error;
    for (iptr stream = 0; stream < LINUX_STREAM_COUNT; stream += 1) {
        sources[stream] = (handles[stream] != NULL) ? ((iptr)(uptr)handles[stream] - 1) : stream;
        if ((handles[stream] != NULL) && (sources[stream] == stream)) {
            /* A file of a process with a closed stream can have the number of that stream. The file closes at the start
             * of a program, thus the stream must be a copy of it. */
            iptr result = linux_descriptor_copy(stream, spare, LINUX_OPEN_CLOSE_ON_EXEC);

            result = (result == 0) ? linux_descriptor_copy(spare, stream, 0) : result;
            if (result != 0) {
                return result;
            }
        }
    }
    for (;;) {
        iptr first = LINUX_STREAM_COUNT;
        iptr next = LINUX_STREAM_COUNT;
        iptr result;

        for (iptr stream = 0; stream < LINUX_STREAM_COUNT; stream += 1) {
            bool32 needed = FALSE;

            for (iptr other = 0; other < LINUX_STREAM_COUNT; other += 1) {
                needed = needed || ((other != stream) && (sources[other] == stream));
            }
            if (sources[stream] != stream) {
                first = MIN(first, stream);
                next = needed ? next : stream;
            }
        }
        if (first == LINUX_STREAM_COUNT) {
            return 0;
        }
        if (next < LINUX_STREAM_COUNT) {
            result = linux_descriptor_copy(sources[next], next, 0);
            sources[next] = next;
        } else {
            result = linux_descriptor_copy(first, spare, LINUX_OPEN_CLOSE_ON_EXEC);
            for (iptr other = 0; other < LINUX_STREAM_COUNT; other += 1) {
                sources[other] = (sources[other] == first) ? spare : sources[other];
            }
        }
        if (result != 0) {
            return result;
        }
    }
}

/* Opens the pipe through which the child gives the error of its start. In a process with a closed standard stream, a
 * new descriptor can have the number of that stream. The child needs this number for the stream, and it would close the
 * pipe. Thus the function opens pipes until the two ends have different numbers, and it closes the other pipes. Three
 * pipes are sufficient. Gives the error of the kernel, or zero. */
static iptr linux_child_pipe_open(i32* pipe) {
    i32 pipes[LINUX_STREAM_COUNT][2];
    u32 last = 0;
    iptr result;

    for (;;) {
        result = linux_system_call(LINUX_CALL_PIPE, (iptr)pipes[last], LINUX_OPEN_CLOSE_ON_EXEC, 0, 0, 0, 0);
        if (linux_result_is_error(result) || (last == (LINUX_STREAM_COUNT - 1)) ||
            ((pipes[last][0] >= LINUX_STREAM_COUNT) && (pipes[last][1] >= LINUX_STREAM_COUNT))) {
            break;
        }
        last += 1u;
    }
    for (u32 index = 0; index < last; index += 1) {
        linux_close(pipes[index][0]);
        linux_close(pipes[index][1]);
    }
    if (linux_result_is_error(result)) {
        return result;
    }
    pipe[0] = pipes[last][0];
    pipe[1] = pipes[last][1];
    return 0;
}

/* The paths of a child that gets a working directory of its own. */
typedef struct linux_child_paths {
    char directory[PLATFORM_PATH_SIZE_MAX + 1];
    /* The path that leads to the program from each directory. */
    char program[PLATFORM_PATH_SIZE_MAX + 1];
} linux_child_paths;

/* Writes the paths of a child with a directory. The child changes its directory before the program starts, thus the
 * path of the program must start at the root directory. Gives FALSE with the error code on failure. */
static bool32 linux_child_paths_make(linux_child_paths* paths, string path, string directory) {
    usize size = 0;

    if (!string_starts_with(path, STRING_LITERAL("/"))) {
        size = linux_read_working_directory(paths->program);
        if (size == PLATFORM_SIZE_INVALID) {
            return FALSE;
        }
        if ((size + 1 + path.size) > PLATFORM_PATH_SIZE_MAX) {
            error_code_set(ERROR_CODE_PATH_TOO_LONG);
            return FALSE;
        }
        paths->program[size] = '/';
        size += 1;
    }
    return linux_path_convert(paths->program + size, path) && linux_path_convert(paths->directory, directory);
}

/* The child continues here after the clone call. It sets its streams and its directory, and it starts the program. If
 * the program does not start, it writes the error of the kernel to the pipe, and it stops. The pipe closes when the
 * program starts. `paths` is NULL if the child stays in the directory of the process. */
static COMPILER_NO_RETURN void linux_child_run(const char* const* texts, const char* const* environment,
                                               const linux_child_paths* paths, platform_child_options options,
                                               const i32* pipe) {
    const char* program = (paths != NULL) ? paths->program : texts[0];
    i32 error = (i32)linux_child_streams_set(options, pipe[0]);

    if ((error == 0) && (paths != NULL)) {
        error = (i32)linux_system_call(LINUX_CALL_CHANGE_DIRECTORY, (iptr)paths->directory, 0, 0, 0, 0, 0);
    }
    if (error == 0) {
        error = (i32)linux_system_call(LINUX_CALL_EXECUTE, (iptr)program, (iptr)texts, (iptr)environment, 0, 0, 0);
    }
    linux_system_call(LINUX_CALL_WRITE, pipe[1], (iptr)&error, sizeof(error), 0, 0, 0);
    linux_system_call(LINUX_CALL_EXIT_GROUP, LINUX_CHILD_EXECUTE_FAILED, 0, 0, 0, 0, 0);
    UNREACHABLE();
}

/* Tells if the first bytes of a block overlap a list or its texts. */
static bool32 linux_list_overlaps(span block, usize size, string_list list) {
    if (memory_overlap(list.data, list.size * sizeof(string), block.data, size)) {
        return TRUE;
    }
    for (usize index = 0; index < list.size; index += 1) {
        if (memory_overlap(list.data[index].data, list.data[index].size, block.data, size)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Tells if the first bytes of a block overlap the path, a list, an argument, a variable, or the directory of a child.
 */
static bool32 linux_child_overlaps(span block, usize size, string path, string_list arguments,
                                   platform_child_options options) {
    return memory_overlap(path.data, path.size, block.data, size) ||
           memory_overlap(options.directory.data, options.directory.size, block.data, size) ||
           linux_list_overlaps(block, size, arguments) || linux_list_overlaps(block, size, options.variables);
}

/* Tells if a text of a list from the position `start` has a variable with the name. */
static bool32 linux_variables_have(string_list variables, usize start, string name) {
    for (usize index = start; index < variables.size; index += 1) {
        if (string_match(linux_variable_name(variables.data[index]), name)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Writes the environment of a child: the variables of the process with no new value, and then the new variables. The
 * texts of the new variables go to the position. */
static void linux_child_environment_write(const linux_variables* environment, const char** entries, char* position,
                                          string_list variables) {
    for (usize index = 0; index < environment->count; index += 1) {
        string name = linux_variable_name(string_from_terminated(environment->entries[index]));

        if (!linux_variables_have(variables, 0, name)) {
            *entries = environment->entries[index];
            entries += 1;
        }
    }
    for (usize index = 0; index < variables.size; index += 1) {
        if (!linux_variables_have(variables, index + 1, linux_variable_name(variables.data[index]))) {
            *entries = position;
            entries += 1;
            position = linux_write_child_text(position, variables.data[index]);
        }
    }
    *entries = NULL;
}

/* Starts a program. The block has the size that `linux_child_size` gives, and it does not overlap a text. */
static platform_child linux_child_start(const linux_variables* variables, void* block, string path,
                                        string_list arguments, platform_child_options options) {
    static const char* const LINUX_ENVIRONMENT_EMPTY[1] = {NULL};
    const char** texts = (const char**)block;
    const char* const* environment = variables->entries;
    char* position =
        (char*)block + (linux_child_pointer_count(variables, arguments, options.variables) * sizeof(char*));
    bool32 has_directory = options.directory.size > 0;
    linux_child_paths paths;
    i32 pipe[2];
    i32 error = 0;
    iptr identity;
    iptr result;

    if (has_directory && !linux_child_paths_make(&paths, path, options.directory)) {
        return linux_make_child(0);
    }
    texts[0] = position;
    position = linux_write_child_text(position, path);
    for (usize index = 0; index < arguments.size; index += 1) {
        texts[index + 1] = position;
        position = linux_write_child_text(position, arguments.data[index]);
    }
    texts[arguments.size + 1] = NULL;
    if (options.variables.size > 0) {
        linux_child_environment_write(variables, texts + arguments.size + 2, position, options.variables);
        environment = texts + arguments.size + 2;
    }
    if (environment == NULL) {
        environment = LINUX_ENVIRONMENT_EMPTY;
    }

    result = linux_child_pipe_open(pipe);
    if (result != 0) {
        linux_set_error(result);
        return linux_make_child(0);
    }
    identity = linux_system_call(LINUX_CALL_CLONE, LINUX_SIGNAL_CHILD, 0, 0, 0, 0, 0);
    if (identity == 0) {
        linux_child_run(texts, environment, has_directory ? &paths : NULL, options, pipe);
    }
    linux_close(pipe[1]);
    if (linux_result_is_error(identity)) {
        linux_close(pipe[0]);
        linux_set_error(identity);
        return linux_make_child(0);
    }

    do {
        result = linux_system_call(LINUX_CALL_READ, pipe[0], (iptr)&error, sizeof(error), 0, 0, 0);
    } while (result == -LINUX_ERROR_INTERRUPTED);
    linux_close(pipe[0]);
    if (result == (iptr)sizeof(error)) {
        u32 information[LINUX_SIGNAL_INFORMATION_UNITS];

        linux_child_reap(identity, information);
        linux_set_error(error);
        return linux_make_child(0);
    }
    return linux_make_child(identity);
}

usize platform_child_start_size(string path, string_list arguments, platform_child_options options) {
    linux_variables variables = linux_environment_open();
    usize size = linux_child_size(&variables, path, arguments, options);

    linux_environment_close(variables);
    return size;
}

/* Examines the destination, and starts a program with an open environment. */
static platform_child linux_child_start_in(const linux_variables* variables, span destination, string path,
                                           string_list arguments, platform_child_options options) {
    usize size = linux_child_size(variables, path, arguments, options);

    if (size == PLATFORM_SIZE_INVALID) {
        return linux_make_child(0);
    }
    if (destination.size < size) {
        error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
        return linux_make_child(0);
    }
    if (((uptr)destination.data % COMPILER_ALIGN_OF(char*)) != 0) {
        error_code_set(ERROR_CODE_SPAN_MISALIGNED);
        return linux_make_child(0);
    }
    if (linux_child_overlaps(destination, size, path, arguments, options)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
        return linux_make_child(0);
    }
    return linux_child_start(variables, destination.data, path, arguments, options);
}

platform_child platform_child_start(span destination, string path, string_list arguments,
                                    platform_child_options options) {
    linux_variables variables;
    platform_child child;

    if (destination.data == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return linux_make_child(0);
    }
    variables = linux_environment_open();
    child = linux_child_start_in(&variables, destination, path, arguments, options);
    linux_environment_close(variables);
    return child;
}

platform_child platform_child_start_in_arena(arena* memory, string path, string_list arguments,
                                             platform_child_options options) {
    linux_variables variables = linux_environment_open();
    usize size = linux_child_size(&variables, path, arguments, options);
    span rest = arena_get_free(memory);
    platform_child child = linux_make_child(0);

    if (size == PLATFORM_SIZE_INVALID) {
        /* `linux_child_size` gives the error code. */
    } else if (memory == NULL) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
    } else if (linux_child_overlaps(rest, rest.size, path, arguments, options)) {
        error_code_set(ERROR_CODE_SPAN_OVERLAP);
    } else {
        usize mark = arena_get_mark(memory);
        void* block = arena_allocate_uninitialized(memory, size, COMPILER_ALIGN_OF(char*));

        if (block != NULL) {
            child = linux_child_start(&variables, block, path, arguments, options);
        }
        arena_reset(memory, mark);
    }
    linux_environment_close(variables);
    return child;
}

bool32 platform_child_wait(platform_child child, i32* exit_status) {
    u32 information[LINUX_SIGNAL_INFORMATION_UNITS];
    u32 status;

    if ((child.handle == NULL) || (exit_status == NULL)) {
        error_code_set(ERROR_CODE_ARGUMENT_INVALID);
        return FALSE;
    }
    if (!linux_child_reap((iptr)(uptr)child.handle, information)) {
        error_code_set(ERROR_CODE_SYSTEM_FAILED);
        return FALSE;
    }
    status = information[LINUX_SIGNAL_INFORMATION_STATUS];
    if (information[LINUX_SIGNAL_INFORMATION_CODE] != LINUX_CHILD_EXITED) {
        status += PLATFORM_CHILD_EXIT_SIGNAL_BASE;
    }
    *exit_status = (i32)status;
    return TRUE;
}
