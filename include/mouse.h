#ifndef MOUSE_H
#define MOUSE_H

#include <stdint.h>

/* Initializes the PS/2 auxiliary (mouse) device and installs the IRQ12
 * handler. Call after pic_remap() and irq/idt setup, same as keyboard_init. */
void mouse_init(void);
uint32_t mouse_get_irq_count(void);
void mouse_get_last_packet(uint8_t out[3]);
uint32_t mouse_get_packet_count(void);

#endif
