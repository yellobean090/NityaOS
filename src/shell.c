/* shell.c - the smallest useful command line: buffers keystrokes into a
 * line, echoes them, and on Enter dispatches to a built-in command.
 *
 * Line editing lives here (not in keyboard.c) on purpose: keyboard.c's job
 * is "scancode -> ascii", nothing more. If a second consumer of keystrokes
 * ever shows up (a text editor, say), it shouldn't have to fight the shell
 * for ownership of backspace semantics.
 */

#include "shell.h"
#include "vga.h"
#include "pmm.h"
#include "heap.h"
#include "io.h"
#include "task.h"
#include "pit.h"
#include "e1000.h"

#define CMD_BUF_SIZE 128

static char cmd_buf[CMD_BUF_SIZE];
static int cmd_len = 0;

static int str_eq(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int str_starts_with(const char* s, const char* prefix) {
    while (*prefix) {
        if (*s != *prefix) return 0;
        s++;
        prefix++;
    }
    return 1;
}

static void print_prompt(void) {
    vga_set_color(0x0B, 0x00); /* cyan */
    vga_print("myos> ");
    vga_set_color(0x0A, 0x00); /* green, so typed input matches the boot log */
}

static void cmd_help(void) {
    vga_print("Commands:\n");
    vga_print("  help     - this list\n");
    vga_print("  clear    - clear the screen\n");
    vga_print("  echo X   - print X back\n");
    vga_print("  meminfo  - frame + heap usage\n");
    vga_print("  ps       - list running tasks\n");
    vga_print("  uptime   - ticks since boot\n");
    vga_print("  netinfo  - NIC MAC address + link status\n");
    vga_print("  about    - who made this\n");
    vga_print("  reboot   - reset the machine\n");
    vga_print("  halt     - stop the CPU\n");
}

static void cmd_meminfo(void) {
    uint32_t total = pmm_get_total_frame_count();
    uint32_t free = pmm_get_free_frame_count();

    vga_print("Frames: ");
    vga_print_hex(total - free);
    vga_print(" used / ");
    vga_print_hex(total);
    vga_print(" total (4KB each)\n");
    vga_print("Heap free: ");
    vga_print_hex((uint32_t)heap_get_free_bytes());
    vga_print(" bytes\n");
}

static void cmd_ps(void) {
    int n = task_count();
    vga_print("id  name\n");
    for (int i = 0; i < n; i++) {
        vga_print_hex((uint32_t) i);
        vga_print("  ");
        vga_print(task_name(i));
        vga_print("\n");
    }
}

static void cmd_uptime(void) {
    uint32_t ticks = pit_get_ticks();
    uint32_t hz = pit_get_frequency();
    vga_print("Ticks: ");
    vga_print_hex(ticks);
    if (hz > 0) {
        vga_print("  (~");
        vga_print_hex(ticks / hz);
        vga_print(" sec since boot)\n");
    } else {
        vga_print("\n");
    }
}

static void print_hex_byte(uint8_t b) {
    const char* hex = "0123456789ABCDEF";
    vga_putc(hex[(b >> 4) & 0xF]);
    vga_putc(hex[b & 0xF]);
}

static void cmd_netinfo(void) {
    if (!e1000_is_present()) {
        vga_print("No supported NIC detected.\n");
        return;
    }
    uint8_t mac[6];
    e1000_get_mac(mac);
    vga_print("E1000 NIC  MAC: ");
    for (int i = 0; i < 6; i++) {
        print_hex_byte(mac[i]);
        if (i < 5) vga_print(":");
    }
    vga_print("\nLink: ");
    vga_print(e1000_link_up() ? "up\n" : "down\n");
}

static void cmd_reboot(void) {
    vga_print("Rebooting...\n");
    /* Classic 8042 keyboard-controller trick: wait for its input buffer to
     * empty, then pulse the reset line. Works because the 8042 sits on the
     * same line as the CPU's RESET pin on real hardware (and QEMU emulates
     * that faithfully). */
    uint8_t status;
    do {
        status = inb(0x64);
    } while (status & 0x02);
    outb(0x64, 0xFE);

    /* If the controller didn't reset us (unlikely, but not impossible in
     * some emulators), don't fall through into garbage - just halt. */
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

static void cmd_about(void) {
    vga_print("NityaOS - a from-scratch x86 hobby kernel\n");
    vga_print("Created by yellobean090 (YelloBean Studio)\n");
    vga_print("github.com/yellobean090/NityaOS  (MIT License)\n");
}

static void cmd_halt(void) {
    vga_print("Halted. (safe to close the emulator)\n");
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

static void shell_execute(char* line) {
    while (*line == ' ') line++;
    if (*line == '\0') return;

    if (str_eq(line, "help")) {
        cmd_help();
    } else if (str_eq(line, "clear")) {
        vga_clear();
    } else if (str_starts_with(line, "echo") && (line[4] == ' ' || line[4] == '\0')) {
        char* arg = line + 4;
        if (*arg == ' ') arg++;
        vga_print(arg);
        vga_print("\n");
    } else if (str_eq(line, "meminfo")) {
        cmd_meminfo();
    } else if (str_eq(line, "ps")) {
        cmd_ps();
    } else if (str_eq(line, "uptime")) {
        cmd_uptime();
    } else if (str_eq(line, "netinfo")) {
        cmd_netinfo();
    } else if (str_eq(line, "about")) {
        cmd_about();
    } else if (str_eq(line, "reboot")) {
        cmd_reboot();
    } else if (str_eq(line, "halt")) {
        cmd_halt();
    } else {
        vga_print("Unknown command: ");
        vga_print(line);
        vga_print(" (try 'help')\n");
    }
}

void shell_init(void) {
    cmd_len = 0;
    vga_print("\n");
    print_prompt();
}

void shell_handle_char(char c) {
    if (c == '\n') {
        cmd_buf[cmd_len] = '\0';
        vga_putc('\n');
        shell_execute(cmd_buf);
        cmd_len = 0;
        print_prompt();
    } else if (c == '\b') {
        if (cmd_len > 0) {
            cmd_len--;
            vga_putc('\b');
        }
        /* cmd_len == 0: nothing buffered to erase, so eat the keystroke
         * rather than letting it back up into the prompt text. */
    } else {
        if (cmd_len < CMD_BUF_SIZE - 1) {
            cmd_buf[cmd_len++] = c;
            vga_putc(c);
        }
        /* else: line full, silently drop further characters until Enter. */
    }
}
