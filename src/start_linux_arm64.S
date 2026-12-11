/*
 * The entry point of an executable on Linux for 64-bit ARM. It is part of the start library.
 *
 * The dynamic loader starts the executable at platform_process_start without a C function
 * call. The stack pointer then points to the number of arguments, as the kernel put it, and it
 * has the alignment that a C function expects. The entry point gives the address of main in x0
 * and that stack address in x1 to platform_process_run.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_ARM64

        .text
        .globl  platform_process_start
        .type   platform_process_start, %function
platform_process_start:
        mov     x29, #0
        mov     x30, #0
        mov     x1, sp
        adrp    x0, main
        add     x0, x0, :lo12:main
        bl      platform_process_run
        brk     #1
        .size   platform_process_start, . - platform_process_start

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
