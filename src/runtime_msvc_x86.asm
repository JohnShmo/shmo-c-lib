; The helper functions of the Microsoft runtime for 32-bit x86.
;
; MSVC calls these functions for operations on 64-bit integers. Most of them get or give
; values in registers that a C function cannot use for that purpose. MSVC also expects that
; each function changes only a small set of registers. Thus the functions are in assembly,
; and they call no C function.
;
; The functions that change between integers and floating-point numbers use the x87
; instructions, because the x87 unit holds a 64-bit integer without a loss of bits.

        .686
        .xmm
        .model  flat

; A static library and its program define SHMO_STATIC. The library then exports no function.
IFDEF SHMO_STATIC
HELPER_EXPORT TEXTEQU <>
ELSE
HELPER_EXPORT TEXTEQU <export>
ENDIF

        .code

; ----------------------------------------------------------------------------------------------
; Division
; ----------------------------------------------------------------------------------------------

; Divides two unsigned 64-bit integers, one bit for each step.
;
; Entry: EDX:EAX is the dividend. EBX:ECX is the divisor.
; Exit:  EDX:EAX is the quotient. EDI:ESI is the remainder.
; Uses:  EBP.
divide_unsigned proc private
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
divide_unsigned endp

; Divides two signed 64-bit integers.
;
; Entry: EDX:EAX is the dividend. EBX:ECX is the divisor.
; Exit:  EDX:EAX is the quotient. EDI:ESI is the remainder, which has the sign of the dividend.
; Uses:  EBP.
divide_signed proc private
        mov     ebp, edx
        xor     ebp, ebx
        push    ebp                             ; Bit 31 is the sign of the quotient.
        push    edx                             ; Bit 31 is the sign of the remainder.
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
divide_signed endp

; Saves the registers that a division changes, and loads the two arguments from the stack.
DIVIDE_BEGIN macro
        push    ebx
        push    esi
        push    edi
        push    ebp
        mov     eax, dword ptr [esp + 20]
        mov     edx, dword ptr [esp + 24]
        mov     ecx, dword ptr [esp + 28]
        mov     ebx, dword ptr [esp + 32]
endm

; Restores the registers, and removes the two arguments from the stack.
DIVIDE_END macro
        pop     ebp
        pop     edi
        pop     esi
        pop     ebx
        ret     16
endm

; Restores the registers but not EBX, which holds a part of the result.
DIVIDE_END_BOTH macro
        pop     ebp
        pop     edi
        pop     esi
        add     esp, 4
        ret     16
endm

; Entry: the dividend and the divisor are on the stack.
; Exit:  EDX:EAX is the quotient. The function removes the arguments from the stack.
; Uses:  ECX.
__aulldiv proc HELPER_EXPORT
        DIVIDE_BEGIN
        call    divide_unsigned
        DIVIDE_END
__aulldiv endp

; Entry: the dividend and the divisor are on the stack.
; Exit:  EDX:EAX is the remainder. The function removes the arguments from the stack.
; Uses:  ECX.
__aullrem proc HELPER_EXPORT
        DIVIDE_BEGIN
        call    divide_unsigned
        mov     eax, esi
        mov     edx, edi
        DIVIDE_END
__aullrem endp

; Entry: the dividend and the divisor are on the stack.
; Exit:  EDX:EAX is the quotient. EBX:ECX is the remainder. The function removes the
;        arguments from the stack.
__aulldvrm proc HELPER_EXPORT
        DIVIDE_BEGIN
        call    divide_unsigned
        mov     ecx, esi
        mov     ebx, edi
        DIVIDE_END_BOTH
__aulldvrm endp

; Entry: the dividend and the divisor are on the stack.
; Exit:  EDX:EAX is the quotient. The function removes the arguments from the stack.
; Uses:  ECX.
__alldiv proc HELPER_EXPORT
        DIVIDE_BEGIN
        call    divide_signed
        DIVIDE_END
__alldiv endp

