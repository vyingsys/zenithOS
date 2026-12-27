/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MM_BUDDY_PUBLIC_H
#define MM_BUDDY_PUBLIC_H

#include <stdint.h>
#include <zos/compile/limits.h>

typedef enum {
    ZONE_DMA,
    ZONE_DMA32,
    ZONE_NORMAL,
    ZONE_COUNT,
} zone_types_t;

void* buddy_alloc(uint8_t order, zone_types_t zone);
void buddy_free(void* addr, uint8_t order);
void* buddy_alloc_strict(uint8_t order, zone_types_t zone);
void buddy_donate(uint64_t phys_start, uint64_t phys_end);
void buddy_adopt(uint64_t phys_start, uint64_t phys_end);
uint64_t buddy_available_pages(void);

static inline uint8_t get_order(uint64_t size) {
    uint8_t order = 0;
    while((uint64_t)(PAGE_SIZE << order) < size) order++;
    return order;
}

static inline uint64_t get_size(uint8_t order) {
    return ((uint64_t)PAGE_SIZE << order);
}

#ifdef BUDDY_STRESS_TEST
    void buddy_smp_test(void);
#endif

#endif
