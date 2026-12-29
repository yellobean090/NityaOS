/* mouse.c - PS/2 mouse driver.
 *
 * The mouse sits on the SAME 8042 controller chip as the keyboard, but on
 * a separate "auxiliary" port that has to be explicitly enabled - it's
 * off by default. Once enabled, it fires IRQ12 (not IRQ1) and sends data
 * as 3-byte packets rather than single scancodes:
 *
 *   byte 0: button state + sign bits for the movement in bytes 1-2
 *   byte 1: X movement since the last packet (a signed delta, not a
 *           position - the mouse has no idea where the cursor is, it
 *           only ever reports "since last time, I moved by this much")
 *   byte 2: Y movement since the last packet
 *
 * IRQ12 fires once per BYTE, not once per packet - so this driver has to
 * track which of the 3 bytes it's currently expecting.
 */

#include "mouse.h"
#include "irq.h"
#include "io.h"
#include "pic.h"
#include "gui.h"

#define PS2_DATA_PORT    0x60
#define PS2_STATUS_PORT  0x64
#define PS2_COMMAND_PORT 0x64

static uint8_t packet[3];
static int packet_index = 0;
static volatile uint32_t irq_fire_count = 0;
static volatile uint8_t last_packet[3] = {0, 0, 0};
static volatile uint32_t packet_complete_count = 0;

uint32_t mouse_get_irq_count(void) {
    return irq_fire_count;
}

void mouse_get_last_packet(uint8_t out[3]) {
    out[0] = last_packet[0];
    out[1] = last_packet[1];
    out[2] = last_packet[2];
}

uint32_t mouse_get_packet_count(void) {
    return packet_complete_count;
}

static void mouse_wait_write(void) {
    /* Bit 1 of the status register: 1 means the controller's input
     * buffer is still full - wait for it to clear before writing. */
    for (int timeout = 100000; timeout > 0; timeout--) {
        if (!(inb(PS2_STATUS_PORT) & 0x02)) return;
    }
}

static void mouse_wait_read(void) {
    /* Bit 0: 1 means there's data waiting for us to read. */
    for (int timeout = 100000; timeout > 0; timeout--) {
        if (inb(PS2_STATUS_PORT) & 0x01) return;
    }
}

static void mouse_write_cmd(uint8_t cmd) {
    mouse_wait_write();
    outb(PS2_COMMAND_PORT, 0xD4); /* "next byte goes to the mouse, not the keyboard" */
    mouse_wait_write();
    outb(PS2_DATA_PORT, cmd);
}

static uint8_t mouse_read_data(void) {
    mouse_wait_read();
    return inb(PS2_DATA_PORT);
}

static void mouse_callback(struct registers* regs) {
    (void) regs;
    irq_fire_count++;
    uint8_t data = inb(PS2_DATA_PORT);

    /* Byte 0 always has bit 3 set (a sync bit) - if what we THINK is
     * byte 0 doesn't have it set, we're out of alignment (missed a byte
     * somewhere) and should resync rather than parse garbage.
     *
     * Bit 3 alone isn't enough, though: 0xFA (the mouse's "ACK" reply to
     * a command) and 0xAA (its self-test-passed byte) both have bit 3
     * set, so a stray one arriving at a packet boundary looks like a
     * perfectly valid byte 0. Once that happens the stream stays shifted
     * by a byte forever - every later packet is internally consistent,
     * just wrong (movement on one axis gets read as the other). Neither
     * value can be a real first byte: both have BOTH overflow bits set
     * (0xC0), which no healthy mouse reports together. */
    if (packet_index == 0 && (!(data & 0x08) || data == 0xFA || data == 0xAA)) {
        return;
    }

    packet[packet_index++] = data;
    if (packet_index < 3) {
        return;
    }
    packet_index = 0;

    last_packet[0] = packet[0];
    last_packet[1] = packet[1];
    last_packet[2] = packet[2];
    packet_complete_count++;

    uint8_t flags = packet[0];

    /* Overflow bits mean the movement was too large to represent -
     * safest to just discard this packet rather than act on bad data. */
    if (flags & 0xC0) {
        return;
    }

    int dx = packet[1];
    int dy = packet[2];
    if (flags & 0x10) dx -= 256; /* sign-extend X */
    if (flags & 0x20) dy -= 256; /* sign-extend Y */

    int buttons = flags & 0x07; /* bit0=left, bit1=right, bit2=middle */

    /* PS/2 reports +Y as "moved up"; screen rows increase downward, so
     * flip it here rather than making every caller remember to. */
    gui_handle_mouse(dx, -dy, buttons);
}

void mouse_init(void) {
    /* Enable the auxiliary (mouse) device - it's off by default. */
    mouse_wait_write();
    outb(PS2_COMMAND_PORT, 0xA8);

    /* Read-modify-write the controller's configuration byte: turn on
     * IRQ12 (bit 1) and make sure the mouse clock isn't disabled (bit 5). */
    mouse_wait_write();
    outb(PS2_COMMAND_PORT, 0x20);
    uint8_t status = mouse_read_data();
    status |= 0x02;
    status &= (uint8_t) ~0x20;
    mouse_wait_write();
    outb(PS2_COMMAND_PORT, 0x60);
    mouse_wait_write();
    outb(PS2_DATA_PORT, status);

    mouse_write_cmd(0xF6); /* "set defaults" */
    mouse_read_data();      /* discard ACK (0xFA) */

    mouse_write_cmd(0xF4); /* "enable data reporting" - starts the packet stream */
    mouse_read_data();      /* discard ACK */

    /* Drain anything the controller is still holding (a late ACK, say)
     * BEFORE unmasking the IRQ. If a byte is already sitting in the
     * output buffer when the line gets unmasked, the interrupt fires
     * immediately for a byte that isn't mouse movement at all. */
    for (int i = 0; i < 16 && (inb(PS2_STATUS_PORT) & 0x01); i++) {
        inb(PS2_DATA_PORT);
    }
    packet_index = 0;

    irq_install_handler(12, mouse_callback);

    /* IRQ12 lives on the SLAVE PIC, and slave PIC interrupts only ever
     * reach the CPU by relaying through IRQ2 on the MASTER PIC (that's
     * the physical cascade wire between the two chips). If either line
     * is masked - and IRQ12 in particular is masked by default on real
     * hardware until something explicitly asks for it - the interrupt
     * can be perfectly configured and still never arrive. This exact
     * omission is why the driver initialized cleanly but never actually
     * received a single packet. */
    irq_clear_mask(2);
    irq_clear_mask(12);
}
