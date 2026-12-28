/**
 * @file
 * Tests of a shared library that has a copy of shmo of its own. Refer to image_library.c.
 *
 * The build makes three programs from this file. With no macro, the program does not use the C runtime library. It
 * links the shared library. With `TEST_C_RUNTIME`, the program uses the C runtime library, and it links the shared
 * library. With `TEST_LOAD` also, the program loads the shared library while it runs. Its argument is the path of the
 * library.
 *
 * Each program also has a copy of shmo of its own. Thus the process has two copies, and each copy has its own state.
 */

#include "image_library.h"

/* The threads of POSIX need this macro before the first header of the C library. */
#if defined(TEST_C_RUNTIME) && !PLATFORM_OS_WINDOWS
#define _POSIX_C_SOURCE 200809L
#endif

#include "shmo/error_code.h"
#include "shmo/platform.h"
#include "shmo/string_utilities.h"

#if defined(TEST_C_RUNTIME)
#include <string.h>
#if PLATFORM_OS_WINDOWS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#endif
#else
#include "shmo/start.h"
#endif

/* The functions of the shared library. */
typedef struct image_functions {
    void (*error_set)(int code);
    int (*error_get)(void);
    int (*variable_get)(const char* name, char* buffer, int size);
    long long (*integers_divide)(long long dividend, long long divisor);
    int (*frame_sum)(int value);
    int (*number_size)(double number);
} image_functions;

/* The size of a buffer for each environment variable: Windows permits 32767 characters. */
#define IMAGE_VARIABLE_SIZE 32768

/* Gives 0, or the number of the check that failed. */
static int image_check(const image_functions* library) {
    static char expected[IMAGE_VARIABLE_SIZE];
    static char found[IMAGE_VARIABLE_SIZE];
    string value;
    int size;

    /* The two copies of shmo have their own error codes. */
    error_code_set(ERROR_CODE_SPAN_TOO_SMALL);
    if (library->error_get() != 0) {
        return 1;
    }
    library->error_set(5);
    if ((library->error_get() != 5) || (error_code_get() != ERROR_CODE_SPAN_TOO_SMALL)) {
        return 2;
    }
    /* The library finds the environment, although its copy has no part in the start of the program. */
    value = platform_get_environment(SPAN_FROM_ARRAY(expected), STRING_LITERAL("PATH"));
    size = library->variable_get("PATH", found, (int)sizeof(found));
    if ((value.data == NULL) || (value.size == 0) || (size != (int)value.size) ||
        !string_match(string_make(found, (usize)size), value)) {
        return 3;
    }
    if (library->variable_get("SHMO_ABSENT_VARIABLE", found, (int)sizeof(found)) != -1) {
        return 4;
    }
    if (library->integers_divide(-1000000000007LL, 1000003) != ((-999997LL * 4294967296LL) | 4294967280LL)) {
        return 5;
    }
    if ((library->frame_sum(2) != 80000) || (library->number_size(0.5) != 3)) {
        return 6;
    }
    return 0;
}

#if defined(TEST_C_RUNTIME)

/* The function of a second thread: the error codes of a new thread are zero. */
static int image_thread_check(const image_functions* library) {
    int first = library->error_get();

    library->error_set(9);
    return ((first == 0) && (library->error_get() == 9) && (error_code_get() == ERROR_CODE_NONE)) ? 0 : 7;
}

static image_functions image_library_functions;
static int image_thread_result = 8;

#if PLATFORM_OS_WINDOWS
static DWORD WINAPI image_thread_run(LPVOID context) {
    (void)context;
    image_thread_result = image_thread_check(&image_library_functions);
    return 0;
}

static int image_thread_start(void) {
    HANDLE thread = CreateThread(NULL, 0, image_thread_run, NULL, 0, NULL);

    if ((thread == NULL) || (WaitForSingleObject(thread, INFINITE) != WAIT_OBJECT_0)) {
        return 9;
    }
    CloseHandle(thread);
    return image_thread_result;
}
#else
static void* image_thread_run(void* context) {
    image_thread_result = image_thread_check(&image_library_functions);
    return context;
}

static int image_thread_start(void) {
    pthread_t thread;

    if ((pthread_create(&thread, NULL, image_thread_run, NULL) != 0) || (pthread_join(thread, NULL) != 0)) {
        return 9;
    }
    return image_thread_result;
}
#endif

#if defined(TEST_LOAD)

/* Writes the address of a function of the loaded library to a pointer. C has no cast from an address of data. */
static int image_function_find(void* library, const char* name, void* function, size_t size) {
#if PLATFORM_OS_WINDOWS
    FARPROC address = GetProcAddress((HMODULE)library, name);
#else
    void* address = dlsym(library, name);
#endif

    if ((address == NULL) || (size != sizeof(address))) {
        return 0;
    }
    memcpy(function, &address, sizeof(address));
    return 1;
}

static int image_library_open(const char* path) {
    image_functions* library = &image_library_functions;
#if PLATFORM_OS_WINDOWS
    void* image = LoadLibraryA(path);
#else
    void* image = dlopen(path, RTLD_NOW);
#endif

    return (image != NULL) &&
           image_function_find(image, "image_error_set", &library->error_set, sizeof(library->error_set)) &&
           image_function_find(image, "image_error_get", &library->error_get, sizeof(library->error_get)) &&
           image_function_find(image, "image_variable_get", &library->variable_get, sizeof(library->variable_get)) &&
           image_function_find(image, "image_integers_divide", &library->integers_divide,
                               sizeof(library->integers_divide)) &&
           image_function_find(image, "image_frame_sum", &library->frame_sum, sizeof(library->frame_sum)) &&
           image_function_find(image, "image_number_size", &library->number_size, sizeof(library->number_size));
}

#endif

#endif

#if !defined(TEST_LOAD)
static void image_functions_get(image_functions* library) {
    library->error_set = image_error_set;
    library->error_get = image_error_get;
    library->variable_get = image_variable_get;
    library->integers_divide = image_integers_divide;
    library->frame_sum = image_frame_sum;
    library->number_size = image_number_size;
}
#endif

#if defined(TEST_C_RUNTIME)
int main(int argc, char** argv) {
    int result;

#if defined(TEST_LOAD)
    if ((argc != 2) || !image_library_open(argv[1])) {
        return 10;
    }
#else
    (void)argc;
    (void)argv;
    image_functions_get(&image_library_functions);
#endif
    result = image_check(&image_library_functions);
    image_library_functions.error_set(5);
    error_code_set(ERROR_CODE_NONE);
    if (result == 0) {
        result = image_thread_start();
    }
    /* The second thread changed no error code of this thread. */
    return (result != 0) ? result : ((image_library_functions.error_get() == 5) ? 0 : 11);
}
#else
i32 main(string_list args) {
    image_functions library;

    (void)args;
    image_functions_get(&library);
    return image_check(&library);
}
#endif
