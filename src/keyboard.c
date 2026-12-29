/* keyboard.c - PS/2 keyboard driver.
 * The keyboard controller fires IRQ1 on every key press AND release.
 * It doesn't send ASCII - it sends "scancodes", raw numbers tied to
 * physical key position. We translate scancode -> ASCII with a lookup
 * table for a US QWERTY layout, tracking shift state for capitals/symbols.
 */

#include "keyboard.h"
#include "irq.h"
#include "io.h"
#include "vga.h"
#include "shell.h"

#define KEYBOARD_DATA_PORT 0x60

/* Scancode set 1: index = scancode, value = ASCII (unshifted).
 * 0 means "no printable character" (ctrl keys, function keys, etc). */
static const char scancode_ascii[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0, /* left ctrl */
    'a','s','d','f','g','h','j','k','l',';','\'','`',
    0, /* left shift */
    '\\','z','x','c','v','b','n','m',',','.','/',
    0, /* right shift */
    '*',
    0, /* alt */
    ' ', /* space */
    0, /* caps lock */
    /* rest (F-keys, numpad, etc) unused for now */
};

static const char scancode_ascii_shift[128] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,
    'A','S','D','F','G','H','J','K','L',':','"','~',
    0,
    '|','Z','X','C','V','B','N','M','<','>','?',
    0,
    '*',
    0,
    ' ',
    0,
};

static int shift_pressed = 0;

#define SCANCODE_LSHIFT_DOWN 0x2A
#define SCANCODE_RSHIFT_DOWN 0x36
#define SCANCODE_LSHIFT_UP   0xAA
#define SCANCODE_RSHIFT_UP   0xB6
#define SCANCODE_RELEASE_BIT 0x80

static void keyboard_callback(struct registers* regs) {
    (void) regs;
    uint8_t scancode = inb(KEYBOARD_DATA_PORT);

    if (scancode == SCANCODE_LSHIFT_DOWN || scancode == SCANCODE_RSHIFT_DOWN) {
        shift_pressed = 1;
        return;
    }
    if (scancode == SCANCODE_LSHIFT_UP || scancode == SCANCODE_RSHIFT_UP) {
        shift_pressed = 0;
        return;
    }

    /* Top bit set means "key released" - we only care about key presses */
    if (scancode & SCANCODE_RELEASE_BIT) {
        return;
    }

    char c = shift_pressed ? scancode_ascii_shift[scancode] : scancode_ascii[scancode];
    if (c != 0) {
        vga_set_color(0x0A, 0x00); /* back to normal green in case an
                                       exception earlier left it red */
        shell_handle_char(c); /* line editing + dispatch lives in shell.c */
    }
}

void keyboard_init(void) {
    irq_install_handler(1, keyboard_callback);
}
