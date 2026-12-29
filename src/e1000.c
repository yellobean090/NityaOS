/* e1000.c - driver for Intel's 8254x-family Gigabit Ethernet controller.
 *
 * This is QEMU's default emulated NIC, and one of the best-documented
 * pieces of PCI hardware to write a first driver for - Intel publishes
 * the full register-level datasheet. This first pass only reads the
 * device's identity (MAC address, link state) to prove the register
 * access actually works; sending and receiving real packets is the
 * natural next step once this foundation is solid.
 *
 * Every register lives at a fixed byte offset from the device's BAR0
 * (Base Address Register 0) - once that's mapped into our address
 * space, "reading a register" is just reading a 32-bit value from
 * (mmio_base + offset), the same way any other memory read works.
 */

#include "e1000.h"
#include "paging.h"

#define E1000_REG_STATUS 0x0008
#define E1000_REG_RAL0   0x5400 /* Receive Address Low, slot 0 */
#define E1000_REG_RAH0   0x5404 /* Receive Address High, slot 0 */

#define E1000_STATUS_LINK_UP (1 << 1)

#define E1000_MMIO_SIZE 0x20000 /* 128KB covers the full standard register set */

static volatile uint32_t* mmio_base = 0;
static int present = 0;
static uint8_t mac_addr[6];

static inline uint32_t reg_read(uint32_t offset) {
    return mmio_base[offset / 4];
}

int e1000_init(struct pci_device* dev) {
    if (!dev->found || dev->vendor_id != 0x8086) {
        return 0; /* not an Intel device - not what this driver speaks */
    }

    uint32_t bar0_phys = dev->bar0 & 0xFFFFFFF0; /* low 4 bits are flags, not address */
    paging_identity_map_region(bar0_phys, E1000_MMIO_SIZE);
    mmio_base = (volatile uint32_t*) bar0_phys;

    /* RAL/RAH are pre-populated by firmware (or QEMU, in our case) with
     * the device's configured MAC - no EEPROM protocol needed to get a
     * working address out of it. */
    uint32_t ral = reg_read(E1000_REG_RAL0);
    uint32_t rah = reg_read(E1000_REG_RAH0);

    mac_addr[0] = (uint8_t) (ral & 0xFF);
    mac_addr[1] = (uint8_t) ((ral >> 8) & 0xFF);
    mac_addr[2] = (uint8_t) ((ral >> 16) & 0xFF);
    mac_addr[3] = (uint8_t) ((ral >> 24) & 0xFF);
    mac_addr[4] = (uint8_t) (rah & 0xFF);
    mac_addr[5] = (uint8_t) ((rah >> 8) & 0xFF);

    present = 1;
    return 1;
}

int e1000_is_present(void) {
    return present;
}

void e1000_get_mac(uint8_t out[6]) {
    for (int i = 0; i < 6; i++) {
        out[i] = mac_addr[i];
    }
}

int e1000_link_up(void) {
    if (!present) return 0;
    return (reg_read(E1000_REG_STATUS) & E1000_STATUS_LINK_UP) ? 1 : 0;
}
