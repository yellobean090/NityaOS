/* task.c - cooperative-looking but actually preemptive round-robin
 * scheduling, driven by the PIT tick.
 *
 * The core trick (see task_switch.s for the mechanics): every suspended
 * task is just "in the middle of a call to context_switch." Resuming it
 * is nothing more than restoring its saved ESP and letting that call
 * return, which unwinds back up through whatever it was doing - all the
 * way up through its own IRQ handling and out through iret - exactly as
 * if it had never stopped.
 *
 * One gotcha that isn't obvious from that description: interrupt gates
 * (see idt.c's 0x8E) auto-clear IF when they fire, and IF only gets
 * restored by a matching iret. A brand new task has never been through
 * that path, so without help it would start running with interrupts
 * permanently off - dead to the timer, unable to ever be preempted again.
 * That's what task_trampoline's sti is for.
 */

#include "task.h"
#include "heap.h"
#include "vga.h"
#include "pit.h"

typedef enum { TASK_UNUSED, TASK_READY, TASK_RUNNING } task_state_t;

typedef struct {
    uint32_t esp;
    uint8_t* stack_base;
    void (*entry)(void);
    task_state_t state;
    const char* name;
} task_t;

extern void context_switch(uint32_t* old_esp_out, uint32_t new_esp);

static task_t tasks[MAX_TASKS];
static int num_tasks = 0;
static int current_task = 0;
static int tasking_enabled = 0;

#define TASK_STACK_SIZE 4096

static void task_trampoline(void) {
    __asm__ volatile ("sti");
    tasks[current_task].entry();

    /* A task function isn't supposed to return (there's nowhere sane to
     * return to - its stack has no caller). If it does anyway, halt this
     * task rather than falling through into whatever garbage is past the
     * end of its stack. */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void tasking_init(void) {
    tasks[0].state = TASK_RUNNING;
    tasks[0].name = "kernel";
    tasks[0].stack_base = 0; /* boot-time stack, not ours to free */
    num_tasks = 1;
    current_task = 0;

    pit_set_tick_hook(schedule);
    tasking_enabled = 1;
}

int task_create(const char* name, void (*entry)(void)) {
    if (num_tasks >= MAX_TASKS) {
        return -1;
    }

    uint8_t* stack = (uint8_t*) kmalloc(TASK_STACK_SIZE);
    if (!stack) {
        return -1;
    }

    uint32_t* sp = (uint32_t*)(stack + TASK_STACK_SIZE);

    /* Fabricate the frame context_switch's epilogue expects to unwind:
     * four "saved" registers (never actually used, since this task has no
     * real prior state) followed by a return address. Once popped, `ret`
     * jumps into task_trampoline as if it were resuming a call. */
    *(--sp) = (uint32_t) task_trampoline; /* return address */
    *(--sp) = 0; /* ebp */
    *(--sp) = 0; /* ebx */
    *(--sp) = 0; /* esi */
    *(--sp) = 0; /* edi */

    int id = num_tasks++;
    tasks[id].esp = (uint32_t) sp;
    tasks[id].stack_base = stack;
    tasks[id].entry = entry;
    tasks[id].state = TASK_READY;
    tasks[id].name = name;
    return id;
}

void schedule(void) {
    if (!tasking_enabled || num_tasks < 2) {
        return;
    }

    int prev = current_task;
    int next = (current_task + 1) % num_tasks;
    if (next == prev) {
        return;
    }

    tasks[prev].state = TASK_READY;
    tasks[next].state = TASK_RUNNING;
    current_task = next;

    context_switch(&tasks[prev].esp, tasks[next].esp);
}

int task_count(void) {
    return num_tasks;
}

const char* task_name(int id) {
    if (id < 0 || id >= num_tasks) {
        return "?";
    }
    return tasks[id].name;
}
