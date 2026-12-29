#ifndef PCI_H
#define PCI_H

#include <stdint.h>

struct pci_device {
    uint8_t bus, slot, func;
    uint16_t vendor_id, device_id;
    uint8_t class_code, subclass;
    uint32_t bar0;
    int found;
};

/* Scans every bus/slot/function looking for a device matching the given
 * class/subclass (e.g. 0x02, 0x00 = Ethernet controller). Returns the
 * first match with .found = 1, or .found = 0 if nothing matched. */
struct pci_device pci_find_by_class(uint8_t class_code, uint8_t subclass);

#endif
