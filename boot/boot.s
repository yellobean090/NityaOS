; boot.s - Multiboot header + entry point
; GRUB looks for this header near the start of the binary to recognize
; our kernel as a valid Multiboot kernel it knows how to load.

MBALIGN     equ  1<<0
MEMINFO     equ  1<<1
FLAGS       equ  MBALIGN | MEMINFO
MAGIC       equ  0x1BADB002
CHECKSUM    equ -(MAGIC + FLAGS)

section .multiboot
align 4
    dd MAGIC
    dd FLAGS
    dd CHECKSUM

; Stack: the CPU needs a stack before we can call any C code.
section .bss
align 16
stack_bottom:
    resb 16384      ; 16 KiB stack
stack_top:

section .text
global _start
extern kernel_main
_start:
    mov esp, stack_top     ; set up the stack pointer

    ; GRUB leaves the Multiboot magic number in eax and a pointer to the
    ; Multiboot info struct (memory map, etc.) in ebx. Push them as
    ; arguments before they get clobbered by anything else.
    push ebx
    push eax
    call kernel_main        ; hand off to our C kernel

    cli                      ; if kernel_main ever returns, halt forever
.hang:
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
