/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PCI_PUBLIC_H
#define PCI_PUBLIC_H

#include <stdint.h>
#include <zos/compile/initcall.h>
#include <zos/irq.h>
#include <zos/x64/percpu.h>
#include <zos/sys/list.h>

#define PCI_ANY_VENDOR 0xFFFF
#define PCI_ANY_DEVICE 0xFFFF
#define PCI_DEVICE(v, d) { .vendor_id = (v), .device_id = (d) }
#define PCI_DEVICE_CLASS(code, mask) { .vendor_id = PCI_ANY_VENDOR, .device_id = PCI_ANY_DEVICE, .class_code = (code), .class_mask = (mask) }
/* Table ends when every struct member is 0 */
typedef struct {
    uint16_t vendor_id, device_id;
    uint32_t class_code : 24;
    uint32_t class_mask : 24;
    uintptr_t driver_data;
} pci_device_id_t;
#define PCI_DRIVER(driver) static int pci_driver_##driver(void) { return pci_register_driver(&(driver)); } device_initcall(pci_driver_##driver)

typedef struct pci_dev_t pci_dev_t;
typedef struct pci_driver_t {
    const char* name;
    const pci_device_id_t* id_table;
    int (*probe)(pci_dev_t* dev, const pci_device_id_t*);
    void (*remove)(pci_dev_t* dev);
    struct list_head node;
} pci_driver_t;

pci_dev_t* pci_find_class(uint8_t class, uint8_t subclass, uint8_t prog_if, pci_dev_t* from);
uint8_t pci_config_read8(pci_dev_t* dev, uint16_t off);
uint16_t pci_config_read16(pci_dev_t* dev, uint16_t off);
uint32_t pci_config_read32(pci_dev_t* dev, uint16_t off);
void pci_config_write8(pci_dev_t* dev, uint16_t off, uint8_t val);
void pci_config_write16(pci_dev_t* dev, uint16_t off, uint16_t val);
void pci_config_write32(pci_dev_t* dev, uint16_t off, uint32_t val);
uint8_t pci_find_cap(pci_dev_t* dev, uint8_t cap_id);
void pci_set_drvdata(pci_dev_t* dev, void* data);
void* pci_get_drvdata(const pci_dev_t* dev);
void pci_enable_memory_space(pci_dev_t* dev);
void pci_disable_memory_space(pci_dev_t* dev);
void pci_enable_bus_master(pci_dev_t* dev);
void pci_disable_bus_master(pci_dev_t* dev);
void* pci_map_bar(pci_dev_t* dev, uint8_t bar);
int pci_register_driver(pci_driver_t* driver);
/* No holding lock or IF = 0 when calling pci_request_irq() */
/* If device has MSI-X capabilities, then the driver must first enable Memory Space */
/* The driver is free to call pci_enable_bus_master whenever it can, but no interrupts arrive until it does */
int pci_request_irq(pci_dev_t* dev, const irq_desc_t* desc, percpu_t* target);
void pci_free_irq(pci_dev_t* dev);

#endif
