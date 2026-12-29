/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/paging/mmio.h>
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>

static volatile void* pci_reg(const pci_win_t* w, const pci_req_t* r, uint16_t off) {
    if((w->bus_start > r->bus) || (w->bus_end < r->bus)) return NULL;
    if(r->dev > 0x1F || r->func > 0x7 || off >= 0x1000) return NULL;
    volatile void* sel_bus = w->ptr + ((r->bus - w->bus_start) << 20);
    sel_bus += ((uint32_t)r->dev << 15) | ((uint32_t)r->func << 12) | (uint32_t)off;
    return sel_bus;
}

int pci_read8(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint8_t* out) {
    BUG_ON(out == NULL);
    volatile void* sel_bus = pci_reg(w, r, off);
    if(sel_bus == NULL) return -EINVAL;
    uint8_t val;
    __asm__ volatile("movb %1, %0" : "=a"(val) : "m"(*(volatile uint8_t*)sel_bus));
    *out = val;
    return 0;
}

int pci_read16(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint16_t* out) {
    BUG_ON(out == NULL);
    if(off % 2 != 0) return -EINVAL;
    volatile void* sel_bus = pci_reg(w, r, off);
    if(sel_bus == NULL) return -EINVAL;
    uint16_t val;
    __asm__ volatile("movw %1, %0" : "=a"(val) : "m"(*(volatile uint16_t*)sel_bus));
    *out = val;
    return 0;
}

int pci_read32(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint32_t* out) {
    BUG_ON(out == NULL);
    if(off % 4 != 0) return -EINVAL;
    volatile void* sel_bus = pci_reg(w, r, off);
    if(sel_bus == NULL) return -EINVAL;
    uint32_t val;
    __asm__ volatile("movl %1, %0" : "=a"(val) : "m"(*(volatile uint32_t*)sel_bus));
    *out = val;
    return 0;
}
