#ifndef PIT_H
#define PIT_H

#include <stdint.h>

/* Programs PIT channel 0 to fire IRQ0 at approximately `frequency` Hz and
 * installs the handler that counts ticks. 1193182 Hz is the PIT's fixed
 * input clock, so frequency must divide into that reasonably (we don't
 * round-check it - pick something like 50 or 100). */
void pit_init(uint32_t frequency);

uint32_t pit_get_ticks(void);

uint32_t pit_get_frequency(void);

/* Runs on every tick, from inside the IRQ0 handler. Used by task.c to
 * drive preemption. Only one hook - fine for a hobby kernel; revisit if
 * something else ever needs per-tick callbacks too. */
void pit_set_tick_hook(void (*hook)(void));

#endif
