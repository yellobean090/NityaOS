#ifndef MULTIBOOT_H
#define MULTIBOOT_H

#include <stdint.h>

#define MULTIBOOT_BOOTLOADER_MAGIC 0x2BADB002

struct multiboot_info {
    uint32_t flags;
    uint32_t mem_lower;      /* KB of memory below 1MB */
    uint32_t mem_upper;      /* KB of memory above 1MB (up to first hole) */
    uint32_t boot_device;
    uint32_t cmdline;
    uint32_t mods_count;
    uint32_t mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length;    /* size in bytes of the memory map */
    uint32_t mmap_addr;      /* address of the first mmap entry */
    /* more fields exist but we don't need them yet */
} __attribute__((packed));

struct multiboot_mmap_entry {
    uint32_t size;           /* size of this entry, NOT including this field */
    uint64_t addr;
    uint64_t len;
    uint32_t type;           /* 1 = usable RAM, anything else = reserved/unusable */
} __attribute__((packed));

#define MULTIBOOT_MEMORY_AVAILABLE 1

#endif
