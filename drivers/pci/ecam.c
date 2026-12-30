/* SPDX-License-Identifier: GPL-2.0-only */
#include <zos/paging/mmio.h>
#include <zos/sys/error.h>
#include <zos/sys/bug.h>
#include "internal.h"
#include <stdint.h>
#include <stddef.h>

volatile void* pci_reg(const pci_win_t* w, const pci_req_t* r, uint16_t off) {
    if((w->bus_start > r->bus) || (w->bus_end < r->bus)) return NULL;
    if(r->dev > 0x1F || r->func > 0x7 || off >= 0x1000) return NULL;
    volatile void* sel_bus = w->ptr + ((r->bus - w->bus_start) << 20);
    sel_bus += ((uint32_t)r->dev << 15) | ((uint32_t)r->func << 12) | (uint32_t)off;
    return sel_bus;
}

uint8_t pci_read8(const pci_win_t* w, const pci_req_t* r, uint16_t off) {
    volatile void* sel_bus = pci_reg(w, r, off);
    BUG_ON(sel_bus == NULL);
    uint8_t val;
    __asm__ volatile("movb %1, %0" : "=a"(val) : "m"(*(volatile uint8_t*)sel_bus));
    return val;
}

uint8_t pci_cfg_read8(const volatile uint8_t* cfg, uint16_t off) {
    BUG_ON(off >= 0x1000);
    uint8_t val;
    __asm__ volatile("movb %1, %0" : "=a"(val) : "m"(*(volatile uint8_t*)(cfg + off)));
    return val;
}

uint16_t pci_read16(const pci_win_t* w, const pci_req_t* r, uint16_t off) {
    BUG_ON(off % 2 != 0);
    volatile void* sel_bus = pci_reg(w, r, off);
    BUG_ON(sel_bus == NULL);
    uint16_t val;
    __asm__ volatile("movw %1, %0" : "=a"(val) : "m"(*(volatile uint16_t*)sel_bus));
    return val;
}

uint16_t pci_cfg_read16(const volatile uint8_t* cfg, uint16_t off) {
    BUG_ON(off >= 0x1000);
    BUG_ON(off % 2);
    uint16_t val;
    __asm__ volatile("movw %1, %0" : "=a"(val) : "m"(*(volatile uint16_t*)(cfg + off)));
    return val;
}

uint32_t pci_read32(const pci_win_t* w, const pci_req_t* r, uint16_t off) {
    BUG_ON(off % 4 != 0);
    volatile void* sel_bus = pci_reg(w, r, off);
    BUG_ON(sel_bus == NULL);
    uint32_t val;
    __asm__ volatile("movl %1, %0" : "=a"(val) : "m"(*(volatile uint32_t*)sel_bus));
    return val;
}

uint32_t pci_cfg_read32(const volatile uint8_t* cfg, uint16_t off) {
    BUG_ON(off >= 0x1000);
    BUG_ON(off % 4);
    uint32_t val;
    __asm__ volatile("movl %1, %0" : "=a"(val) : "m"(*(volatile uint32_t*)(cfg + off)));
    return val;
}

void pci_write8(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint8_t val) {
    volatile void* sel_bus = pci_reg(w, r, off);
    BUG_ON(sel_bus == NULL);
    __asm__ volatile("movb %1, %0" : "=m"(*(volatile uint8_t*)sel_bus) : "a"(val));
}

void pci_cfg_write8(volatile uint8_t* cfg, uint16_t off, uint8_t val) {
    BUG_ON(off >= 0x1000);
    __asm__ volatile("movb %1, %0" : "=m"(*(volatile uint8_t*)(cfg + off)) : "a"(val));
}

void pci_write16(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint16_t val) {
    BUG_ON(off % 2 != 0);
    volatile void* sel_bus = pci_reg(w, r, off);
    BUG_ON(sel_bus == NULL);
    __asm__ volatile("movw %1, %0" : "=m"(*(volatile uint16_t*)sel_bus) : "a"(val));
}

void pci_cfg_write16(volatile uint8_t* cfg, uint16_t off, uint16_t val) {
    BUG_ON(off >= 0x1000);
    BUG_ON(off % 2);
    __asm__ volatile("movw %1, %0" : "=m"(*(volatile uint16_t*)(cfg + off)) : "a"(val));
}

void pci_write32(const pci_win_t* w, const pci_req_t* r, uint16_t off, uint32_t val) {
    BUG_ON(off % 4 != 0);
    volatile void* sel_bus = pci_reg(w, r, off);
    BUG_ON(sel_bus == NULL);
    __asm__ volatile("movl %1, %0" : "=m"(*(volatile uint32_t*)sel_bus) : "a"(val));
}

void pci_cfg_write32(volatile uint8_t* cfg, uint16_t off, uint32_t val) {
    BUG_ON(off >= 0x1000);
    BUG_ON(off % 4);
    __asm__ volatile("movl %1, %0" : "=m"(*(volatile uint32_t*)(cfg + off)) : "a"(val));
}

uint8_t pci_config_read8(pci_dev_t* dev, uint16_t off) {
    return pci_cfg_read8(dev->cfg, off);
}

uint16_t pci_config_read16(pci_dev_t* dev, uint16_t off) {
    return pci_cfg_read16(dev->cfg, off);
}

uint32_t pci_config_read32(pci_dev_t* dev, uint16_t off) {
    return pci_cfg_read32(dev->cfg, off);
}

void pci_config_write8(pci_dev_t* dev, uint16_t off, uint8_t val) {
    pci_cfg_write8(dev->cfg, off, val);
}

void pci_config_write16(pci_dev_t* dev, uint16_t off, uint16_t val) {
    pci_cfg_write16(dev->cfg, off, val);
}

void pci_config_write32(pci_dev_t* dev, uint16_t off, uint32_t val) {
    pci_cfg_write32(dev->cfg, off, val);
}
