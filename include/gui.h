#ifndef GUI_H
#define GUI_H

/* Draws the initial windows and places the cursor in the center of the
 * screen. Call once, after vga_init() (and ideally after pmm/heap init,
 * since the system info window reads live stats from both). */
void gui_init(void);

/* Called by mouse.c on every completed packet. dx/dy are movement deltas
 * (already sign-corrected so +y means "down the screen"), buttons is a
 * bitmask: bit0=left, bit1=right, bit2=middle. */
void gui_handle_mouse(int dx, int dy, int buttons);

#endif
