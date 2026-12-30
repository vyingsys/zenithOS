/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PCI_PUBLIC_H
#define PCI_PUBLIC_H

#include <stdint.h>

typedef struct pci_dev_t pci_dev_t;

typedef struct pci_driver_t {
    const char* name;
    uint8_t class;
    uint8_t subclass;
    uint8_t prog_if;
    int (*probe)(pci_dev_t* dev);
    struct pci_driver_t* next;
} pci_driver_t;

pci_dev_t* pci_find_class(uint8_t class, uint8_t subclass, uint8_t prog_if, pci_dev_t* from);
void pci_enable_memory_space(pci_dev_t* dev);
void pci_disable_memory_space(pci_dev_t* dev);
void pci_enable_bus_master(pci_dev_t* dev);
void pci_disable_bus_master(pci_dev_t* dev);
void* pci_map_bar(pci_dev_t* dev, uint8_t bar);
int pci_register_driver(pci_driver_t* driver);
/**
 * @return 0 -> Failure (No vector available/No MSI/MSI-X capability)
 */
uint8_t pci_enable_irq(pci_dev_t* dev);

#endif
