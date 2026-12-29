/* heap.c - kmalloc/kfree: the first "real" dynamic allocator.
 *
 * The PMM only hands out whole 4KB frames - fine for page tables, useless
 * for "I need a 40-byte struct". This sits on top of a fixed 1MB region
 * right after the kernel image (inside our 16MB identity-mapped area) and
 * carves it into variable-sized blocks, each with a small header:
 *
 *   [header][.....usable memory.....][header][.....usable memory.....]...
 *
 * kmalloc walks the list looking for a free block big enough, and splits
 * it if there's enough room left over to be worth it. kfree marks a block
 * free again and merges it with the next block if that one's free too
 * (forward coalescing only - no "previous" pointer yet, so a block can't
 * merge backward. A known, worth-fixing-later limitation).
 */

#include "heap.h"
#include <stdint.h>

#define HEAP_SIZE (1024 * 1024) /* 1MB heap */
#define ALIGNMENT 8

typedef struct block_header {
    size_t size;              /* usable size, not including this header */
    int free;
    struct block_header* next;
} block_header_t;

static uint8_t* heap_start;
static block_header_t* first_block;

extern uint32_t kernel_end;

static inline size_t align_up(size_t n, size_t align) {
    return (n + align - 1) & ~(align - 1);
}

void heap_init(void) {
    /* Start right after the kernel image, page-aligned. Since we
     * identity-mapped the first 16MB, and the kernel itself is only a
     * few hundred KB, this comfortably fits inside mapped memory. */
    uint32_t start = ((uint32_t) &kernel_end + 0xFFF) & ~0xFFF;
    heap_start = (uint8_t*) start;

    first_block = (block_header_t*) heap_start;
    first_block->size = HEAP_SIZE - sizeof(block_header_t);
    first_block->free = 1;
    first_block->next = 0;
}

void* kmalloc(size_t size) {
    size = align_up(size, ALIGNMENT);
    block_header_t* cur = first_block;

    while (cur) {
        if (cur->free && cur->size >= size) {
            /* Split off the leftover space as a new free block, but only
             * if there's enough room to make it worthwhile - otherwise
             * we'd create tiny unusable slivers. */
            size_t leftover = cur->size - size;
            if (leftover > sizeof(block_header_t) + ALIGNMENT) {
                block_header_t* new_block =
                    (block_header_t*) ((uint8_t*) cur + sizeof(block_header_t) + size);
                new_block->size = leftover - sizeof(block_header_t);
                new_block->free = 1;
                new_block->next = cur->next;

                cur->size = size;
                cur->next = new_block;
            }
            cur->free = 0;
            return (uint8_t*) cur + sizeof(block_header_t);
        }
        cur = cur->next;
    }

    return 0; /* heap exhausted */
}

void kfree(void* ptr) {
    if (!ptr) return;

    block_header_t* block =
        (block_header_t*) ((uint8_t*) ptr - sizeof(block_header_t));
    block->free = 1;

    /* Forward coalesce: if the very next block (by address) is also
     * free, merge them into one bigger block. */
    if (block->next && block->next->free) {
        block->size += sizeof(block_header_t) + block->next->size;
        block->next = block->next->next;
    }
}

size_t heap_get_free_bytes(void) {
    size_t total = 0;
    block_header_t* cur = first_block;
    while (cur) {
        if (cur->free) total += cur->size;
        cur = cur->next;
    }
    return total;
}
