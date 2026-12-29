/* irq.c - dispatches hardware interrupts to registered driver handlers.
 * Lets keyboard.c (and later, a timer/mouse/etc driver) hook IRQ1 without
 * this file needing to know anything about keyboards specifically.
 */

#include "irq.h"
#include "pic.h"

static irq_handler_t irq_routines[16] = { 0 };

void irq_install_handler(int irq, irq_handler_t handler) {
    irq_routines[irq] = handler;
}

void irq_uninstall_handler(int irq) {
    irq_routines[irq] = 0;
}

void irq_handler(struct registers* regs) {
    int irq_line = regs->int_no - 32;

    /* EOI goes out before the handler runs, not after. If the handler is
     * the timer's and it triggers a task switch, control doesn't return
     * here until this task is scheduled again - which could be a while.
     * The PIC needs its acknowledgment now, not whenever that happens,
     * or IRQ lines at or below this priority stay blocked in the
     * meantime. */
    pic_send_eoi(irq_line);

    if (irq_routines[irq_line] != 0) {
        irq_routines[irq_line](regs);
    }
}
