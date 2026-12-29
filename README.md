# NityaOS

A small 32-bit x86 operating system kernel written from scratch in C and NASM assembly. It boots through GRUB (Multiboot 1), runs a preemptive scheduler, has a line-editing shell, a text-mode windowed desktop driven by a PS/2 mouse, and an Intel E1000 NIC driver that can read the card's MAC address and link state.

It is a learning project: small enough to read in an afternoon, and every subsystem is commented to explain *why* it works the way it does, not just what it does.

```
myos> meminfo
Frames: 0x0000011C used / 0x00007FE0 total (4KB each)
Heap free: 0x000FDEE4 bytes
myos> ps
id  name
0x00000000  kernel
0x00000001  beeper
0x00000002  dots
```

## Features

| Area | What's there |
|---|---|
| **Boot** | Multiboot 1 header, GRUB loads the kernel at 1 MB, 16 KB boot stack |
| **CPU setup** | Flat GDT, IDT with 32 exception gates + 16 IRQ gates, 8259 PIC remapped to vectors 32-47 |
| **Exceptions** | Readable fault handler (prints the exception name and halts) |
| **Memory** | Bitmap physical frame allocator (4 KB frames, parsed from the Multiboot memory map), paging with the first 16 MB identity-mapped plus on-demand MMIO mapping, kernel heap (`kmalloc`/`kfree`, first-fit with forward coalescing) |
| **Timer** | PIT on IRQ0 at 50 Hz, tick counter, uptime |
| **Multitasking** | Preemptive round-robin scheduler, one stack per task, assembly context switch, timer-driven |
| **Keyboard** | PS/2 driver, scancode set 1, shift handling |
| **Shell** | Line buffer with backspace, built-in commands (below) |
| **Mouse** | PS/2 mouse driver (IRQ12, 3-byte packets, resync logic) |
| **Desktop** | Text-mode window manager: CP437 box-drawing windows, focus on title-bar click, `[X]` to close, inverted-cell mouse cursor |
| **Hardware probing** | CPUID (vendor, brand string, family/model, feature flags, hypervisor bit), PCI bus enumeration |
| **Networking** | Intel E1000 (8254x family) driver: maps BAR0 MMIO, reads MAC address and link status. *Does not send or receive packets yet.* |

### Shell commands

| Command | What it does |
|---|---|
| `help` | List commands |
| `clear` | Clear the screen |
| `echo <text>` | Print text back |
| `meminfo` | Physical frames used/total and free heap bytes |
| `ps` | List running tasks |
| `uptime` | Timer ticks since boot (and approximate seconds) |
| `netinfo` | NIC MAC address and link status |
| `reboot` | Reset the machine via the 8042 keyboard controller |
| `about` | Show who made NityaOS |
| `halt` | Stop the CPU |

## Building and running

### Dependencies

You need a 32-bit-capable GCC, NASM, GNU ld, GRUB's `grub-mkrescue` (plus `xorriso` and `mtools`), and QEMU.

**Debian / Ubuntu**

```bash
sudo apt install build-essential nasm grub-pc-bin grub-common xorriso mtools qemu-system-x86
```

**Windows:** use WSL2 with Ubuntu and run the same command. To see the QEMU window from WSL2 you need WSLg (Windows 11 or recent Windows 10), otherwise run QEMU natively on Windows against the ISO that WSL produced.

**macOS:** the system `gcc` is clang and cannot target 32-bit ELF. Use an `i686-elf` cross-compiler (e.g. via Homebrew) and change `CC`/`LDFLAGS` in the Makefile accordingly.

### Build and run

```bash
make          # builds build/myos.bin
make iso      # builds a bootable myos.iso with GRUB
make run      # builds the ISO and boots it in QEMU
make clean    # removes build/, isodir/, and myos.iso
```

When QEMU opens, GRUB shows a one-second menu and then boots the kernel. You'll see the boot log scroll by (CPU info, memory manager, paging, PCI/NIC, heap), then the desktop appears with the shell prompt at the bottom.

### Using it

