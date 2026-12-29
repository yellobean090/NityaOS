/* paging.c - x86 paging (virtual memory).
 *
 * Up to now, every address the CPU used WAS a physical address - what the
 * program calls address 0x1000 and what's physically at 0x1000 in RAM are
 * the same thing. Paging adds a translation layer: the CPU looks up every
 * address through a page directory/table before touching real memory.
 *
 * For now we set up an "identity map" - virtual address X still maps to
 * physical address X, so nothing actually LOOKS different yet. But now
 * the mapping is explicit and any address we haven't mapped will correctly
 * page-fault (interrupt 14) instead of just working by accident. This is
 * also the required foundation for user mode later, where we'll want
 * virtual and physical addresses to differ (so every process can believe
 * it owns all of memory).
 */

#include "paging.h"

#define PAGE_PRESENT 0x1
#define PAGE_RW      0x2
#define PAGE_PCD     0x10 /* cache-disable - required for correct MMIO */

#define IDENTITY_MAP_TABLES 4  /* 4 tables x 4MB each = 16MB identity-mapped */
#define MAX_EXTRA_TABLES 4     /* reserved for on-demand mappings (MMIO, etc.) */

static uint32_t page_directory[1024] __attribute__((aligned(4096)));
static uint32_t page_tables[IDENTITY_MAP_TABLES][1024] __attribute__((aligned(4096)));
static uint32_t extra_page_tables[MAX_EXTRA_TABLES][1024] __attribute__((aligned(4096)));
static int extra_tables_used = 0;

static inline void load_page_directory(uint32_t phys_addr) {
    __asm__ volatile ("mov %0, %%cr3" : : "r" (phys_addr) : "memory");
}

static inline void enable_paging(void) {
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r" (cr0));
    cr0 |= 0x80000000; /* set the PG bit */
    __asm__ volatile ("mov %0, %%cr0" : : "r" (cr0) : "memory");
}

void paging_init(void) {
    /* Start with every directory entry marked "not present" - accessing
     * anything outside our identity-mapped range will correctly fault. */
    for (int i = 0; i < 1024; i++) {
        page_directory[i] = 0;
    }

    for (int t = 0; t < IDENTITY_MAP_TABLES; t++) {
        for (int i = 0; i < 1024; i++) {
            uint32_t phys_addr = (t * 1024 + i) * 0x1000; /* 4KB per page */
            page_tables[t][i] = phys_addr | PAGE_PRESENT | PAGE_RW;
        }
        page_directory[t] = ((uint32_t) &page_tables[t]) | PAGE_PRESENT | PAGE_RW;
    }

    load_page_directory((uint32_t) &page_directory);
    enable_paging();
}

static void map_single_page(uint32_t virt_addr, uint32_t phys_addr, uint32_t flags) {
    uint32_t dir_index = virt_addr >> 22;
    uint32_t table_index = (virt_addr >> 12) & 0x3FF;

    if (!(page_directory[dir_index] & PAGE_PRESENT)) {
        /* Nothing maps this 4MB region yet - claim one of our reserved
         * extra page tables for it. (We can't just pmm_alloc_frame() a
         * table here: that frame might land above our 16MB identity
         * map, and we'd have no way to write its contents without
         * already being able to access it - the classic bootstrapping
         * problem. A small static reserve sidesteps it entirely.) */
        if (extra_tables_used >= MAX_EXTRA_TABLES) {
            return; /* out of reserved tables - would need a bigger reserve */
        }
        uint32_t* table = extra_page_tables[extra_tables_used++];
        for (int i = 0; i < 1024; i++) {
            table[i] = 0;
        }
        page_directory[dir_index] = ((uint32_t) table) | PAGE_PRESENT | PAGE_RW;
    }

    uint32_t* table = (uint32_t*) (page_directory[dir_index] & ~0xFFF);
    table[table_index] = (phys_addr & ~0xFFF) | flags;

    /* The CPU may have cached the old (not-present) translation for
     * this address - without this, it might keep faulting (or keep
     * using stale data) even though the table entry above is correct. */
    __asm__ volatile ("invlpg (%0)" : : "r" (virt_addr) : "memory");
}

void paging_identity_map_region(uint32_t phys_start, uint32_t size) {
    uint32_t start = phys_start & ~0xFFF;
    uint32_t end = (phys_start + size + 0xFFF) & ~0xFFF;
    for (uint32_t addr = start; addr < end; addr += 0x1000) {
        map_single_page(addr, addr, PAGE_PRESENT | PAGE_RW | PAGE_PCD);
    }
}
