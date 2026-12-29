/* gui.c - a small window manager, built entirely on top of VGA text mode.
 *
 * There's no pixel framebuffer here - no bitmap font, no VBE mode
 * switching. Every "window" is just colored text cells and box-drawing
 * characters (the same CP437 glyphs VGA text mode has always supported).
 * That's a real, deliberate scope choice: it means everything below is
 * testable and correct on the very same hardware path the shell already
 * uses, without pulling in font licensing questions or BIOS/VESA mode
 * setting. A true pixel GUI is a natural (and much bigger) next step.
 *
 * The mouse cursor is the one part of this that's a bit clever: instead
 * of drawing a special cursor glyph (which would mean saving whatever
 * character used to be there and restoring it pixel-perfect later), the
 * cursor just INVERTS the color of whatever cell it's sitting on. Moving
 * the cursor away simply restores the original color. The character
 * itself is never touched, so there's nothing to get wrong.
 */

#include "gui.h"
#include "vga.h"
#include "pmm.h"
#include "heap.h"
#include "cpuid.h"

/* CP437 box-drawing characters - these are hardware character codes
 * VGA text mode has rendered correctly since the original IBM PC. */
#define BOX_TOP_LEFT     0xDA
#define BOX_TOP_RIGHT    0xBF
#define BOX_BOTTOM_LEFT  0xC0
#define BOX_BOTTOM_RIGHT 0xD9
#define BOX_HORIZONTAL   0xC4
#define BOX_VERTICAL     0xB3

typedef enum { WIN_SYSTEM_INFO, WIN_ABOUT, WIN_CPU_INFO } window_kind_t;

typedef struct {
    int x, y, w, h;
    const char* title;
    uint8_t frame_color;  /* border + title text color when NOT focused */
    uint8_t bg_color;     /* fill color for the interior */
    int visible;
    window_kind_t kind;
} window_t;

#define NUM_WINDOWS 3
static window_t windows[NUM_WINDOWS];
static int focused_window = 0;

static int cursor_x = 40;
static int cursor_y = 12;
static char cursor_saved_char = ' ';
static uint8_t cursor_saved_color = 0x0A;
static int cursor_drawn = 0;
static int prev_buttons = 0;

