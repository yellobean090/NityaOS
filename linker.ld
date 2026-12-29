ENTRY(_start)

SECTIONS
{
    /* Kernels conventionally load at 1MB - below this is reserved/legacy
       memory (BIOS, VGA, etc.), and GRUB expects it too. */
    . = 1M;
    kernel_start = .;

    .multiboot ALIGN(4K) : { *(.multiboot) }
    .text      ALIGN(4K) : { *(.text) }
    .rodata    ALIGN(4K) : { *(.rodata) }
    .data      ALIGN(4K) : { *(.data) }
    .bss       ALIGN(4K) : { *(COMMON) *(.bss) }

    kernel_end = .;
}