- **Keyboard:** type commands at the `myos>` prompt.
- **Mouse:** click inside the QEMU window to capture the mouse (press `Ctrl+Alt+G` to release it). Click a window's title bar to focus it, click its `[X]` to close it.
- The two background tasks (`[task A]`, `[task B]`) print a line every 2 and 3 seconds. They exist to make preemption visible: the shell stays responsive while they run.

## Project layout

```
boot/
  boot.s          Multiboot header and _start entry point
  isr.s, irq.s    Interrupt stubs (save registers, call into C)
  task_switch.s   context_switch(): swaps stacks between tasks
src/
  kernel.c        kernel_main: init order and boot log
  gdt.c idt.c     Descriptor tables
  isr.c irq.c     Exception and hardware interrupt dispatch
  pic.c pit.c     Interrupt controller and timer
  pmm.c paging.c heap.c   Memory management
  task.c          Scheduler
  keyboard.c mouse.c vga.c shell.c gui.c   Input, display, shell, desktop
  cpuid.c pci.c e1000.c   Hardware discovery and the NIC driver
include/          Headers, one per module
linker.ld         Places the kernel at 1 MB
grub.cfg          GRUB menu entry
Makefile
```

## How it works (the short version)

**Boot.** GRUB loads the kernel at 1 MB and jumps to `_start` in `boot.s` in 32-bit protected mode, passing a pointer to the Multiboot info struct. `kernel_main` then initialises, in order: VGA text output, GDT, IDT, PIC, keyboard, mouse, the physical memory manager, paging, PCI/NIC, the heap, the timer, and the scheduler, before enabling interrupts.

**Interrupts.** Every ISR/IRQ stub pushes a uniform stack frame (`struct registers` in `idt.h`) and calls a C handler. The PIC's end-of-interrupt is sent *before* the IRQ handler runs. This matters because the timer handler can context-switch away, and the EOI would otherwise be delayed until that task is next scheduled.

**Multitasking.** A suspended task is always "in the middle of a call to `context_switch`". Resuming it just means restoring its saved stack pointer and letting that call return. New tasks get a hand-built stack frame whose return address is a small trampoline that executes `sti` first, since a task that has never been through an interrupt return would otherwise start with interrupts disabled.

**Display.** Everything renders through VGA text mode (80x25). Windows are drawn with CP437 box-drawing characters and coloured cells. The mouse cursor inverts the colours of the cell it is on rather than drawing a glyph, so there is no saved background to corrupt.

## Known limitations

Worth knowing before you build on top of it:

- **Locking is minimal.** `vga_print`/`vga_putc` disable interrupts around their writes so tasks can't interleave output. The heap and the physical frame allocator are **not** protected: a task that calls `kmalloc` or `pmm_alloc_frame` can be preempted mid-update by another task doing the same. Add the same save-flags/`cli`/restore treatment before writing tasks that allocate.
- **Tasks can't exit.** There is no task teardown. If a task function returns, it halts forever, and its slot and stack are never reclaimed.
- **Heap coalescing is forward-only.** Freeing blocks in an unlucky order can fragment the heap.
- **`pmm_alloc_frame()` returns 0 on failure.** This is safe today because frame 0 is always reserved, but it is ambiguous if that ever changes.
- **`useresp`/`ss` in `struct registers`** are only valid on a privilege-level change. Everything runs in ring 0 today, so they hold stack garbage and nothing reads them.
- **Closed windows can't be reopened.** There's no taskbar or command to bring them back yet.
- **PCI scan is brute force** (256 buses x 32 slots x 8 functions). Fine under QEMU, slow on real hardware.
- **No user mode, filesystem, or disk driver.** Everything runs in ring 0.
- **Tested on QEMU only.** It has not been run on real hardware.

## Roadmap

- [ ] E1000 transmit/receive rings, then ARP and ICMP ping
- [ ] Taskbar and window reopen
- [ ] Heap and PMM locking
- [ ] Task exit and teardown
- [ ] Disk driver (ATA) and a simple filesystem
- [ ] User mode and system calls
- [ ] Pixel framebuffer (VBE) GUI

## License

MIT. See [LICENSE](LICENSE). You're free to use, modify, and redistribute NityaOS, including commercially, as long as the copyright notice and license text stay with it.

Created by **yellobean090** (YelloBean Studio). If you build on this, a credit or a link back is appreciated.
