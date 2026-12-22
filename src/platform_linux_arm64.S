/*
 * The system call function of the Linux platform layer for 64-bit ARM.
 *
 * The C compiler gives the number in x0, and the arguments in the registers from x1 to x6.
 * The kernel reads the number from x8, and the arguments from the registers from x0 to x5.
 * The kernel gives the result in x0.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_ARM64

        .text
        .globl  linux_system_call
        .hidden linux_system_call
        .type   linux_system_call, %function
linux_system_call:
        mov     x8, x0
        mov     x0, x1
        mov     x1, x2
        mov     x2, x3
        mov     x3, x4
        mov     x4, x5
        mov     x5, x6
        svc     #0
        ret
        .size   linux_system_call, . - linux_system_call

/* Writes the thread pointer: the register tpidr_el0. The C compiler gives the value in x0. */
        .globl  linux_write_thread_pointer
        .hidden linux_write_thread_pointer
        .type   linux_write_thread_pointer, %function
linux_write_thread_pointer:
        msr     tpidr_el0, x0
        ret
        .size   linux_write_thread_pointer, . - linux_write_thread_pointer

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