; Entry: the dividend and the divisor are on the stack.
; Exit:  EDX:EAX is the remainder. The function removes the arguments from the stack.
; Uses:  ECX.
__allrem proc HELPER_EXPORT
        DIVIDE_BEGIN
        call    divide_signed
        mov     eax, esi
        mov     edx, edi
        DIVIDE_END
__allrem endp

; Entry: the dividend and the divisor are on the stack.
; Exit:  EDX:EAX is the quotient. EBX:ECX is the remainder. The function removes the
;        arguments from the stack.
__alldvrm proc HELPER_EXPORT
        DIVIDE_BEGIN
        call    divide_signed
        mov     ecx, esi
        mov     ebx, edi
        DIVIDE_END_BOTH
__alldvrm endp

; ----------------------------------------------------------------------------------------------
; Multiplication
; ----------------------------------------------------------------------------------------------

; Entry: the two factors are on the stack.
; Exit:  EDX:EAX is the lowest 64 bits of the product. The function removes the arguments
;        from the stack.
; Uses:  ECX.
__allmul proc HELPER_EXPORT
        mov     eax, dword ptr [esp + 4]
        mul     dword ptr [esp + 12]
        mov     ecx, dword ptr [esp + 4]
        imul    ecx, dword ptr [esp + 16]
        add     edx, ecx
        mov     ecx, dword ptr [esp + 8]
        imul    ecx, dword ptr [esp + 12]
        add     edx, ecx
        ret     16
__allmul endp

; ----------------------------------------------------------------------------------------------
; Shifts
; ----------------------------------------------------------------------------------------------

; Entry: EDX:EAX is the integer. CL is the number of bit positions.
; Exit:  EDX:EAX is the integer with its bits moved to the left.
__allshl proc HELPER_EXPORT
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
__allshl endp

; Entry: EDX:EAX is the unsigned integer. CL is the number of bit positions.
; Exit:  EDX:EAX is the integer with its bits moved to the right. Zeros fill the highest bits.
__aullshr proc HELPER_EXPORT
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
__aullshr endp

; Entry: EDX:EAX is the signed integer. CL is the number of bit positions.
; Exit:  EDX:EAX is the integer with its bits moved to the right. The sign fills the highest bits.
__allshr proc HELPER_EXPORT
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
__allshr endp

; ----------------------------------------------------------------------------------------------
; Floating-point numbers to integers
; ----------------------------------------------------------------------------------------------

; Changes the number in ST(0) into a signed 64-bit integer with its fraction removed.
;
; Entry: ST(0) is the number.
; Exit:  EDX:EAX is the integer. The number is not on the x87 stack.
x87_truncate proc private
        sub     esp, 12
        fnstcw  word ptr [esp + 8]
        movzx   eax, word ptr [esp + 8]
        or      eax, 0C00h                      ; The x87 unit removes the fraction.
        mov     word ptr [esp + 10], ax
        fldcw   word ptr [esp + 10]
        fistp   qword ptr [esp]
        fldcw   word ptr [esp + 8]
        mov     eax, dword ptr [esp]
        mov     edx, dword ptr [esp + 4]
        add     esp, 12
        ret
x87_truncate endp

; Changes an f64 into an unsigned 64-bit integer with its fraction removed.
;
; Entry: the f64 is on the stack. The function changes it.
; Exit:  EDX:EAX is the integer.
f64_to_u64 proc private
        cmp     dword ptr [esp + 8], 43E00000h
        jge     f64_to_u64_large
        fld     qword ptr [esp + 4]
        jmp     x87_truncate
f64_to_u64_large:
        ; The number is 2 to the power of 63 or more, which a signed integer cannot hold.
        ; One less in the exponent gives half of the number. The integer is 2 times the result.
        sub     dword ptr [esp + 8], 00100000h
        fld     qword ptr [esp + 4]
        call    x87_truncate
        add     eax, eax
        adc     edx, edx
        ret
f64_to_u64 endp

; Entry: XMM0 is an f64.
; Exit:  EDX:EAX is the signed integer.
__dtol3 proc HELPER_EXPORT
        sub     esp, 8
        movsd   qword ptr [esp], xmm0
        fld     qword ptr [esp]
        add     esp, 8
        jmp     x87_truncate
