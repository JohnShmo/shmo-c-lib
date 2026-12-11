/*
 * The system call function and the thread pointer function of the Linux platform layer for
 * 32-bit ARM.
 *
 * The C compiler gives the number in r0, the first three arguments in r1, r2 and r3, and the
 * other arguments on the stack.
 * The kernel reads the number from r7, and the arguments from the registers from r0 to r5.
 * The kernel gives the result in r0. The C compiler expects that r4, r5 and r7 do not change.
 *
 * For a processor that has no register for the thread pointer, the C compiler calls
 * __aeabi_read_tp to read it. That function changes only r0. It continues in the function that
 * the kernel supplies at the address 0xffff0fe0.
 *
 * The functions have ARM instructions. The linker connects them to C code that has Thumb
 * instructions.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_ARM32

        .syntax unified
        .arm
        .text
        .globl  linux_system_call
        .hidden linux_system_call
        .type   linux_system_call, %function
linux_system_call:
        push    {r4, r5, r7, lr}
        mov     r7, r0
        mov     r0, r1
        mov     r1, r2
        mov     r2, r3
        ldr     r3, [sp, #16]
        ldr     r4, [sp, #20]
        ldr     r5, [sp, #24]
        svc     #0
        pop     {r4, r5, r7, pc}
        .size   linux_system_call, . - linux_system_call

        .globl  __aeabi_read_tp
        .hidden __aeabi_read_tp
        .type   __aeabi_read_tp, %function
__aeabi_read_tp:
        mvn     r0, #0xf000
        sub     pc, r0, #31
        .size   __aeabi_read_tp, . - __aeabi_read_tp

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
