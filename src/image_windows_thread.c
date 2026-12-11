/**
 * @file
 * The directory of the thread-local objects of a Windows image.
 *
 * The loader of Windows prepares the thread-local objects of each image for each thread. It
 * reads their position from a directory in the image. The C runtime library usually supplies
 * that directory. Each image that does not use the C runtime library and that has thread-local
 * objects gets this file: the library has it, and the start library gives it to each other
 * image. The code of a thread-local object reads `_tls_index`, thus the linker takes the file
 * from the start library only for an image that has such objects.
 */

#include "shmo/base.h"

#if PLATFORM_OS_WINDOWS && COMPILER_HAS_THREAD_LOCAL

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/** The loader writes the index of the thread-local block of the image to this object. */
ULONG _tls_index = 0;

/** The first byte of the initial values. The linker sorts this section before all others. */
COMPILER_SECTION(".tls") char _tls_start = 0;

/** The byte after the initial values. The linker sorts this section after all others. */
COMPILER_SECTION(".tls$ZZZ") char _tls_end = 0;

/** The directory. The linker looks for an object that has this name. */
IMAGE_TLS_DIRECTORY _tls_used = {
    .StartAddressOfRawData = (ULONG_PTR)&_tls_start,
    .EndAddressOfRawData = (ULONG_PTR)&_tls_end,
    .AddressOfIndex = (ULONG_PTR)&_tls_index,
};

#endif
