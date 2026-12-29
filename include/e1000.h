#ifndef E1000_H
#define E1000_H

#include <stdint.h>
#include "pci.h"

/* Maps the NIC's registers and reads its identity (MAC address, link
 * state) straight from hardware. Returns 1 on success, 0 if the given
 * device doesn't look like anything we know how to talk to. */
int e1000_init(struct pci_device* dev);

int e1000_is_present(void);
void e1000_get_mac(uint8_t out[6]);
int e1000_link_up(void);

#endif
