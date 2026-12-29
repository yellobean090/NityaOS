/* vga.c - a real terminal driver instead of one-shot fixed-position prints.
 * Tracks cursor position, handles newlines, and scrolls when the screen fills.
 * This is what lets us print exception messages from anywhere in the kernel.
 */

#include "vga.h"
#include "io.h"

static uint16_t* const VGA_MEMORY = (uint16_t*) 0xB8000;
static const int VGA_WIDTH = 80;
static const int VGA_HEIGHT = 25;

static int cursor_row = 0;
static int cursor_col = 0;
static uint8_t current_color = 0x0A; /* light green on black */

/* Rows outside [scroll_top, scroll_bottom] are never touched by
 * scrolling - defaults to the full screen. */
static int scroll_top = 0;
static int scroll_bottom = 24; /* set properly once VGA_HEIGHT is known below */

static inline uint16_t vga_entry(char c, uint8_t color) {
    /* c is `char`, which is SIGNED on this target. Any glyph >= 0x80
     * (box-drawing characters, extended CP437) has its top bit set, so
     * widening straight to uint16_t sign-extends it - e.g. 0xC4 becomes
     * 0xFFC4 instead of 0x00C4, and ORing that with the color byte
     * corrupts it (every high bit already set means the color gets
     * OR'd into oblivion - typically ends up white-on-white). Casting
     * through uint8_t first forces zero-extension instead. */
    return (uint16_t) (uint8_t) c | (uint16_t) color << 8;
}

/* Moves the blinking hardware cursor to match where we're actually
 * printing. Without this, the cursor stays wherever GRUB left it
 * (usually top-left) no matter where text is written - the CPU writing
 * to VGA memory and the hardware cursor are two totally separate things
 * that just happen to look connected on a normal terminal. */
static void vga_update_cursor(void) {
    uint16_t pos = cursor_row * VGA_WIDTH + cursor_col;

    outb(0x3D4, 0x0F);              /* cursor location low byte register */
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);              /* cursor location high byte register */
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void vga_set_color(uint8_t fg, uint8_t bg) {
    current_color = fg | (bg << 4);
}

void vga_clear(void) {
    for (int y = 0; y < VGA_HEIGHT; y++) {
        for (int x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[y * VGA_WIDTH + x] = vga_entry(' ', current_color);
        }
    }
    cursor_row = 0;
    cursor_col = 0;
    vga_update_cursor();
}

void vga_init(void) {
    vga_clear();
}

static void vga_scroll(void) {
    /* Shift every line within [scroll_top, scroll_bottom] up by one,
     * drop the top line of the region. Rows outside the region (e.g. a
     * GUI desktop above a reserved console footer) are never touched. */
    for (int y = scroll_top + 1; y <= scroll_bottom; y++) {
        for (int x = 0; x < VGA_WIDTH; x++) {
            VGA_MEMORY[(y - 1) * VGA_WIDTH + x] = VGA_MEMORY[y * VGA_WIDTH + x];
        }
    }
    for (int x = 0; x < VGA_WIDTH; x++) {
        VGA_MEMORY[scroll_bottom * VGA_WIDTH + x] = vga_entry(' ', current_color);
    }
    cursor_row = scroll_bottom;
}

static void vga_putc_impl(char c) {
    if (c == '\n') {
        cursor_col = 0;
        cursor_row++;
    } else if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
        } else if (cursor_row > 0) {
            cursor_row--;
            cursor_col = VGA_WIDTH - 1;
        }
        VGA_MEMORY[cursor_row * VGA_WIDTH + cursor_col] = vga_entry(' ', current_color);
    } else {
        VGA_MEMORY[cursor_row * VGA_WIDTH + cursor_col] = vga_entry(c, current_color);
        cursor_col++;
        if (cursor_col >= VGA_WIDTH) {
            cursor_col = 0;
            cursor_row++;
        }
    }

    if (cursor_row > scroll_bottom) {
        vga_scroll();
    }

    vga_update_cursor();
}

/* Once there's more than one task, more than one of them can call vga_putc
 * or vga_print, and the timer can preempt one mid-write and hand the
 * screen to another. Without this, two tasks printing around the same
 * time would interleave into garbled output and a corrupted cursor
 * position. pushfd/popfd (not a bare sti) so this nests correctly even
 * if it's ever called from somewhere that already had interrupts off. */
void vga_putc(char c) {
    uint32_t flags;
    __asm__ volatile ("pushfl\n\tpop %0\n\tcli" : "=r"(flags) : : "memory");
    vga_putc_impl(c);
    __asm__ volatile ("push %0\n\tpopfl" : : "r"(flags) : "memory", "cc");
}

void vga_print(const char* str) {
    uint32_t flags;
    __asm__ volatile ("pushfl\n\tpop %0\n\tcli" : "=r"(flags) : : "memory");
    for (int i = 0; str[i] != '\0'; i++) {
        vga_putc_impl(str[i]);
    }
    __asm__ volatile ("push %0\n\tpopfl" : : "r"(flags) : "memory", "cc");
}

void vga_print_hex(uint32_t n) {
    char hex_chars[] = "0123456789ABCDEF";
    char buf[11] = "0x00000000";
    for (int i = 9; i >= 2; i--) {
        buf[i] = hex_chars[n & 0xF];
        n >>= 4;
    }
    vga_print(buf);
}

/* Overlay drawing (GUI windows, mouse cursor) needs to poke individual
 * cells directly - vga_putc's cursor/scroll/newline bookkeeping would
 * actively get in the way here, so these bypass it entirely. Same
 * interrupt-safety convention as above, since the mouse driver calls
 * these from IRQ context. */
void vga_put_char_at(int x, int y, char c, uint8_t color) {
    if (x < 0 || x >= VGA_TEXT_WIDTH || y < 0 || y >= VGA_TEXT_HEIGHT) {
        return;
    }
    uint32_t flags;
    __asm__ volatile ("pushfl\n\tpop %0\n\tcli" : "=r"(flags) : : "memory");
    VGA_MEMORY[y * VGA_WIDTH + x] = vga_entry(c, color);
    __asm__ volatile ("push %0\n\tpopfl" : : "r"(flags) : "memory", "cc");
}

void vga_get_char_at(int x, int y, char* out_c, uint8_t* out_color) {
    if (x < 0 || x >= VGA_TEXT_WIDTH || y < 0 || y >= VGA_TEXT_HEIGHT) {
        *out_c = ' ';
        *out_color = 0x0A;
        return;
    }
    uint16_t cell = VGA_MEMORY[y * VGA_WIDTH + x];
    *out_c = (char) (cell & 0xFF);
    *out_color = (uint8_t) ((cell >> 8) & 0xFF);
}

void vga_set_cursor(int row, int col) {
    if (row < 0) row = 0;
    if (row >= VGA_TEXT_HEIGHT) row = VGA_TEXT_HEIGHT - 1;
    if (col < 0) col = 0;
    if (col >= VGA_TEXT_WIDTH) col = VGA_TEXT_WIDTH - 1;
    cursor_row = row;
    cursor_col = col;
    vga_update_cursor();
}

void vga_set_scroll_region(int top, int bottom) {
    if (top < 0) top = 0;
    if (bottom >= VGA_HEIGHT) bottom = VGA_HEIGHT - 1;
    if (top > bottom) return;
    scroll_top = top;
    scroll_bottom = bottom;
}
