/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PCI_INTERNAL_H
#define PCI_INTERNAL_H

#include <stdint.h>
#include <zos/pci.h>
#include <zos/x64/percpu.h>
#include <zos/sys/list.h>

#define REG_VENDOR_ID 0x0000
#define REG_DEVICE_ID 0x0002
#define REG_COMMAND 0x0004
#define REG_STATUS 0x0006
#define REG_PROG_IF 0x09
#define REG_SUBCLASS 0x0A
#define REG_CLASS 0x0B
#define REG_HEADER_TYPE 0x0E
#define REG_SECONDARY_BUS_NR 0x19

#define BAR_REG_IO (1U << 0)
#define BAR_REG_64BIT 0x4
typedef struct {
    void* ptr;
    uint8_t bus_start, bus_end;
    uint16_t segment;
} pci_win_t;

typedef struct {
    uint8_t bus, dev, func;
} pci_req_t;

typedef enum {
    PCI_BAR_IO = 1 << 0,
    PCI_BAR_64BIT = 1 << 1,
    PCI_BAR_PREFETCH = 1 << 2,
} pci_bar_flags_t;

typedef struct {
    uint64_t base;
    uint64_t size;
    uint8_t flags;
} pci_bar_t;

typedef enum {
    PCI_DEV_IRQ_NONE = 0,
    PCI_DEV_IRQ_MSI = 1,
    PCI_DEV_IRQ_MSIX = 2,
} pci_irq_mode_t;

typedef struct {
    uint32_t addr_lo;
    uint32_t addr_hi;
    uint32_t data;
    uint32_t vector_ctrl;
} pci_msix_entry_t;

typedef struct pci_dev_t {
    uint16_t segment;
    uint8_t bus, dev, func;
    uint16_t vendor_id, device_id;
    uint8_t prog_if, subclass, class;
    uint8_t header_layout;
    uint8_t msi_cap, msix_cap;
    pci_irq_mode_t irq_mode;
    percpu_t* target;
    uint8_t vec;
    volatile pci_msix_entry_t* msix_table;
    pci_bar_t bars[6];
    volatile uint8_t* cfg;
    pci_driver_t* driver;
    void* drvdata;
    struct list_head node;
    struct pci_dev_t* parent;
} pci_dev_t;

volatile void* pci_reg(const pci_win_t* w, const pci_req_t* r, uint16_t off);
uint8_t pci_read8(const pci_win_t* w, const pci_req_t* r, uint16_t off);
uint8_t pci_cfg_read8(const volatile uint8_t* cfg, uint16_t off);
uint16_t pci_read16(const pci_win_t* w, const pci_req_t* r, uint16_t off);
uint16_t pci_cfg_read16(const volatile uint8_t* cfg, uint16_t off);
uint32_t pci_read32(const pci_win_t* w, const pci_req_t* r, uint16_t off);
uint32_t pci_cfg_read32(const volatile uint8_t* cfg, uint16_t off);
void pci_write8(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint8_t val);
void pci_cfg_write8(volatile uint8_t* cfg, uint16_t off, uint8_t val);
void pci_write16(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint16_t val);
void pci_cfg_write16(volatile uint8_t* cfg, uint16_t off, uint16_t val);
void pci_write32(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint32_t val);
void pci_cfg_write32(volatile uint8_t* cfg, uint16_t off, uint32_t val);
pci_dev_t* pci_add_device(const pci_dev_t* dev);
void scan_window(const pci_win_t* w);
void pci_probe_bars(const pci_win_t* w, const pci_req_t* r, pci_dev_t* dev);
void pci_print_dev(void);

#endif
