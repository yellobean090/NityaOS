/* kernel.c - kernel entry point. */

#include "vga.h"
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "keyboard.h"
#include "multiboot.h"
#include "pmm.h"
#include "paging.h"
#include "heap.h"
#include "shell.h"
#include "pit.h"
#include "task.h"
#include "mouse.h"
#include "gui.h"
#include "cpuid.h"
#include "pci.h"
#include "e1000.h"

extern uint32_t kernel_start;
extern uint32_t kernel_end;

static void print_hex_byte(uint8_t b) {
    const char* hex = "0123456789ABCDEF";
    vga_putc(hex[(b >> 4) & 0xF]);
    vga_putc(hex[b & 0xF]);
}

/* Two deliberately dumb background tasks, just to make preemption visible:
 * each spins polling the tick count and prints a line on its own cadence.
 * They interleave with the shell (task 0) without you ever having to
 * press a key to make that happen - that's the point. */
static void task_beeper_entry(void) {
    uint32_t last = pit_get_ticks();
    for (;;) {
        uint32_t now = pit_get_ticks();
        if (now - last >= 100) { /* ~2s at 50Hz */
            last = now;
            vga_print("[task A] still here\n");
        }
    }
}

static void task_dots_entry(void) {
    uint32_t last = pit_get_ticks();
    for (;;) {
        uint32_t now = pit_get_ticks();
        if (now - last >= 150) { /* ~3s at 50Hz */
            last = now;
            vga_print("[task B] heartbeat\n");
        }
    }
}

/* Embedded in the binary on purpose: `strings myos.bin | grep NityaOS`
 * finds it even in a build where someone has edited out the boot banner
 * and the `about` command. `used` stops the compiler discarding it. */
__attribute__((used))
const char nityaos_signature[] =
    "NityaOS - created by yellobean090 (YelloBean Studio) - "
    "https://github.com/yellobean090/NityaOS - MIT License";