__dtol3 endp

; Entry: XMM0 is an f32.
; Exit:  EDX:EAX is the signed integer.
__ftol3 proc HELPER_EXPORT
        sub     esp, 4
        movss   dword ptr [esp], xmm0
        fld     dword ptr [esp]
        add     esp, 4
        jmp     x87_truncate
__ftol3 endp

; Entry: XMM0 is an f64.
; Exit:  EDX:EAX is the unsigned integer.
__dtoul3_legacy proc HELPER_EXPORT
        sub     esp, 8
        movsd   qword ptr [esp], xmm0
        call    f64_to_u64
        add     esp, 8
        ret
__dtoul3_legacy endp

; Entry: XMM0 is an f32.
; Exit:  EDX:EAX is the unsigned integer.
__ftoul3_legacy proc HELPER_EXPORT
        sub     esp, 8
        movss   dword ptr [esp], xmm0
        fld     dword ptr [esp]
        fstp    qword ptr [esp]
        call    f64_to_u64
        add     esp, 8
        ret
__ftoul3_legacy endp

; ----------------------------------------------------------------------------------------------
; Integers to floating-point numbers
;
; A signed integer cannot hold an unsigned integer that has bit 63 set. For such an integer,
; the function changes half of it, and then adds one to the exponent of the result. Bit 0 of
; the half records the bit that the division removes. Thus the result has the correct rounding.
; ----------------------------------------------------------------------------------------------

; Entry: EDX:ECX is the signed integer.
; Exit:  XMM0 is the f64 that is nearest to the integer.
__ltod3 proc HELPER_EXPORT
        push    edx
        push    ecx
        fild    qword ptr [esp]
        fstp    qword ptr [esp]
        movsd   xmm0, qword ptr [esp]
        add     esp, 8
        ret
__ltod3 endp

; Entry: EDX:ECX is the signed integer.
; Exit:  XMM0 is the f32 that is nearest to the integer.
__ltof3 proc HELPER_EXPORT
        push    edx
        push    ecx
        fild    qword ptr [esp]
        fstp    dword ptr [esp]
        movss   xmm0, dword ptr [esp]
        add     esp, 8
        ret
__ltof3 endp

; Entry: EDX:ECX is the unsigned integer.
; Exit:  XMM0 is the f64 that is nearest to the integer.
__ultod3 proc HELPER_EXPORT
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
        add     dword ptr [esp + 4], 00100000h
ultod3_done:
        movsd   xmm0, qword ptr [esp]
        add     esp, 8
        ret
__ultod3 endp

; Entry: EDX:ECX is the unsigned integer.
; Exit:  XMM0 is the f32 that is nearest to the integer.
__ultof3 proc HELPER_EXPORT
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
        add     dword ptr [esp], 00800000h
ultof3_done:
        movss   xmm0, dword ptr [esp]
        add     esp, 8
        ret
__ultof3 endp

; ----------------------------------------------------------------------------------------------
; Stack probe
; ----------------------------------------------------------------------------------------------

; Windows gives a page to the stack when the code first touches the guard page below the
; stack. A function that has a stack frame of one page or more calls this function in place of
; the subtraction from ESP. The function touches each page of the frame from the top. Then it
; moves ESP down by the size, and it returns to the caller.
;
; Entry: EAX is the size of the frame.
; Exit:  ESP is lower by the size.
; Uses:  EAX.
__chkstk proc HELPER_EXPORT
        push    ecx
        lea     ecx, [esp + 8]
chkstk_page:
        cmp     eax, 1000h
        jb      chkstk_last
        sub     ecx, 1000h
        or      dword ptr [ecx], 0
        sub     eax, 1000h
        jmp     chkstk_page
chkstk_last:
        sub     ecx, eax
        or      dword ptr [ecx], 0
        mov     eax, esp
        mov     esp, ecx
        mov     ecx, dword ptr [eax]
        push    dword ptr [eax + 4]
        ret
__chkstk endp

        end
