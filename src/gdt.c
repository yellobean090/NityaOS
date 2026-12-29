/* gdt.c - Global Descriptor Table.
 * We use a "flat" model: one code segment and one data segment, each
 * spanning the full 4GB address space. Segmentation is basically legacy
 * on x86 at this point (paging does the real work later) but the CPU
 * requires a valid GDT to be loaded before we can safely set up the IDT.
 */

#include "gdt.h"
#include <stdint.h>

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_middle;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed));

struct gdt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

#define GDT_ENTRIES 3
static struct gdt_entry gdt[GDT_ENTRIES];
static struct gdt_ptr gp;

static void gdt_set_entry(int index, uint32_t base, uint32_t limit,
                           uint8_t access, uint8_t gran) {
    gdt[index].base_low    = base & 0xFFFF;
    gdt[index].base_middle = (base >> 16) & 0xFF;
    gdt[index].base_high   = (base >> 24) & 0xFF;
    gdt[index].limit_low   = limit & 0xFFFF;
    gdt[index].granularity = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    gdt[index].access      = access;
}

/* Loads the GDTR and reloads every segment register.
 * The far jump into segment 0x08 is what actually flushes CS - it can't
 * be done any other way on x86, hence the inline asm. */
static void gdt_flush(uint32_t gdt_ptr_addr) {
    __asm__ volatile (
        "lgdt (%0)          \n"
        "mov $0x10, %%ax    \n"  /* 0x10 = data segment selector */
        "mov %%ax, %%ds     \n"
        "mov %%ax, %%es     \n"
        "mov %%ax, %%fs     \n"
        "mov %%ax, %%gs     \n"
        "mov %%ax, %%ss     \n"
        "ljmp $0x08, $1f    \n"  /* 0x08 = code segment selector */
        "1:                 \n"
        :
        : "r" (gdt_ptr_addr)
        : "eax", "memory"
    );
}

void gdt_init(void) {
    gp.limit = (sizeof(struct gdt_entry) * GDT_ENTRIES) - 1;
    gp.base  = (uint32_t) &gdt;

    gdt_set_entry(0, 0, 0, 0, 0);                /* null descriptor */
    gdt_set_entry(1, 0, 0xFFFFFFFF, 0x9A, 0xCF); /* code: base=0 limit=4GB */
    gdt_set_entry(2, 0, 0xFFFFFFFF, 0x92, 0xCF); /* data: base=0 limit=4GB */

    gdt_flush((uint32_t) &gp);
}