void kernel_main(uint32_t magic, uint32_t mbi_addr) {
    vga_init();
    vga_set_color(0x0E, 0x00);
    vga_print("  _   _ _ _             ___  ____  \n");
    vga_print(" | \\ | (_) |_ _   _  __/ _ \\/ ___| \n");
    vga_print(" |  \\| | | __| | | |/ _` | | \\___ \\ \n");
    vga_print(" | |\\  | | |_| |_| | (_| | |_| |__) |\n");
    vga_print(" |_| \\_|_|\\__|\\__, |\\__,_|\\___/____/ \n");
    vga_print("                |___/                  \n");
    vga_set_color(0x0A, 0x00);
    vga_print(" by yellobean090 | github.com/yellobean090/NityaOS\n\n");

    gdt_init();
    vga_print("[ok] GDT loaded\n");

    idt_init();
    vga_print("[ok] IDT loaded, 32 CPU exceptions + 16 IRQ gates registered\n");

    pic_remap();
    vga_print("[ok] PIC remapped (IRQs now on vectors 32-47)\n");

    keyboard_init();
    vga_print("[ok] Keyboard driver installed on IRQ1\n\n");

    mouse_init();
    vga_print("[ok] PS/2 mouse driver installed on IRQ12\n\n");

    struct cpu_info cpu;
    cpuid_detect(&cpu);
    vga_print("[ok] CPU detected: ");
    vga_print(cpu.vendor);
    vga_print("\n");
    if (cpu.has_brand_string) {
        vga_print("     ");
        vga_print(cpu.brand);
        vga_print("\n");
    }
    vga_print("     Family: ");
    vga_print_hex(cpu.family);
    vga_print("  Model: ");
    vga_print_hex(cpu.model);
    vga_print("  Stepping: ");
    vga_print_hex(cpu.stepping);
    vga_print("\n");
    vga_print("     Features: ");
    if (cpu.has_fpu)   vga_print("FPU ");
    if (cpu.has_tsc)   vga_print("TSC ");
    if (cpu.has_mmx)   vga_print("MMX ");
    if (cpu.has_sse)   vga_print("SSE ");
    if (cpu.has_sse2)  vga_print("SSE2 ");
    if (cpu.has_sse3)  vga_print("SSE3 ");
    if (cpu.has_sse4_1) vga_print("SSE4.1 ");
    if (cpu.has_sse4_2) vga_print("SSE4.2 ");
    if (cpu.has_avx)   vga_print("AVX ");
    vga_print("\n");
    if (cpu.has_hypervisor) {
        vga_print("     Running under a hypervisor (VM detected)\n");
    }
    vga_print("\n");

    if (magic != MULTIBOOT_BOOTLOADER_MAGIC) {
        vga_set_color(0x0C, 0x00);
        vga_print("Not booted by a Multiboot bootloader - halting.\n");
        for (;;) { __asm__ volatile ("cli; hlt"); }
    }

    struct multiboot_info* mbi = (struct multiboot_info*) mbi_addr;
    pmm_init(mbi, (uint32_t) &kernel_start, (uint32_t) &kernel_end);

    vga_print("[ok] Physical memory manager initialized\n");
    vga_print("     Total RAM: ");
    vga_print_hex((mbi->mem_upper + 1024) / 1024);
    vga_print(" MB, Total frames: ");
    vga_print_hex(pmm_get_total_frame_count());
    vga_print(", Free frames: ");
    vga_print_hex(pmm_get_free_frame_count());
    vga_print("\n\n");

    /* Prove alloc/free actually works: grab three frames, show their
     * addresses (should be 4KB apart), free the middle one, then show
     * the free count went back up by exactly one. */
    vga_print("Allocating 3 frames...\n");
    uint32_t f1 = pmm_alloc_frame();
    uint32_t f2 = pmm_alloc_frame();
    uint32_t f3 = pmm_alloc_frame();
    vga_print("  frame 1: "); vga_print_hex(f1); vga_print("\n");
    vga_print("  frame 2: "); vga_print_hex(f2); vga_print("\n");
    vga_print("  frame 3: "); vga_print_hex(f3); vga_print("\n");
    vga_print("Free frames now: "); vga_print_hex(pmm_get_free_frame_count()); vga_print("\n\n");

    vga_print("Freeing frame 2...\n");
    pmm_free_frame(f2);
    vga_print("Free frames now: "); vga_print_hex(pmm_get_free_frame_count()); vga_print("\n\n");

    paging_init();
    vga_print("[ok] Paging enabled (first 16MB identity-mapped)\n\n");

    struct pci_device nic = pci_find_by_class(0x02, 0x00); /* network controller, ethernet */
    if (nic.found) {
        vga_print("[ok] NIC found on PCI bus: vendor ");
        vga_print_hex(nic.vendor_id);
        vga_print(" device ");
        vga_print_hex(nic.device_id);
        vga_print("\n");

        if (e1000_init(&nic)) {
            uint8_t mac[6];
            e1000_get_mac(mac);
            vga_print("     MAC: ");
            for (int i = 0; i < 6; i++) {
                print_hex_byte(mac[i]);
                if (i < 5) vga_print(":");
            }
            vga_print("\n     Link: ");
            vga_print(e1000_link_up() ? "up" : "down");
            vga_print("\n\n");
        } else {
            vga_print("     (not an Intel E1000 - no driver for this one yet)\n\n");
        }
    } else {
        vga_print("[--] No network controller found on the PCI bus\n\n");
    }

    heap_init();
    vga_print("[ok] Heap initialized (1MB)\n\n");

    vga_print("Allocating 3 blocks: 64 bytes, 128 bytes, 32 bytes...\n");
    void* a = kmalloc(64);
    void* b = kmalloc(128);
    void* c = kmalloc(32);
    vga_print("  block a: "); vga_print_hex((uint32_t) a); vga_print("\n");
    vga_print("  block b: "); vga_print_hex((uint32_t) b); vga_print("\n");
    vga_print("  block c: "); vga_print_hex((uint32_t) c); vga_print("\n");
    vga_print("Free heap bytes: "); vga_print_hex((uint32_t) heap_get_free_bytes()); vga_print("\n\n");

    vga_print("Freeing block b, then allocating 100 bytes (should reuse that space)...\n");
    kfree(b);
    void* d = kmalloc(100);
    vga_print("  block d: "); vga_print_hex((uint32_t) d); vga_print("\n");
    vga_print("Free heap bytes: "); vga_print_hex((uint32_t) heap_get_free_bytes()); vga_print("\n\n");

    vga_print("Interrupts enabled.\n");

    pit_init(50);
    tasking_init();
    task_create("beeper", task_beeper_entry);
    task_create("dots", task_dots_entry);
    vga_print("[ok] Timer at 50Hz, scheduler running, 2 background tasks created\n");

    __asm__ volatile ("sti");

    /* Clear the boot log and switch to a "desktop" layout: two windows
     * drawn via raw cell writes (so they're immune to the shell's
     * scrolling), with the shell prompt repositioned safely below them
     * so typing commands later won't scroll straight through the GUI. */
    vga_clear();
    vga_set_color(0x0F, 0x00);
    vga_print("NityaOS by yellobean090 - click titlebar to focus, [X] to close\n\n");
    gui_init();
    vga_set_cursor(21, 0);
    vga_set_scroll_region(21, 24);
    vga_set_color(0x0A, 0x00);

    shell_init();

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
