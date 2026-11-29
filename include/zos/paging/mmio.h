/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_PAGING_MMIO_H
#define MM_PAGING_MMIO_H

#include <zos/paging/pat.h>
#include <stdint.h>

typedef enum {
    MMIO_RO = 0,
    MMIO_RW = 1,
} mmio_prot_t;


int mmio_init(void);
void* mmio_map(uint64_t phys, uint64_t size, mmio_prot_t prot, cache_types_t cache);
void* ioremap(uint64_t phys, uint64_t size);
int iounmap(void *virt, uint64_t size);

static inline uint32_t mmio_read32(const volatile void* addr) {
    return *(const volatile uint32_t*)addr;
}

static inline void mmio_write32(volatile void* addr, uint32_t v) {
    *(volatile uint32_t*)addr = v;
}

static inline uint64_t mmio_read64(const volatile void* addr) {
    return *(const volatile uint64_t*)addr;
}

static inline void mmio_write64(volatile void* addr, uint64_t v) {
    *(volatile uint64_t*)addr = v;
}

#endif