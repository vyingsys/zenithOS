/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PCI_PUBLIC_H
#define PCI_PUBLIC_H

#include <stdint.h>

typedef struct pci_dev_t pci_dev_t;

pci_dev_t* pci_find_class(uint8_t class, uint8_t subclass, uint8_t prog_if, pci_dev_t* from);
void pci_enable_memory_space(pci_dev_t* dev);
void pci_disable_memory_space(pci_dev_t* dev);
void pci_enable_bus_master(pci_dev_t* dev);
void pci_disable_bus_master(pci_dev_t* dev);
/**
 * @return 0 -> No vector available
 */
uint8_t pci_enable_irq(pci_dev_t* dev);

#endif
