/*
 * The stack probe functions of the runtime library for Clang and GCC on 32-bit Windows.
 *
 * Windows gives a page to the stack when the code first touches the guard page below the
 * stack. A function that has a stack frame of one page or more calls a stack probe function.
 * The size of the frame is in eax. The function touches each page of the frame from the top.
 *
 * Clang calls _chkstk in place of the subtraction from esp. That function also moves esp down by
 * the size, and it returns to the caller. It changes no register except eax and esp.
 *
 * GCC calls ___chkstk_ms. That function changes no register. The caller then moves esp.
 *
 * In an object file, the C name _chkstk has an underscore before it. The section .drectve tells
 * the linker to export each function. The linker of Clang reads the name of a symbol there. The
 * linker of GCC adds the underscore to the name that it reads.
 *
 * The file runtime_msvc_x86.asm defines _chkstk for MSVC.
 *
 * The symbol @feat.00 tells the linker that this file contains no exception handlers. The
 * linker accepts a file for a 32-bit x86 program only if the file has this symbol.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_WINDOWS && PLATFORM_ARCH_X86

        .globl  @feat.00
        .set    @feat.00, 1

        .text
        .globl  __chkstk
        .def    __chkstk; .scl 2; .type 32; .endef
__chkstk:
        pushl   %ecx
        /* ecx is the stack pointer of the caller before the call. */
        leal    8(%esp), %ecx
1:
        cmpl    $0x1000, %eax
        jb      2f
        subl    $0x1000, %ecx
        orl     $0, (%ecx)
        subl    $0x1000, %eax
        jmp     1b
2:
        subl    %eax, %ecx
        orl     $0, (%ecx)
        /* The new stack gets the return address. Then ret leaves the new stack pointer. */
        movl    %esp, %eax
        movl    %ecx, %esp
        movl    (%eax), %ecx
        pushl   4(%eax)
        ret

#if COMPILER_GCC

        .globl  ___chkstk_ms
        .def    ___chkstk_ms; .scl 2; .type 32; .endef
___chkstk_ms:
        pushl   %ecx
        pushl   %eax
        /* ecx is the stack pointer of the caller before the call. */
        leal    12(%esp), %ecx
        cmpl    $0x1000, %eax
        jb      4f
3:
        subl    $0x1000, %ecx
        orl     $0, (%ecx)
        subl    $0x1000, %eax
        cmpl    $0x1000, %eax
        ja      3b
4:
        subl    %eax, %ecx
        orl     $0, (%ecx)
        popl    %eax
        popl    %ecx
        ret

#if !defined(SHMO_STATIC)
        .section .drectve, "yn"
        .ascii  " -export:_chkstk -export:__chkstk_ms"
#endif

#else

#if !defined(SHMO_STATIC)
        .section .drectve, "yn"
        .ascii  " -export:__chkstk"
#endif

#endif

#endif
