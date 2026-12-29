; irq.s - stubs for hardware IRQs (remapped to interrupts 32-47).
; Same pattern as isr.s: push a dummy error code + interrupt number,
; then jump to a common handler that builds the same `registers` struct.

%macro IRQ 2
global irq%1
irq%1:
    cli
    push dword 0     ; dummy error code, hardware IRQs don't have one
    push dword %2     ; interrupt number (32 + IRQ line)
    jmp irq_common_stub
%endmacro

IRQ 0, 32   ; Timer
IRQ 1, 33   ; Keyboard
IRQ 2, 34   ; Cascade (never fires directly)
IRQ 3, 35   ; COM2
IRQ 4, 36   ; COM1
IRQ 5, 37   ; LPT2
IRQ 6, 38   ; Floppy
IRQ 7, 39   ; LPT1
IRQ 8, 40   ; CMOS real-time clock
IRQ 9, 41
IRQ 10, 42
IRQ 11, 43
IRQ 12, 44  ; PS/2 mouse
IRQ 13, 45  ; FPU
IRQ 14, 46  ; Primary ATA
IRQ 15, 47  ; Secondary ATA

extern irq_handler

irq_common_stub:
    pusha

    mov ax, ds
    push eax

    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp
    call irq_handler
    add esp, 4

    pop eax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa
    add esp, 8
    sti
    iret

section .note.GNU-stack noalloc noexec nowrite progbits
