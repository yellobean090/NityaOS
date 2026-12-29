#ifndef VGA_H
#define VGA_H

#include <stdint.h>

#define VGA_TEXT_WIDTH  80
#define VGA_TEXT_HEIGHT 25

void vga_init(void);
void vga_clear(void);
void vga_putc(char c);
void vga_print(const char* str);
void vga_print_hex(uint32_t n);
void vga_set_color(uint8_t fg, uint8_t bg);

/* Directly repositions the cursor without printing anything - unlike
 * vga_print("\n"...), this can never trigger a scroll, which matters
 * once there's a GUI overlay on screen that a scroll would wreck. */
void vga_set_cursor(int row, int col);

/* Confines scrolling to rows [top, bottom] instead of the whole screen.
 * Anything above `top` (a GUI desktop, say) is then immune to being
 * dragged upward by console output below it. Defaults to the full
 * screen (0, VGA_TEXT_HEIGHT-1) until this is called. */
void vga_set_scroll_region(int top, int bottom);

/* Raw cell access, bypassing the scrolling-terminal cursor entirely.
 * For overlay drawing (GUI windows, mouse cursor) that needs to poke
 * specific cells without disturbing where the next vga_print() lands. */
void vga_put_char_at(int x, int y, char c, uint8_t color);
void vga_get_char_at(int x, int y, char* out_c, uint8_t* out_color);

#endif
