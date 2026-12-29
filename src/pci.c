/* pci.c - PCI bus enumeration.
 *
 * Every PCI device (NICs, disk controllers, the VGA card, etc.) can be
 * asked "who are you?" through a standardized mechanism: write an
 * address (bus/slot/function/register) to I/O port 0xCF8, then read the
 * answer back from 0xCFC. No probing individual hardware quirks needed -
 * this one mechanism works identically for every PCI device that's
 * ever existed, which is exactly why it's the right place to start
 * before writing a driver for any specific one.
 */

#include "pci.h"
#include "io.h"

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

static uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t address = (1u << 31)
                      | ((uint32_t) bus << 16)
                      | ((uint32_t) slot << 11)
                      | ((uint32_t) func << 8)
                      | (offset & 0xFC);
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

struct pci_device pci_find_by_class(uint8_t class_code, uint8_t subclass) {
    struct pci_device result;
    result.found = 0;

    for (uint32_t bus = 0; bus < 256; bus++) {
        for (uint32_t slot = 0; slot < 32; slot++) {
            for (uint32_t func = 0; func < 8; func++) {
                uint32_t id_reg = pci_config_read32((uint8_t) bus, (uint8_t) slot, (uint8_t) func, 0x00);
                uint16_t vendor_id = id_reg & 0xFFFF;
                if (vendor_id == 0xFFFF) {
                    continue; /* no device here */
                }

                uint32_t class_reg = pci_config_read32((uint8_t) bus, (uint8_t) slot, (uint8_t) func, 0x08);
                uint8_t dev_class = (uint8_t) ((class_reg >> 24) & 0xFF);
                uint8_t dev_subclass = (uint8_t) ((class_reg >> 16) & 0xFF);

                if (dev_class == class_code && dev_subclass == subclass) {
                    result.bus = (uint8_t) bus;
                    result.slot = (uint8_t) slot;
                    result.func = (uint8_t) func;
                    result.vendor_id = vendor_id;
                    result.device_id = (uint16_t) (id_reg >> 16);
                    result.class_code = dev_class;
                    result.subclass = dev_subclass;
                    result.bar0 = pci_config_read32((uint8_t) bus, (uint8_t) slot, (uint8_t) func, 0x10);
                    result.found = 1;
                    return result;
                }
            }
        }
    }

    return result;
}
