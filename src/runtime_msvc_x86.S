/*
 * The helper functions of the Microsoft runtime for 32-bit x86, for the assembler of Clang.
 *
 * The file runtime_msvc_x86.asm has the same instructions for the assembler of Microsoft. That file
 * tells why the functions are in assembly. Change the two files together.
 *
 * Clang calls four of the functions. MSVC calls each of them. Thus a program that MSVC compiles can
 * link the libraries that Clang makes.
 *
 * In an object file, the C name _alldiv has an underscore before it. The symbol @feat.00 tells the
 * linker that this file contains no exception handlers.
 */

#include "shmo/compiler.h"

#if COMPILER_HELPERS_MSVC

        .intel_syntax noprefix

        .globl  @feat.00
        .set    @feat.00, 1

        .text

/* ---------------------------------------------------------------------------------------------
 * Division
 * ------------------------------------------------------------------------------------------ */

/*
 * Divides two unsigned 64-bit integers, one bit for each step.
 *
 * Entry: EDX:EAX is the dividend. EBX:ECX is the divisor.
 * Exit:  EDX:EAX is the quotient. EDI:ESI is the remainder.
 * Uses:  EBP.
 */
divide_unsigned:
        mov     esi, ecx
        or      esi, ebx
        jnz     divide_unsigned_start
        ud2
divide_unsigned_start:
        xor     esi, esi
        xor     edi, edi
        mov     ebp, 64
divide_unsigned_step:
        add     eax, eax
        adc     edx, edx
        adc     esi, esi
        adc     edi, edi
        cmp     edi, ebx
        jb      divide_unsigned_next
        ja      divide_unsigned_subtract
        cmp     esi, ecx
        jb      divide_unsigned_next
divide_unsigned_subtract:
        sub     esi, ecx
        sbb     edi, ebx
        inc     eax
divide_unsigned_next:
        dec     ebp
        jnz     divide_unsigned_step
        ret

/*
 * Divides two signed 64-bit integers.
 *
 * Entry: EDX:EAX is the dividend. EBX:ECX is the divisor.
 * Exit:  EDX:EAX is the quotient. EDI:ESI is the remainder, which has the sign of the dividend.
 * Uses:  EBP.
 */
divide_signed:
        mov     ebp, edx
        xor     ebp, ebx
        push    ebp                             /* Bit 31 is the sign of the quotient. */
        push    edx                             /* Bit 31 is the sign of the remainder. */
        test    edx, edx
        jns     divide_signed_divisor
        neg     edx
        neg     eax
        sbb     edx, 0
divide_signed_divisor:
        test    ebx, ebx
        jns     divide_signed_divide
        neg     ebx
        neg     ecx
        sbb     ebx, 0
divide_signed_divide:
        call    divide_unsigned
        pop     ebp
        test    ebp, ebp
        jns     divide_signed_quotient
        neg     edi
        neg     esi
        sbb     edi, 0
divide_signed_quotient:
        pop     ebp
        test    ebp, ebp
        jns     divide_signed_done
        neg     edx
        neg     eax
        sbb     edx, 0
divide_signed_done:
        ret

/* Saves the registers that a division changes, and loads the two arguments from the stack. */
        .macro  DIVIDE_BEGIN
        push    ebx
        push    esi
        push    edi
        push    ebp
        mov     eax, dword ptr [esp + 20]
        mov     edx, dword ptr [esp + 24]
        mov     ecx, dword ptr [esp + 28]
        mov     ebx, dword ptr [esp + 32]
        .endm

/* Restores the registers, and removes the two arguments from the stack. */
        .macro  DIVIDE_END
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret     16
        .endm

/* Restores the registers but not EBX, which holds a part of the result. */
        .macro  DIVIDE_END_BOTH
        pop     ebp
        pop     edi
        pop     esi
        add     esp, 4
        ret     16
        .endm

/*
 * Entry: the dividend and the divisor are on the stack.
 * Exit:  EDX:EAX is the quotient. The function removes the arguments from the stack.
 * Uses:  ECX.
 */
        .globl  __aulldiv
__aulldiv:
        DIVIDE_BEGIN
        call    divide_unsigned
        DIVIDE_END

/*
 * Entry: the dividend and the divisor are on the stack.
 * Exit:  EDX:EAX is the remainder. The function removes the arguments from the stack.
 * Uses:  ECX.
 */
        .globl  __aullrem
__aullrem:
        DIVIDE_BEGIN
        call    divide_unsigned
        mov     eax, esi
        mov     edx, edi
        DIVIDE_END

/*
 * Entry: the dividend and the divisor are on the stack.
 * Exit:  EDX:EAX is the quotient. EBX:ECX is the remainder. The function removes the
 *        arguments from the stack.
 */
        .globl  __aulldvrm
__aulldvrm:
        DIVIDE_BEGIN
        call    divide_unsigned
        mov     ecx, esi
        mov     ebx, edi
        DIVIDE_END_BOTH

/*
 * Entry: the dividend and the divisor are on the stack.
 * Exit:  EDX:EAX is the quotient. The function removes the arguments from the stack.
 * Uses:  ECX.
 */
        .globl  __alldiv
