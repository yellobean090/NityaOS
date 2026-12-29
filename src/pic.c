/* pic.c - remaps the 8259 PIC.
 *
 * By default, IRQ0-7 (hardware interrupts: timer, keyboard, etc.) fire on
 * interrupt vectors 0x08-0x0F - which is exactly where our CPU exceptions
 * (0-31) already live! A keyboard press would look identical to a "Double
 * Fault" exception to our handler. We remap the PIC so hardware IRQs use
 * vectors 32-47 (0x20-0x2F) instead, well clear of the CPU's reserved range.
 */

#include "pic.h"
#include "io.h"

#define PIC1_COMMAND 0x20
#define PIC1_DATA    0x21
#define PIC2_COMMAND 0xA0
#define PIC2_DATA    0xA1

#define ICW1_INIT    0x10
#define ICW1_ICW4    0x01
#define ICW4_8086    0x01

#define PIC_EOI      0x20

void pic_remap(void) {
    unsigned char mask1 = inb(PIC1_DATA); /* save current masks */
    unsigned char mask2 = inb(PIC2_DATA);

    outb(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    outb(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();

    outb(PIC1_DATA, 0x20); /* master PIC: IRQ0-7   -> interrupts 32-39 */
    io_wait();
    outb(PIC2_DATA, 0x28); /* slave PIC:  IRQ8-15  -> interrupts 40-47 */
    io_wait();

    outb(PIC1_DATA, 0x04); /* tell master PIC there's a slave at IRQ2 */
    io_wait();
    outb(PIC2_DATA, 0x02); /* tell slave PIC its cascade identity */
    io_wait();

    outb(PIC1_DATA, ICW4_8086);
    io_wait();
    outb(PIC2_DATA, ICW4_8086);
    io_wait();

    outb(PIC1_DATA, mask1); /* restore saved masks */
    outb(PIC2_DATA, mask2);
}

void pic_send_eoi(unsigned char irq) {
    /* Tell the PIC we're done handling this interrupt, or it will never
     * send us another one. Slave PIC needs its own EOI too if irq >= 8. */
    if (irq >= 8) {
        outb(PIC2_COMMAND, PIC_EOI);
    }
    outb(PIC1_COMMAND, PIC_EOI);
}

void irq_set_mask(unsigned char irq_line) {
    uint16_t port = irq_line < 8 ? PIC1_DATA : PIC2_DATA;
    uint8_t line = irq_line < 8 ? irq_line : irq_line - 8;
    outb(port, inb(port) | (1 << line));
}

void irq_clear_mask(unsigned char irq_line) {
    uint16_t port = irq_line < 8 ? PIC1_DATA : PIC2_DATA;
    uint8_t line = irq_line < 8 ? irq_line : irq_line - 8;
    outb(port, inb(port) & ~(1 << line));
}
