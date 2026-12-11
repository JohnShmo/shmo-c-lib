; The thread-local symbol of a Windows image for MSVC on 32-bit x86.
;
; Code for a thread-local object reads the list of thread-local blocks of its thread. MSVC
; gives the position of that list in the thread data as the address of the symbol __tls_array.
; The C runtime library usually supplies the symbol.
;
; The library and the start library have this file. The file image_windows_x86.S defines the
; same symbol for Clang.

        .686
        .model  flat

        public  __tls_array
__tls_array equ 2Ch

        end
