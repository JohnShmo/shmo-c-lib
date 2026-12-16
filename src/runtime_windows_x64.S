/*
 * The stack probe function of the runtime library for Clang and GCC on 64-bit Windows.
 *
 * Windows gives a page to the stack when the code first touches the guard page below the
 * stack. A function that has a stack frame of one page or more first calls the probe function.
 * The size of the frame is in rax. The function touches each page of the frame from the top,
 * and it changes no register. The caller then moves the stack pointer.
 *
 * Clang calls the function __chkstk, and GCC calls it ___chkstk_ms. The two names are one
 * function. The section .drectve tells the linker to export both names.
 *
 * The file runtime_windows_msvc_x64.asm defines __chkstk for MSVC.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_WINDOWS && PLATFORM_ARCH_X64

        .text
        .globl  __chkstk
        .globl  ___chkstk_ms
        .def    __chkstk; .scl 2; .type 32; .endef
        .def    ___chkstk_ms; .scl 2; .type 32; .endef
__chkstk:
___chkstk_ms:
        pushq   %rcx
        pushq   %rax
        cmpq    $0x1000, %rax
        leaq    24(%rsp), %rcx
        jb      2f
1:
        subq    $0x1000, %rcx
        orq     $0, (%rcx)
        subq    $0x1000, %rax
        cmpq    $0x1000, %rax
        ja      1b
2:
        subq    %rax, %rcx
        orq     $0, (%rcx)
        popq    %rax
        popq    %rcx
        ret

#if !defined(SHMO_STATIC)
        .section .drectve, "yn"
        .ascii  " -export:__chkstk -export:___chkstk_ms"
#endif

#endif
