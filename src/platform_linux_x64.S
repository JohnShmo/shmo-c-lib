/*
 * The system call function of the Linux platform layer for 64-bit x86.
 *
 * The C compiler gives the number in rdi, the first five arguments in rsi, rdx, rcx, r8 and r9,
 * and the sixth argument on the stack.
 * The kernel reads the number from rax, and the arguments from rdi, rsi, rdx, r10, r8 and r9.
 * The kernel gives the result in rax. It changes rcx and r11.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_X64 && (PLATFORM_POINTER_BITS == 64)

        .text
        .globl  linux_system_call
        .hidden linux_system_call
        .type   linux_system_call, %function
linux_system_call:
        movq    %rdi, %rax
        movq    %rsi, %rdi
        movq    %rdx, %rsi
        movq    %rcx, %rdx
        movq    %r8, %r10
        movq    %r9, %r8
        movq    8(%rsp), %r9
        syscall
        ret
        .size   linux_system_call, . - linux_system_call

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
