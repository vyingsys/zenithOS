/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include <zos/string.h>
#include <zos/fb.h>
#include <zos/mm/slub.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>

static pci_dev_t* head = NULL;
static pci_dev_t* tail = NULL;

static pci_dev_t* pci_add_device(const pci_dev_t* dev) {
    if(dev == NULL) return NULL;
    pci_dev_t* slot = kmalloc(sizeof(pci_dev_t));
    if(slot == NULL) {
        printf("\n@f[PCI]: Could not allocate device [%02x:%02x.%02x] descriptor", dev->bus, dev->dev, dev->func);
        return NULL;
    }
    memcpy(slot, dev, sizeof(pci_dev_t));
    slot->next = NULL;
    if(head == NULL) {
        head = slot;
    } else tail->next = slot;
    tail = slot;
    return slot;
}

static void scan_bus(const pci_win_t* w, uint8_t bus, pci_dev_t* parent, uint64_t passed[4]);
static void scan_function(const pci_win_t* w, const pci_req_t* req, pci_dev_t* parent, uint64_t passed[4]) {
    uint16_t vendor_id = 0;
    if(pci_read16(w, req, REG_VENDOR_ID, &vendor_id) < 0) {
        return;
    }
    if(vendor_id == 0xFFFF) return;
    uint16_t dev_id = 0;
    if(pci_read16(w, req, REG_DEVICE_ID, &dev_id) < 0) {
        return;
    }
    uint8_t header_type = 0;
    if(pci_read8(w, req, REG_HEADER_TYPE, &header_type) < 0) {
        return;
    }
    uint8_t header_layout = header_type & 0x7F;
    pci_dev_t dev = {0};
    dev.segment = w->segment;
    dev.bus = req->bus;
    dev.dev = req->dev;
    dev.func = req->func;
    dev.vendor_id = vendor_id;
    dev.device_id = dev_id;
    if(pci_read8(w, req, REG_PROG_IF, &dev.prog_if) < 0) return;
    uint16_t class = 0;
    if(pci_read16(w, req, REG_SUBCLASS, &class) < 0) return;
    dev.subclass = class & 0xFF;
    dev.class = class >> 0x8;
    dev.header_layout = header_layout;
    dev.parent = parent;
    pci_dev_t* slot = pci_add_device(&dev);
    if(slot == NULL) return;
    if(header_layout == 1) {
        uint8_t secondary_bus_nr = 0;
        if(pci_read8(w, req, REG_SECONDARY_BUS_NR, &secondary_bus_nr) < 0) {
            return;
        }
        scan_bus(w, secondary_bus_nr, slot, passed);
    }
}

static void scan_device(const pci_win_t* w, uint8_t bus, uint8_t dev, pci_dev_t* parent, uint64_t passed[4]) {
    uint16_t vendor_id = 0;
    pci_req_t req = {0};
    req.bus = bus;
    req.dev = dev;
    req.func = 0;
    if(pci_read16(w, &req, REG_VENDOR_ID, &vendor_id) < 0) {
        return;
    }
    if(vendor_id == 0xFFFF) return;
    scan_function(w, &req, parent, passed);
    uint8_t header_type = 0;
    if(pci_read8(w, &req, REG_HEADER_TYPE, &header_type) < 0) {
        return;
    }
    bool multifunction = header_type & 0x80;
    if(multifunction) {
        for(uint8_t f = 1; f < 8; f++) {
            req.func = f;
            scan_function(w, &req, parent, passed);
        }
    }
}

static void scan_bus(const pci_win_t* w, uint8_t bus, pci_dev_t* parent, uint64_t passed[4]) {
    if((w->bus_start > bus) || (w->bus_end < bus)) {
    return;
    }
    if(passed[bus / 64] & (1ULL << (bus % 64))) {
        printf("\n@f[PCI]: Already visited bus %02x", bus);
        return;
    }
    passed[bus / 64] |= (1ULL << (bus % 64));
    for(uint8_t dev = 0; dev < 0x20; dev++) {
        scan_device(w, bus, dev, parent, passed);   
    }
}

void pci_print_dev(void) {
    for(pci_dev_t* d = head; d != NULL; d = d->next) {
        printf("\n@t[PCI]: [%02x:%02x.%x] %04x:%04x %02x%02x (Prog IF: %02x) (Header: %02x)",
            d->bus, d->dev, d->func, d->vendor_id, d->device_id, d->class, d->subclass, d->prog_if, d->header_layout);
        if(d->parent != NULL) {
            printf("(parent: [%02x:%02x.%x])", d->parent->bus, d->parent->dev, d->parent->func);
        }
    }
}

void scan_window(const pci_win_t* w) {
    uint64_t passed[4] = {0};
    uint8_t header_type = 0;
    pci_req_t req = {0};
    req.bus = w->bus_start;
    req.dev = 0;
    req.func = 0;
    int ret = pci_read8(w, &req, REG_HEADER_TYPE, &header_type);
    BUG_ON(ret < 0);
    uint16_t vendor_id = 0;
    ret = pci_read16(w, &req, REG_VENDOR_ID, &vendor_id);
    BUG_ON(ret < 0);
    bool multifunction = header_type & 0x80;
    if(vendor_id == 0xFFFF) multifunction = false;
    if(multifunction) {
        for(uint8_t i = 0; i < 8; i++) {
            req.func = i;
            if(pci_read16(w, &req, REG_VENDOR_ID, &vendor_id) < 0) {
                continue;
            }
            if(vendor_id == 0xFFFF) continue;
            uint16_t class;
            if(pci_read16(w, &req, REG_SUBCLASS, &class) < 0) {
                continue;
            }
            if(class != 0x0600) continue;
            scan_bus(w, w->bus_start + i, NULL, passed);
        }
    } else scan_bus(w, w->bus_start, NULL, passed);
}