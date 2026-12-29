; isr.s - one small stub per CPU exception (0-31).
;
; The CPU calls these directly on a fault/exception. Some exceptions push an
; error code onto the stack automatically, some don't - we push a dummy 0
; for the ones that don't, so every stub leaves the stack in the same shape
; for isr_common_stub to read via the `registers` struct in C.

%macro ISR_NOERR 1
global isr%1
isr%1:
    cli
    push dword 0        ; dummy error code
    push dword %1        ; interrupt number
    jmp isr_common_stub
%endmacro

%macro ISR_ERR 1
global isr%1
isr%1:
    cli
    push dword %1        ; interrupt number (error code already pushed by CPU)
    jmp isr_common_stub
%endmacro

ISR_NOERR 0   ; Divide by zero
ISR_NOERR 1   ; Debug
ISR_NOERR 2   ; Non-maskable interrupt
ISR_NOERR 3   ; Breakpoint
ISR_NOERR 4   ; Overflow
ISR_NOERR 5   ; Bound range exceeded
ISR_NOERR 6   ; Invalid opcode
ISR_NOERR 7   ; Device not available
ISR_ERR   8   ; Double fault
ISR_NOERR 9   ; Coprocessor segment overrun (legacy)
ISR_ERR   10  ; Invalid TSS
ISR_ERR   11  ; Segment not present
ISR_ERR   12  ; Stack-segment fault
ISR_ERR   13  ; General protection fault
ISR_ERR   14  ; Page fault
ISR_NOERR 15  ; Reserved
ISR_NOERR 16  ; x87 floating point exception
ISR_ERR   17  ; Alignment check
ISR_NOERR 18  ; Machine check
ISR_NOERR 19  ; SIMD floating point exception
ISR_NOERR 20  ; Virtualization exception
ISR_NOERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_ERR   30  ; Security exception
ISR_NOERR 31

extern isr_handler

isr_common_stub:
    pusha                ; save edi,esi,ebp,esp,ebx,edx,ecx,eax

    mov ax, ds
    push eax             ; save data segment

    mov ax, 0x10         ; kernel data segment selector
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp             ; pass pointer to the register struct we just built
    call isr_handler
    add esp, 4           ; pop that argument back off (cdecl caller-cleans-up)

    pop eax              ; restore original data segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa
    add esp, 8           ; clean up error code + interrupt number
    sti
    iret

section .note.GNU-stack noalloc noexec nowrite progbits
