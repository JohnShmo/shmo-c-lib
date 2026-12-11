/*
 * The entry point of an executable on Linux for 32-bit x86. It is part of the start library.
 *
 * The dynamic loader starts the executable at platform_process_start without a C function
 * call. The stack pointer esp then points to the number of arguments, as the kernel put it.
 * The entry point aligns the stack for a C function. Then it gives the address of main and
 * that stack address to platform_process_run on the stack.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_X86

        .text
        .globl  platform_process_start
        .type   platform_process_start, %function
platform_process_start:
        xorl    %ebp, %ebp
        movl    %esp, %eax
        andl    $-16, %esp
        subl    $8, %esp
        pushl   %eax
        pushl   $main
        call    platform_process_run@PLT
        ud2
        .size   platform_process_start, . - platform_process_start

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