static int str_len(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void draw_coord_readout(void);

static void draw_text_at(int x, int y, const char* s, uint8_t color) {
    for (int i = 0; s[i] != '\0'; i++) {
        vga_put_char_at(x + i, y, s[i], color);
    }
}

static void draw_hex_at(int x, int y, uint32_t val, uint8_t color) {
    const char* hex = "0123456789ABCDEF";
    char buf[11] = "0x00000000";
    for (int i = 9; i >= 2; i--) {
        buf[i] = hex[val & 0xF];
        val >>= 4;
    }
    draw_text_at(x, y, buf, color);
}

static void draw_dec2_at(int x, int y, int val, uint8_t color) {
    if (val < 0) val = 0;
    if (val > 99) val = 99;
    char buf[3];
    buf[0] = (char) ('0' + (val / 10));
    buf[1] = (char) ('0' + (val % 10));
    buf[2] = '\0';
    draw_text_at(x, y, buf, color);
}

static void draw_window_frame(window_t* w, int focused) {
    uint8_t frame = focused ? (uint8_t) ((w->bg_color << 4) | 0x0F) : w->frame_color;

    vga_put_char_at(w->x, w->y, BOX_TOP_LEFT, frame);
    vga_put_char_at(w->x + w->w - 1, w->y, BOX_TOP_RIGHT, frame);
    vga_put_char_at(w->x, w->y + w->h - 1, BOX_BOTTOM_LEFT, frame);
    vga_put_char_at(w->x + w->w - 1, w->y + w->h - 1, BOX_BOTTOM_RIGHT, frame);

    for (int i = 1; i < w->w - 1; i++) {
        vga_put_char_at(w->x + i, w->y, BOX_HORIZONTAL, frame);
        vga_put_char_at(w->x + i, w->y + w->h - 1, BOX_HORIZONTAL, frame);
    }
    for (int i = 1; i < w->h - 1; i++) {
        vga_put_char_at(w->x, w->y + i, BOX_VERTICAL, frame);
        vga_put_char_at(w->x + w->w - 1, w->y + i, BOX_VERTICAL, frame);
        for (int j = 1; j < w->w - 1; j++) {
            vga_put_char_at(w->x + j, w->y + i, ' ', (uint8_t) (w->bg_color << 4));
        }
    }

    /* Title, overlaid onto the top border */
    draw_text_at(w->x + 2, w->y, " ", frame);
    draw_text_at(w->x + 3, w->y, w->title, frame);
    draw_text_at(w->x + 3 + 1 + str_len(w->title), w->y, " ", frame);

    /* Close button, top-right corner of the title bar */
    draw_text_at(w->x + w->w - 4, w->y, "[X]", frame);
}

static void draw_info_window_content(window_t* w) {
    uint32_t total = pmm_get_total_frame_count();
    uint32_t free = pmm_get_free_frame_count();
    uint8_t text_color = (uint8_t) ((w->bg_color << 4) | 0x0F);

    draw_text_at(w->x + 2, w->y + 2, "Frames used:", text_color);
    draw_hex_at(w->x + 15, w->y + 2, total - free, text_color);

    draw_text_at(w->x + 2, w->y + 3, "Frames free:", text_color);
    draw_hex_at(w->x + 15, w->y + 3, free, text_color);

    draw_text_at(w->x + 2, w->y + 4, "Heap free:  ", text_color);
    draw_hex_at(w->x + 15, w->y + 4, (uint32_t) heap_get_free_bytes(), text_color);
}

static int min_int(int a, int b) { return a < b ? a : b; }

static void draw_wrapped_line(int x, int y, int max_width, const char* s, int start, uint8_t color) {
    /* Draws s[start..] starting at (x,y), stopping at max_width chars
     * or the string's end - simple truncation, no word-break logic,
     * good enough for a fixed-width status window. */
    int i = 0;
    while (s[start + i] != '\0' && i < max_width) {
        vga_put_char_at(x + i, y, s[start + i], color);
        i++;
    }
}

static void draw_cpu_window_content(window_t* w) {
    struct cpu_info cpu;
    cpuid_detect(&cpu);
    uint8_t text_color = (uint8_t) ((w->bg_color << 4) | 0x0F);
    int content_width = w->w - 4;

    draw_text_at(w->x + 2, w->y + 2, "Vendor: ", text_color);
    draw_text_at(w->x + 10, w->y + 2, cpu.vendor, text_color);

    if (cpu.has_brand_string) {
        int len = 0;
        while (cpu.brand[len]) len++;
        draw_wrapped_line(w->x + 2, w->y + 3, content_width, cpu.brand, 0, text_color);
        if (len > content_width) {
            draw_wrapped_line(w->x + 2, w->y + 4, content_width, cpu.brand,
                               min_int(content_width, len), text_color);
        }
    } else {
        draw_text_at(w->x + 2, w->y + 3, "(no brand string)", text_color);
    }

    draw_text_at(w->x + 2, w->y + 5, "Family:", text_color);
    draw_dec2_at(w->x + 10, w->y + 5, (int) cpu.family, text_color);
    draw_text_at(w->x + 13, w->y + 5, "Model:", text_color);
    draw_dec2_at(w->x + 20, w->y + 5, (int) cpu.model, text_color);

    draw_text_at(w->x + 2, w->y + 7, cpu.has_hypervisor ? "Running in a VM (hypervisor)" : "Running on physical hardware", text_color);
}

static void draw_about_window_content(window_t* w) {
    uint8_t text_color = (uint8_t) ((w->bg_color << 4) | 0x0F);
    draw_text_at(w->x + 2, w->y + 2, "A hobby OS, built from", text_color);
    draw_text_at(w->x + 2, w->y + 3, "nothing but a bootloader,", text_color);
    draw_text_at(w->x + 2, w->y + 4, "some C, and some asm.", text_color);
    draw_text_at(w->x + 2, w->y + 6, "Click a titlebar to focus.", text_color);
    draw_text_at(w->x + 2, w->y + 7, "Click [X] to close.", text_color);
    draw_text_at(w->x + 2, w->y + 8, "NityaOS by yellobean090 (MIT)", text_color);
}

static void redraw_window(int index) {
    window_t* w = &windows[index];
    if (!w->visible) return;

    draw_window_frame(w, index == focused_window);

    switch (w->kind) {
        case WIN_SYSTEM_INFO: draw_info_window_content(w); break;
        case WIN_CPU_INFO:    draw_cpu_window_content(w); break;
        case WIN_ABOUT:       draw_about_window_content(w); break;
    }
}

static void hide_window(int index) {
    window_t* w = &windows[index];
    for (int i = 0; i < w->h; i++) {
        for (int j = 0; j < w->w; j++) {
            vga_put_char_at(w->x + j, w->y + i, ' ', 0x0A);
        }
    }
    w->visible = 0;
}

static void undraw_cursor(void) {
    if (cursor_drawn) {
        vga_put_char_at(cursor_x, cursor_y, cursor_saved_char, cursor_saved_color);
        cursor_drawn = 0;
    }
}

static void draw_cursor(void) {
    vga_get_char_at(cursor_x, cursor_y, &cursor_saved_char, &cursor_saved_color);
    uint8_t inverted = (uint8_t) (((cursor_saved_color & 0x0F) << 4)
                                  | ((cursor_saved_color & 0xF0) >> 4));
    vga_put_char_at(cursor_x, cursor_y, cursor_saved_char, inverted);
    cursor_drawn = 1;
}

static void handle_click(int x, int y) {
    for (int i = 0; i < NUM_WINDOWS; i++) {
        window_t* w = &windows[i];
        if (!w->visible) continue;
        if (y != w->y || x < w->x || x >= w->x + w->w) continue; /* not this window's title bar */

        int close_start = w->x + w->w - 4;
        if (x >= close_start && x < close_start + 3) {
            hide_window(i);
            if (focused_window == i) {
                focused_window = -1;
            }
            return;
        }

        if (focused_window != i) {
            int old_focus = focused_window;
            focused_window = i;
            if (old_focus >= 0) redraw_window(old_focus);
            redraw_window(i);
        }
        return;
    }
}

void gui_init(void) {
    windows[0].x = 2;
    windows[0].y = 2;
    windows[0].w = 32;
    windows[0].h = 7;
    windows[0].title = "SYSTEM INFO";
    windows[0].frame_color = 0x1F; /* white on blue */
    windows[0].bg_color = 0x01;    /* blue */
    windows[0].visible = 1;
    windows[0].kind = WIN_SYSTEM_INFO;

    windows[1].x = 40;
    windows[1].y = 10;
    windows[1].w = 34;
    windows[1].h = 10;
    windows[1].title = "ABOUT";
    windows[1].frame_color = 0x5F; /* white on magenta */
    windows[1].bg_color = 0x05;    /* magenta */
    windows[1].visible = 1;
    windows[1].kind = WIN_ABOUT;

    windows[2].x = 2;
    windows[2].y = 10;
    windows[2].w = 36;
    windows[2].h = 9;
    windows[2].title = "CPU INFO";
    windows[2].frame_color = 0x2F; /* white on green */
    windows[2].bg_color = 0x02;    /* green */
    windows[2].visible = 1;
    windows[2].kind = WIN_CPU_INFO;

    focused_window = 0;
    redraw_window(0);
    redraw_window(1);
    redraw_window(2);

    cursor_x = 40;
    cursor_y = 12;
    draw_cursor();
    draw_coord_readout();
}

static void draw_coord_readout(void) {
    uint8_t color = 0x0F;
    draw_text_at(68, 0, "X:  ", color);
    draw_dec2_at(70, 0, cursor_x, color);
    draw_text_at(74, 0, "Y:  ", color);
    draw_dec2_at(76, 0, cursor_y, color);
}

void gui_handle_mouse(int dx, int dy, int buttons) {
    int new_x = cursor_x + dx;
    int new_y = cursor_y + dy;
    if (new_x < 0) new_x = 0;
    if (new_x >= VGA_TEXT_WIDTH) new_x = VGA_TEXT_WIDTH - 1;
    if (new_y < 0) new_y = 0;
    if (new_y >= VGA_TEXT_HEIGHT) new_y = VGA_TEXT_HEIGHT - 1;

    /* Always undraw BEFORE moving or clicking, and always draw fresh
     * AFTER - never conditionally, and never skipping straight to
     * draw_cursor() while it's already drawn. That guarantee is what
     * stops the cursor from ever reading back its own inverted color
     * and inverting it a second time (which silently corrupts the
     * saved "true" color forever, leaving a wrong-colored cell behind
     * the next time the cursor moves away). A click can redraw an
     * entire window underneath the cursor; undrawing first means that
     * redraw always happens on real content, never on our overlay. */
    undraw_cursor();

    cursor_x = new_x;
    cursor_y = new_y;

    int left_down_edge = (buttons & 0x1) && !(prev_buttons & 0x1);
    if (left_down_edge) {
        handle_click(cursor_x, cursor_y);
    }
    prev_buttons = buttons;

    draw_cursor();
    draw_coord_readout();
}
