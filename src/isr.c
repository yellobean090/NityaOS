/* isr.c - the C handler every exception funnels into.
 * Before this file existed, a bug (like dereferencing NULL) would just
 * triple-fault the CPU and QEMU would silently reboot - no clue what
 * happened. Now we print what went wrong and halt so you can actually
 * debug it.
 */

#include "idt.h"
#include "vga.h"

static const char* exception_messages[] = {
    "Divide By Zero",
    "Debug",
    "Non Maskable Interrupt",
    "Breakpoint",
    "Into Detected Overflow",
    "Out of Bounds",
    "Invalid Opcode",
    "No Coprocessor",
    "Double Fault",
    "Coprocessor Segment Overrun",
    "Bad TSS",
    "Segment Not Present",
    "Stack Fault",
    "General Protection Fault",
    "Page Fault",
    "Unknown Interrupt",
    "Coprocessor Fault",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating-Point Exception",
    "Virtualization Exception",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved",
    "Security Exception",
    "Reserved"
};

void isr_handler(struct registers* regs) {
    vga_set_color(0x0C, 0x00); /* red on black - this is bad news */
    vga_print("\n*** KERNEL EXCEPTION ***\n");
    vga_print(exception_messages[regs->int_no]);
    vga_print("\nInterrupt number: ");
    vga_print_hex(regs->int_no);
    vga_print("\nError code: ");
    vga_print_hex(regs->err_code);
    vga_print("\nEIP: ");
    vga_print_hex(regs->eip);

    if (regs->int_no == 14) {
        /* Page faults are special: the CPU puts the address that caused
         * the fault in CR2. Nowhere else gives you this - it's the only
         * way to know WHAT address the code was trying to reach. */
        uint32_t faulting_addr;
        __asm__ volatile ("mov %%cr2, %0" : "=r" (faulting_addr));
        vga_print("\nFaulting address (CR2): ");
        vga_print_hex(faulting_addr);
        vga_print(regs->err_code & 0x1 ? "\n(page was present - this was a protection violation)"
                                        : "\n(page was not present - nothing is mapped there)");
    }

    vga_print("\n\nSystem halted.\n");

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}
