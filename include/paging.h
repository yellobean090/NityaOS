#ifndef PAGING_H
#define PAGING_H

#include <stdint.h>

void paging_init(void);

/* Identity-maps [phys_start, phys_start+size) so the kernel can access
 * it directly. For device registers (MMIO) that live way outside the
 * normal 16MB kernel range - e.g. a PCI NIC's BAR, which the BIOS/QEMU
 * places up near 0xFEBC0000. Marks the mapping cache-disabled, since
 * caching a hardware register would mean reads/writes don't actually
 * reach the device when you need them to. */
void paging_identity_map_region(uint32_t phys_start, uint32_t size);

#endif
