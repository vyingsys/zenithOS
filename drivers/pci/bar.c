/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/sys/bug.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>
#include <zos/fb.h>

static void pci_bar_probe(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint32_t* orig, uint32_t* probe_out) {
    uint32_t bar = pci_read32(w, r, off);
    pci_write32(w, r, off, 0xFFFFFFFF);
    uint32_t probe = pci_read32(w, r, off);
    pci_write32(w, r, off, bar);
    *probe_out = probe;
    *orig = bar;
}

static void pci_bar_read(const pci_win_t* w, const pci_req_t* r, uint8_t bar_idx, pci_bar_t* out) {
    BUG_ON(bar_idx > 5);
    uint16_t command_orig = pci_read16(w, r, REG_COMMAND);
    uint16_t command_disable = command_orig & ~((1U << 0) | (1U << 1));
    pci_write16(w, r, REG_COMMAND, command_disable);
    uint32_t orig;
    uint32_t probe_out;
    uint16_t off = 0x10 + 4 * bar_idx;
    pci_bar_probe(w, r, off, &orig, &probe_out);
    uint32_t orig_hi = 0;
    uint32_t probe_out_hi = 0;
    bool is_64 = ((orig & 0x6) == BAR_REG_64BIT) && (!(orig & BAR_REG_IO)) && (bar_idx != 5);
    if(is_64) {
        pci_bar_probe(w, r, off + 4, &orig_hi, &probe_out_hi);
    }
    pci_write16(w, r, REG_COMMAND, command_orig);
    uint64_t size = 0;
    uint64_t full = 0;
    uint64_t base = 0;
    pci_bar_t bar = {0};
    if(orig & BAR_REG_IO) {
        bar.flags |= PCI_BAR_IO;
        full = probe_out & ~0x3;
        base = orig & ~0x3;
        if((full & 0xFFFF) && !(full & 0xFFFF0000)) full |= 0xFFFF0000;
        size = ~(uint32_t)full + 1;
    } else {
        if(orig & (1U << 3)) bar.flags |= PCI_BAR_PREFETCH;
        full = probe_out & ~0xF;
        if(is_64) {
            bar.flags |= PCI_BAR_64BIT;
            full |= (uint64_t)probe_out_hi << 32;
        }
        base = ((uint64_t)orig_hi << 32) | (orig & ~0xF);
        size = (is_64) ? ((~full) + 1) : ((~(uint32_t)full) + 1);
    }
    if(size != 0) {
        bar.base = base;
        bar.size = size;
    } else {
        bar.flags = 0;
    }
    *out = bar;
}

void pci_probe_bars(const pci_win_t* w, const pci_req_t* r, pci_dev_t* dev) {
    for(uint8_t i = 0; i < 6; i++) {
        pci_bar_read(w, r, i, &dev->bars[i]);
        if(dev->bars[i].flags & PCI_BAR_64BIT) i++;
    }
}
