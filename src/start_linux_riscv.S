/*
 * The entry point of an executable on Linux for 32-bit and 64-bit RISC-V. It is part of the
 * start library.
 *
 * The dynamic loader starts the executable at platform_process_start without a C function
 * call. The stack pointer then points to the number of arguments, as the kernel put it. The
 * entry point gives the address of main in a0 and that stack address in a1 to
 * platform_process_run. It aligns the stack for a C function.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && (PLATFORM_ARCH_RISCV64 || PLATFORM_ARCH_RISCV32)

        .text
        .globl  platform_process_start
        .type   platform_process_start, %function
platform_process_start:
        mv      s0, zero
        mv      ra, zero
        mv      a1, sp
        lla     a0, main
        andi    sp, sp, -16
        call    platform_process_run
        unimp
        .size   platform_process_start, . - platform_process_start

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
