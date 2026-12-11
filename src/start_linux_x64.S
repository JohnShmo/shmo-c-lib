/*
 * The entry point of an executable on Linux for 64-bit x86. It is part of the start library.
 *
 * The dynamic loader starts the executable at platform_process_start without a C function
 * call. The stack pointer rsp then points to the number of arguments, as the kernel put it.
 * The entry point gives the address of main in rdi and that stack address in rsi to
 * platform_process_run. It aligns the stack for a C function.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_X64 && (PLATFORM_POINTER_BITS == 64)

        .text
        .globl  platform_process_start
        .type   platform_process_start, %function
platform_process_start:
        xorl    %ebp, %ebp
        movq    %rsp, %rsi
        leaq    main(%rip), %rdi
        andq    $-16, %rsp
        call    platform_process_run@PLT
        ud2
        .size   platform_process_start, . - platform_process_start

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
