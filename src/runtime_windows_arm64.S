/*
 * The stack probe function of the runtime library for Clang on 64-bit ARM Windows.
 *
 * Windows gives a page to the stack when the code first touches the guard page below the
 * stack. A function that has a stack frame of one page or more first calls __chkstk. The size
 * of the frame, divided by 16, is in x15. The function touches each page of the frame from the
 * top. It changes only x16 and x17. The caller then moves the stack pointer.
 *
 * The section .drectve tells the linker to export the function.
 */

#include "shmo/compiler.h"

#if PLATFORM_OS_WINDOWS && PLATFORM_ARCH_ARM64

        .text
        .globl  __chkstk
        .def    __chkstk; .scl 2; .type 32; .endef
__chkstk:
        lsl     x16, x15, #4
        mov     x17, sp
1:
        sub     x17, x17, #0x1000
        subs    x16, x16, #0x1000
        ldr     xzr, [x17]
        b.gt    1b
        ret

#if !defined(SHMO_STATIC)
        .section .drectve, "yn"
        .ascii  " -export:__chkstk"
#endif

#endif