__alldiv:
        DIVIDE_BEGIN
        call    divide_signed
        DIVIDE_END

/*
 * Entry: the dividend and the divisor are on the stack.
 * Exit:  EDX:EAX is the remainder. The function removes the arguments from the stack.
 * Uses:  ECX.
 */
        .globl  __allrem
__allrem:
        DIVIDE_BEGIN
        call    divide_signed
        mov     eax, esi
        mov     edx, edi
        DIVIDE_END

/*
 * Entry: the dividend and the divisor are on the stack.
 * Exit:  EDX:EAX is the quotient. EBX:ECX is the remainder. The function removes the
 *        arguments from the stack.
 */
        .globl  __alldvrm
__alldvrm:
        DIVIDE_BEGIN
        call    divide_signed
        mov     ecx, esi
        mov     ebx, edi
        DIVIDE_END_BOTH

/* ---------------------------------------------------------------------------------------------
 * Multiplication
 * ------------------------------------------------------------------------------------------ */

/*
 * Entry: the two factors are on the stack.
 * Exit:  EDX:EAX is the lowest 64 bits of the product. The function removes the arguments
 *        from the stack.
 * Uses:  ECX.
 */
        .globl  __allmul
__allmul:
        mov     eax, dword ptr [esp + 4]
        mul     dword ptr [esp + 12]
        mov     ecx, dword ptr [esp + 4]
        imul    ecx, dword ptr [esp + 16]
        add     edx, ecx
        mov     ecx, dword ptr [esp + 8]
        imul    ecx, dword ptr [esp + 12]
        add     edx, ecx
        ret     16

/* ---------------------------------------------------------------------------------------------
 * Shifts
 * ------------------------------------------------------------------------------------------ */

/*
 * Entry: EDX:EAX is the integer. CL is the number of bit positions.
 * Exit:  EDX:EAX is the integer with its bits moved to the left.
 */
        .globl  __allshl
__allshl:
        cmp     cl, 64
        jae     allshl_all
        cmp     cl, 32
        jae     allshl_word
        shld    edx, eax, cl
        shl     eax, cl
        ret
allshl_word:
        mov     edx, eax
        xor     eax, eax
        shl     edx, cl
        ret
allshl_all:
        xor     eax, eax
        xor     edx, edx
        ret

/*
 * Entry: EDX:EAX is the unsigned integer. CL is the number of bit positions.
 * Exit:  EDX:EAX is the integer with its bits moved to the right. Zeros fill the highest bits.
 */
        .globl  __aullshr
__aullshr:
        cmp     cl, 64
        jae     aullshr_all
        cmp     cl, 32
        jae     aullshr_word
        shrd    eax, edx, cl
        shr     edx, cl
        ret
aullshr_word:
        mov     eax, edx
        xor     edx, edx
        shr     eax, cl
        ret
aullshr_all:
        xor     eax, eax
        xor     edx, edx
        ret

/*
 * Entry: EDX:EAX is the signed integer. CL is the number of bit positions.
 * Exit:  EDX:EAX is the integer with its bits moved to the right. The sign fills the highest bits.
 */
        .globl  __allshr
__allshr:
        cmp     cl, 64
        jae     allshr_all
        cmp     cl, 32
        jae     allshr_word
        shrd    eax, edx, cl
        sar     edx, cl
        ret
allshr_word:
        mov     eax, edx
        sar     edx, 31
        sar     eax, cl
        ret
allshr_all:
        sar     edx, 31
        mov     eax, edx
        ret

/* ---------------------------------------------------------------------------------------------
 * Floating-point numbers to integers
 * ------------------------------------------------------------------------------------------ */

/*
 * Changes the number in ST(0) into a signed 64-bit integer with its fraction removed.
 *
 * Entry: ST(0) is the number.
 * Exit:  EDX:EAX is the integer. The number is not on the x87 stack.
 */
x87_truncate:
        sub     esp, 12
        fnstcw  word ptr [esp + 8]
        movzx   eax, word ptr [esp + 8]
        or      eax, 0xC00                      /* The x87 unit removes the fraction. */
        mov     word ptr [esp + 10], ax
        fldcw   word ptr [esp + 10]
        fistp   qword ptr [esp]
        fldcw   word ptr [esp + 8]
        mov     eax, dword ptr [esp]
        mov     edx, dword ptr [esp + 4]
        add     esp, 12
        ret

/*
 * Changes an f64 into an unsigned 64-bit integer with its fraction removed.
 *
 * Entry: the f64 is on the stack. The function changes it.
 * Exit:  EDX:EAX is the integer.
 */
f64_to_u64:
        cmp     dword ptr [esp + 8], 0x43E00000
        jge     f64_to_u64_large
        fld     qword ptr [esp + 4]
        jmp     x87_truncate
f64_to_u64_large:
        /* The number is 2 to the power of 63 or more, which a signed integer cannot hold. */
        /* One less in the exponent gives half of the number. The integer is 2 times the result. */
        sub     dword ptr [esp + 8], 0x0100000
        fld     qword ptr [esp + 4]
        call    x87_truncate
        add     eax, eax
        adc     edx, edx
        ret

