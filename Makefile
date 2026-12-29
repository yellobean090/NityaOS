CC = gcc
AS = nasm
CFLAGS = -m32 -ffreestanding -fno-pie -fno-stack-protector -nostdlib -Wall -Wextra -Iinclude -c
ASFLAGS = -f elf32
LDFLAGS = -m elf_i386 -T linker.ld -nostdlib

OBJS = build/boot.o build/isr_asm.o build/irq_asm.o build/task_switch.o build/kernel.o build/vga.o build/gdt.o build/idt.o build/isr.o build/pic.o build/irq.o build/keyboard.o build/pmm.o build/paging.o build/heap.o build/shell.o build/pit.o build/task.o build/mouse.o build/gui.o build/cpuid.o build/pci.o build/e1000.o

all: build/myos.bin

build:
	mkdir -p build

build/boot.o: boot/boot.s | build
	$(AS) $(ASFLAGS) boot/boot.s -o build/boot.o

build/isr_asm.o: boot/isr.s | build
	$(AS) $(ASFLAGS) boot/isr.s -o build/isr_asm.o

build/irq_asm.o: boot/irq.s | build
	$(AS) $(ASFLAGS) boot/irq.s -o build/irq_asm.o

build/task_switch.o: boot/task_switch.s | build
	$(AS) $(ASFLAGS) boot/task_switch.s -o build/task_switch.o

build/kernel.o: src/kernel.c | build
	$(CC) $(CFLAGS) src/kernel.c -o build/kernel.o

build/vga.o: src/vga.c | build
	$(CC) $(CFLAGS) src/vga.c -o build/vga.o

build/gdt.o: src/gdt.c | build
	$(CC) $(CFLAGS) src/gdt.c -o build/gdt.o

build/idt.o: src/idt.c | build
	$(CC) $(CFLAGS) src/idt.c -o build/idt.o

build/isr.o: src/isr.c | build
	$(CC) $(CFLAGS) src/isr.c -o build/isr.o

build/pic.o: src/pic.c | build
	$(CC) $(CFLAGS) src/pic.c -o build/pic.o

build/irq.o: src/irq.c | build
	$(CC) $(CFLAGS) src/irq.c -o build/irq.o

build/keyboard.o: src/keyboard.c | build
	$(CC) $(CFLAGS) src/keyboard.c -o build/keyboard.o

build/pmm.o: src/pmm.c | build
	$(CC) $(CFLAGS) src/pmm.c -o build/pmm.o

build/paging.o: src/paging.c | build
	$(CC) $(CFLAGS) src/paging.c -o build/paging.o

build/heap.o: src/heap.c | build
	$(CC) $(CFLAGS) src/heap.c -o build/heap.o

build/shell.o: src/shell.c | build
	$(CC) $(CFLAGS) src/shell.c -o build/shell.o

build/pit.o: src/pit.c | build
	$(CC) $(CFLAGS) src/pit.c -o build/pit.o

build/task.o: src/task.c | build
	$(CC) $(CFLAGS) src/task.c -o build/task.o

build/mouse.o: src/mouse.c | build
	$(CC) $(CFLAGS) src/mouse.c -o build/mouse.o

build/gui.o: src/gui.c | build
	$(CC) $(CFLAGS) src/gui.c -o build/gui.o

build/cpuid.o: src/cpuid.c | build
	$(CC) $(CFLAGS) src/cpuid.c -o build/cpuid.o

build/pci.o: src/pci.c | build
	$(CC) $(CFLAGS) src/pci.c -o build/pci.o

build/e1000.o: src/e1000.c | build
	$(CC) $(CFLAGS) src/e1000.c -o build/e1000.o

build/myos.bin: $(OBJS) linker.ld
	ld $(LDFLAGS) -o build/myos.bin $(OBJS)

iso: build/myos.bin
	mkdir -p isodir/boot/grub
	cp build/myos.bin isodir/boot/myos.bin
	cp grub.cfg isodir/boot/grub/grub.cfg
	grub-mkrescue -o myos.iso isodir 2>/dev/null

run: iso
	qemu-system-i386 -cdrom myos.iso

clean:
	rm -rf build isodir myos.iso

.PHONY: all iso run clean
