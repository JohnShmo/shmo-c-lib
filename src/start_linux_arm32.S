/*
 * The entry point of an executable on Linux for 32-bit ARM. It is part of the start library.
 *
 * The dynamic loader starts the executable at platform_process_start without a C function
 * call. The stack pointer then points to the number of arguments, as the kernel put it. The
 * entry point gives the address of main in r0 and that stack address in r1 to
 * platform_process_run. It aligns the stack for a C function.
 *
 * The function has ARM instructions. The address of a function that has Thumb instructions
 * has the value 1 in its lowest bit, thus a call through the address selects the instructions.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_ARM32

        .syntax unified
        .arm
        .text
        .globl  platform_process_start
        .type   platform_process_start, %function
platform_process_start:
        mov     fp, #0
        mov     lr, #0
        mov     r1, sp
        ldr     r0, =main
        and     ip, r1, #-16
        mov     sp, ip
        bl      platform_process_run
        udf     #0
        .size   platform_process_start, . - platform_process_start
        .ltorg

/*
 * For a processor that has no register that a program can read for the thread pointer, the C compiler calls
 * this function for each thread-local object. The kernel gives the thread pointer at a fixed address. The
 * library `shmo` has a hidden copy for its own code, thus the code of the executable needs this one. The
 * symbol is weak: in a program that links the static libraries, the copy of the library replaces it.
 */
        .weak   __aeabi_read_tp
        .hidden __aeabi_read_tp
        .type   __aeabi_read_tp, %function
__aeabi_read_tp:
        mvn     r0, #0xf000
        sub     pc, r0, #31
        .size   __aeabi_read_tp, . - __aeabi_read_tp

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
