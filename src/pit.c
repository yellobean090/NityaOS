/* pit.c - drives the 8253/8254 Programmable Interval Timer on IRQ0.
 * This is what makes preemption possible: without a periodic interrupt,
 * nothing would ever take the CPU away from a task that doesn't
 * voluntarily give it up.
 */

#include "pit.h"
#include "io.h"
#include "irq.h"

#define PIT_CHANNEL0_PORT 0x40
#define PIT_COMMAND_PORT  0x43
#define PIT_BASE_FREQUENCY 1193182

static volatile uint32_t tick_count = 0;
static void (*tick_hook)(void) = 0;
static uint32_t configured_frequency = 0;

static void pit_irq_handler(struct registers* regs) {
    (void) regs;
    tick_count++;
    if (tick_hook) {
        tick_hook();
    }
}

void pit_set_tick_hook(void (*hook)(void)) {
    tick_hook = hook;
}

uint32_t pit_get_ticks(void) {
    return tick_count;
}

uint32_t pit_get_frequency(void) {
    return configured_frequency;
}

void pit_init(uint32_t frequency) {
    uint32_t divisor = PIT_BASE_FREQUENCY / frequency;
    configured_frequency = frequency;

    outb(PIT_COMMAND_PORT, 0x36); /* channel 0, lobyte/hibyte access, mode 3 (square wave) */
    outb(PIT_CHANNEL0_PORT, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0_PORT, (uint8_t)((divisor >> 8) & 0xFF));

    irq_install_handler(0, pit_irq_handler);
}