/*
 * Entry: XMM0 is an f64.
 * Exit:  EDX:EAX is the signed integer.
 */
        .globl  __dtol3
__dtol3:
        sub     esp, 8
        movsd   qword ptr [esp], xmm0
        fld     qword ptr [esp]
        add     esp, 8
        jmp     x87_truncate

/*
 * Entry: XMM0 is an f32.
 * Exit:  EDX:EAX is the signed integer.
 */
        .globl  __ftol3
__ftol3:
        sub     esp, 4
        movss   dword ptr [esp], xmm0
        fld     dword ptr [esp]
        add     esp, 4
        jmp     x87_truncate

/*
 * Entry: XMM0 is an f64.
 * Exit:  EDX:EAX is the unsigned integer.
 */
        .globl  __dtoul3_legacy
__dtoul3_legacy:
        sub     esp, 8
        movsd   qword ptr [esp], xmm0
        call    f64_to_u64
        add     esp, 8
        ret

/*
 * Entry: XMM0 is an f32.
 * Exit:  EDX:EAX is the unsigned integer.
 */
        .globl  __ftoul3_legacy
__ftoul3_legacy:
        sub     esp, 8
        movss   dword ptr [esp], xmm0
        fld     dword ptr [esp]
        fstp    qword ptr [esp]
        call    f64_to_u64
        add     esp, 8
        ret

/* ---------------------------------------------------------------------------------------------
 * Integers to floating-point numbers
 *
 * A signed integer cannot hold an unsigned integer that has bit 63 set. For such an integer,
 * the function changes half of it, and then adds one to the exponent of the result. Bit 0 of
 * the half records the bit that the division removes. Thus the result has the correct rounding.
 * ------------------------------------------------------------------------------------------ */

/*
 * Entry: EDX:ECX is the signed integer.
 * Exit:  XMM0 is the f64 that is nearest to the integer.
 */
        .globl  __ltod3
__ltod3:
        push    edx
        push    ecx
        fild    qword ptr [esp]
        fstp    qword ptr [esp]
        movsd   xmm0, qword ptr [esp]
        add     esp, 8
        ret

/*
 * Entry: EDX:ECX is the signed integer.
 * Exit:  XMM0 is the f32 that is nearest to the integer.
 */
        .globl  __ltof3
__ltof3:
        push    edx
        push    ecx
        fild    qword ptr [esp]
        fstp    dword ptr [esp]
        movss   xmm0, dword ptr [esp]
        add     esp, 8
        ret

/*
 * Entry: EDX:ECX is the unsigned integer.
 * Exit:  XMM0 is the f64 that is nearest to the integer.
 */
        .globl  __ultod3
__ultod3:
        push    edx
        push    ecx
        test    edx, edx
        js      ultod3_large
        fild    qword ptr [esp]
        fstp    qword ptr [esp]
        jmp     ultod3_done
ultod3_large:
        shr     dword ptr [esp + 4], 1
        rcr     dword ptr [esp], 1
        jnc     ultod3_half
        or      dword ptr [esp], 1
ultod3_half:
        fild    qword ptr [esp]
        fstp    qword ptr [esp]
        add     dword ptr [esp + 4], 0x0100000
ultod3_done:
        movsd   xmm0, qword ptr [esp]
        add     esp, 8
        ret

/*
 * Entry: EDX:ECX is the unsigned integer.
 * Exit:  XMM0 is the f32 that is nearest to the integer.
 */
        .globl  __ultof3
__ultof3:
        push    edx
        push    ecx
        test    edx, edx
        js      ultof3_large
        fild    qword ptr [esp]
        fstp    dword ptr [esp]
        jmp     ultof3_done
ultof3_large:
        shr     dword ptr [esp + 4], 1
        rcr     dword ptr [esp], 1
        jnc     ultof3_half
        or      dword ptr [esp], 1
ultof3_half:
        fild    qword ptr [esp]
        fstp    dword ptr [esp]
        add     dword ptr [esp], 0x0800000
ultof3_done:
        movss   xmm0, dword ptr [esp]
        add     esp, 8
        ret

#if !defined(SHMO_STATIC)
        .section .drectve, "yn"
        .ascii  " -export:__aulldiv"
        .ascii  " -export:__aullrem"
        .ascii  " -export:__aulldvrm"
        .ascii  " -export:__alldiv"
        .ascii  " -export:__allrem"
        .ascii  " -export:__alldvrm"
        .ascii  " -export:__allmul"
        .ascii  " -export:__allshl"
        .ascii  " -export:__aullshr"
        .ascii  " -export:__allshr"
        .ascii  " -export:__dtol3"
        .ascii  " -export:__ftol3"
        .ascii  " -export:__dtoul3_legacy"
        .ascii  " -export:__ftoul3_legacy"
        .ascii  " -export:__ltod3"
        .ascii  " -export:__ltof3"
        .ascii  " -export:__ultod3"
        .ascii  " -export:__ultof3"
#endif

#endif
