/*
 * The system call function of the Linux platform layer for 32-bit and 64-bit RISC-V.
 *
 * The C compiler gives the number in a0, and the arguments in the registers from a1 to a6.
 * The kernel reads the number from a7, and the arguments from the registers from a0 to a5.
 * The kernel gives the result in a0.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && (PLATFORM_ARCH_RISCV64 || PLATFORM_ARCH_RISCV32)

        .text
        .globl  linux_system_call
        .hidden linux_system_call
        .type   linux_system_call, %function
linux_system_call:
        mv      a7, a0
        mv      a0, a1
        mv      a1, a2
        mv      a2, a3
        mv      a3, a4
        mv      a4, a5
        mv      a5, a6
        ecall
        ret
        .size   linux_system_call, . - linux_system_call

/* Writes the thread pointer: the register tp. The C compiler gives the value in a0. */
        .globl  linux_write_thread_pointer
        .hidden linux_write_thread_pointer
        .type   linux_write_thread_pointer, %function
linux_write_thread_pointer:
        mv      tp, a0
        ret
        .size   linux_write_thread_pointer, . - linux_write_thread_pointer

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
