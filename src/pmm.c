/* pmm.c - Physical Memory Manager.
 *
 * Up to now, every piece of memory we've used has been either a global
 * variable or the stack - both decided at compile time. There's been no
 * way to ask "give me some free RAM" at runtime. That's what this file
 * provides: a bitmap where each bit represents one 4KB physical page
 * ("frame"). 0 = free, 1 = used. This is the foundation everything else
 * (kmalloc, paging, process memory) will eventually sit on top of.
 */

#include "pmm.h"
#include "vga.h"

#define FRAME_SIZE 4096

/* Supports up to 256MB of RAM (65536 frames / 8 = 8192 byte bitmap).
 * Plenty for a hobby OS in QEMU; can be grown later if needed. */
#define MAX_FRAMES (256 * 1024 * 1024 / FRAME_SIZE)

static uint32_t bitmap[MAX_FRAMES / 32];
static uint32_t total_frames = 0;
static uint32_t used_frames = 0;

static inline void bitmap_set(uint32_t bit) {
    bitmap[bit / 32] |= (1 << (bit % 32));
}

static inline void bitmap_clear(uint32_t bit) {
    bitmap[bit / 32] &= ~(1 << (bit % 32));
}

static inline int bitmap_test(uint32_t bit) {
    return bitmap[bit / 32] & (1 << (bit % 32));
}

static void mark_frame_used(uint32_t addr) {
    uint32_t frame = addr / FRAME_SIZE;
    if (frame < total_frames && !bitmap_test(frame)) {
        bitmap_set(frame);
        used_frames++;
    }
}

static void mark_frame_free(uint32_t addr) {
    uint32_t frame = addr / FRAME_SIZE;
    if (frame < total_frames && bitmap_test(frame)) {
        bitmap_clear(frame);
        used_frames--;
    }
}

void pmm_init(struct multiboot_info* mbi, uint32_t kstart, uint32_t kend) {
    /* Total usable RAM ~= 1MB (conventional + legacy area) + mem_upper (KB
     * of contiguous RAM above 1MB, which is all Multiboot guarantees us
     * without walking the full memory map). */
    uint32_t total_kb = 1024 + mbi->mem_upper;
    total_frames = (total_kb * 1024) / FRAME_SIZE;
    if (total_frames > MAX_FRAMES) {
        total_frames = MAX_FRAMES;
    }

    /* Start with everything marked free... */
    for (uint32_t i = 0; i < MAX_FRAMES / 32; i++) {
        bitmap[i] = 0;
    }
    used_frames = 0;

    /* ...then reserve the first 1MB (BIOS, VGA memory, bootloader
     * structures all live down there) and the kernel image itself. */
    for (uint32_t addr = 0; addr < 0x100000; addr += FRAME_SIZE) {
        mark_frame_used(addr);
    }
    for (uint32_t addr = kstart & ~0xFFF; addr < kend; addr += FRAME_SIZE) {
        mark_frame_used(addr);
    }

    /* If GRUB gave us a detailed memory map, respect it too - anything
     * NOT marked "available" gets reserved, even above 1MB. */
    if (mbi->flags & (1 << 6)) {
        uint32_t entry_addr = mbi->mmap_addr;
        uint32_t mmap_end = mbi->mmap_addr + mbi->mmap_length;

        while (entry_addr < mmap_end) {
            struct multiboot_mmap_entry* entry =
                (struct multiboot_mmap_entry*) entry_addr;

            if (entry->type != MULTIBOOT_MEMORY_AVAILABLE) {
                uint64_t start = entry->addr;
                uint64_t end = entry->addr + entry->len;
                for (uint64_t a = start & ~0xFFF; a < end && a < total_kb * 1024ULL; a += FRAME_SIZE) {
                    mark_frame_used((uint32_t) a);
                }
            }

            entry_addr += entry->size + 4; /* size field excludes itself */
        }
    }
}

uint32_t pmm_alloc_frame(void) {
    for (uint32_t i = 0; i < total_frames; i++) {
        if (!bitmap_test(i)) {
            bitmap_set(i);
            used_frames++;
            return i * FRAME_SIZE;
        }
    }
    return 0; /* out of memory */
}

void pmm_free_frame(uint32_t frame_addr) {
    mark_frame_free(frame_addr);
}

uint32_t pmm_get_free_frame_count(void) {
    return total_frames - used_frames;
}

uint32_t pmm_get_total_frame_count(void) {
    return total_frames;
}
