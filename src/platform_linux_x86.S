/*
 * The system call function of the Linux platform layer for 32-bit x86.
 *
 * The C compiler gives the number and the arguments on the stack.
 * The kernel reads the number from eax, and the arguments from ebx, ecx, edx, esi, edi and ebp.
 * The kernel gives the result in eax. The C compiler expects that ebx, esi, edi and ebp do
 * not change.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_LINUX && PLATFORM_ARCH_X86

        .text
        .globl  linux_system_call
        .hidden linux_system_call
        .type   linux_system_call, %function
linux_system_call:
        pushl   %ebp
        pushl   %edi
        pushl   %esi
        pushl   %ebx
        movl    20(%esp), %eax
        movl    24(%esp), %ebx
        movl    28(%esp), %ecx
        movl    32(%esp), %edx
        movl    36(%esp), %esi
        movl    40(%esp), %edi
        movl    44(%esp), %ebp
        int     $0x80
        popl    %ebx
        popl    %esi
        popl    %edi
        popl    %ebp
        ret
        .size   linux_system_call, . - linux_system_call

/*
 * Loads a segment selector into gs. The thread pointer of 32-bit x86 is the base of the segment
 * in gs. The selector is the first argument, on the stack.
 */
        .globl  linux_thread_selector_set
        .hidden linux_thread_selector_set
        .type   linux_thread_selector_set, %function
linux_thread_selector_set:
        movl    4(%esp), %eax
        movw    %ax, %gs
        ret
        .size   linux_thread_selector_set, . - linux_thread_selector_set

#endif

/* The linker makes the stack executable if an object file does not have this section. */
        .section .note.GNU-stack, "", %progbits
