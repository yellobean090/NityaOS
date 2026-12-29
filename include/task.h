#ifndef TASK_H
#define TASK_H

#include <stdint.h>

#define MAX_TASKS 8

/* Sets up task 0 as the currently-executing context (whatever called this -
 * normally kernel_main after it's done with one-time init) and hooks
 * schedule() to the PIT tick so switching happens automatically. Call this
 * once, after pit_init(). */
void tasking_init(void);

/* Allocates a stack and adds a new READY task. Returns the task id, or -1
 * if MAX_TASKS is already used or the stack allocation failed. `entry`
 * should never return - if it does, the task just halts forever rather
 * than corrupting the scheduler by falling off the end of its stack. */
int task_create(const char* name, void (*entry)(void));

/* Round-robins to the next ready task. Called automatically every tick
 * once tasking_init() has run - you generally don't need to call this
 * yourself. */
void schedule(void);

int task_count(void);
const char* task_name(int id);

#endif
