/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PCI_INTERNAL_H
#define PCI_INTERNAL_H

#include <stdint.h>

#define REG_VENDOR_ID 0x0000
#define REG_DEVICE_ID 0x0002
#define REG_PROG_IF 0x09
#define REG_SUBCLASS 0x0A
#define REG_CLASS 0x0B
#define REG_HEADER_TYPE 0x0E
#define REG_SECONDARY_BUS_NR 0x19

typedef struct {
    void* ptr;
    uint8_t bus_start, bus_end;
    uint16_t segment;
} pci_win_t;

typedef struct {
    uint8_t bus, dev, func;
} pci_req_t;

typedef struct pci_dev_t {
    uint16_t segment;
    uint8_t bus, dev, func;
    uint16_t vendor_id, device_id;
    uint8_t prog_if, subclass, class;
    uint8_t header_layout;
    struct pci_dev_t* parent;
    struct pci_dev_t* next;
} pci_dev_t;

int pci_read8(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint8_t* out);
int pci_read16(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint16_t* out);
int pci_read32(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint32_t* out);
void scan_window(const pci_win_t* w);
void pci_print_dev(void);

#endif