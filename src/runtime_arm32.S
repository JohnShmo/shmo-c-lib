/*
 * The division functions of the ARM run-time ABI that give two 64-bit results.
 *
 * Each function gets the dividend in r0 and r1, and the divisor in r2 and r3.
 * It gives the quotient in r0 and r1, and the remainder in r2 and r3.
 * C cannot express a result in four registers. Thus each function calls a C function of
 * runtime.c that writes the remainder to memory, and then loads the remainder.
 *
 * The functions have ARM instructions. The linker connects them to C code that has Thumb
 * instructions.
 */

#include "shmo/compiler.h"

#if COMPILER_HELPERS_ARM

        .syntax unified
        .arm
        .text

        .globl  __aeabi_uldivmod
#if defined(SHMO_STATIC)
        .hidden __aeabi_uldivmod
#endif
        .type   __aeabi_uldivmod, %function
__aeabi_uldivmod:
        push    {r4, lr}
        sub     sp, sp, #16
        add     r4, sp, #8
        str     r4, [sp]
        bl      runtime_u64_divide
        ldr     r2, [sp, #8]
        ldr     r3, [sp, #12]
        add     sp, sp, #16
        pop     {r4, pc}
        .size   __aeabi_uldivmod, . - __aeabi_uldivmod

        .globl  __aeabi_ldivmod
#if defined(SHMO_STATIC)
        .hidden __aeabi_ldivmod
#endif
        .type   __aeabi_ldivmod, %function
__aeabi_ldivmod:
        push    {r4, lr}
        sub     sp, sp, #16
        add     r4, sp, #8
        str     r4, [sp]
        bl      runtime_i64_divide
        ldr     r2, [sp, #8]
        ldr     r3, [sp, #12]
        add     sp, sp, #16
        pop     {r4, pc}
        .size   __aeabi_ldivmod, . - __aeabi_ldivmod

#endif

#if PLATFORM_OS_LINUX
/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
#endif
