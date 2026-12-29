/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include <zos/fb.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>

static void scan_bus(const pci_win_t* w, uint8_t bus, pci_dev_t* parent, uint64_t passed[4]);
static void scan_function(const pci_win_t* w, const pci_req_t* req, pci_dev_t* parent, uint64_t passed[4]) {
    uint16_t vendor_id = pci_read16(w, req, REG_VENDOR_ID);
    if(vendor_id == 0xFFFF) return;
    uint16_t dev_id = pci_read16(w, req, REG_DEVICE_ID);
    uint8_t header_type = pci_read8(w, req, REG_HEADER_TYPE);
    uint8_t header_layout = header_type & 0x7F;
    pci_dev_t dev = {0};
    dev.segment = w->segment;
    dev.bus = req->bus;
    dev.dev = req->dev;
    dev.func = req->func;
    dev.vendor_id = vendor_id;
    dev.device_id = dev_id;
    dev.cfg = pci_reg(w, req, 0);
    dev.prog_if = pci_read8(w, req, REG_PROG_IF);
    uint16_t class = pci_read16(w, req, REG_SUBCLASS);
    dev.subclass = class & 0xFF;
    dev.class = class >> 0x8;
    dev.header_layout = header_layout;
    dev.parent = parent;
    if((dev.header_layout == 0) && !((dev.class == 0x06) && (dev.subclass == 0x00))) {
        pci_probe_bars(w, req, &dev);
    }
    pci_dev_t* slot = pci_add_device(&dev);
    if(slot == NULL) return;
    if(header_layout == 1) {
        uint8_t secondary_bus_nr = pci_read8(w, req, REG_SECONDARY_BUS_NR);
        scan_bus(w, secondary_bus_nr, slot, passed);
    }
}

static void scan_device(const pci_win_t* w, uint8_t bus, uint8_t dev, pci_dev_t* parent, uint64_t passed[4]) {
    pci_req_t req = {0};
    req.bus = bus;
    req.dev = dev;
    req.func = 0;
    uint16_t vendor_id = pci_read16(w, &req, REG_VENDOR_ID);
    if(vendor_id == 0xFFFF) return;
    scan_function(w, &req, parent, passed);
    uint8_t header_type = pci_read8(w, &req, REG_HEADER_TYPE);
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

void scan_window(const pci_win_t* w) {
    uint64_t passed[4] = {0};
    pci_req_t req = {0};
    req.bus = w->bus_start;
    req.dev = 0;
    req.func = 0;
    uint8_t header_type = pci_read8(w, &req, REG_HEADER_TYPE);
    uint16_t vendor_id = pci_read16(w, &req, REG_VENDOR_ID);
    bool multifunction = header_type & 0x80;
    if(vendor_id == 0xFFFF) multifunction = false;
    if(multifunction) {
        for(uint8_t i = 0; i < 8; i++) {
            req.func = i;
            vendor_id = pci_read16(w, &req, REG_VENDOR_ID);
            if(vendor_id == 0xFFFF) continue;
            uint16_t class =pci_read16(w, &req, REG_SUBCLASS);
            if(class != 0x0600) continue;
            scan_bus(w, w->bus_start + i, NULL, passed);
        }
    } else scan_bus(w, w->bus_start, NULL, passed);
}
