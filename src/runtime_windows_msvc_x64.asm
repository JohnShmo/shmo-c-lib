; The stack probe function of the runtime library for MSVC on 64-bit Windows.
;
; Windows gives a page to the stack when the code first touches the guard page below the
; stack. A function that has a stack frame of one page or more first calls __chkstk. The size
; of the frame is in RAX. The function touches each page of the frame from the top, and it
; changes no register. The caller then moves the stack pointer.
;
; The file runtime_windows_x64.S defines the same function for Clang and GCC.

; A static library and its program define SHMO_STATIC. The library then exports no function.
IFDEF SHMO_STATIC
HELPER_EXPORT TEXTEQU <>
ELSE
HELPER_EXPORT TEXTEQU <export>
ENDIF

        .code

__chkstk proc HELPER_EXPORT
        push    rcx
        push    rax
        cmp     rax, 1000h
        lea     rcx, [rsp + 24]
        jb      probe_last
probe_page:
        sub     rcx, 1000h
        or      qword ptr [rcx], 0
        sub     rax, 1000h
        cmp     rax, 1000h
        ja      probe_page
probe_last:
        sub     rcx, rax
        or      qword ptr [rcx], 0
        pop     rax
        pop     rcx
        ret
__chkstk endp

        end
