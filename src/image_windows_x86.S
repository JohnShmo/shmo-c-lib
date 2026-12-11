/*
 * The thread-local symbol of a Windows image for 32-bit x86.
 *
 * Code for a thread-local object reads the list of thread-local blocks of its thread. Clang
 * gives the position of that list in the thread data as the address of the symbol __tls_array.
 * The C runtime library usually supplies the symbol.
 *
 * The library and the start library have this file. The file image_windows_msvc_x86.asm
 * defines the same symbol for MSVC.
 *
 * The symbol @feat.00 tells the linker that this file contains no exception handlers. The
 * linker accepts a file for a 32-bit x86 program only if the file has this symbol.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_WINDOWS && PLATFORM_ARCH_X86

        .globl  @feat.00
        .set    @feat.00, 1

        .globl  __tls_array
        .set    __tls_array, 0x2C

#endif
