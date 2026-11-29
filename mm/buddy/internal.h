/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __MM_BUDDY_INTERNAL_H
#define __MM_BUDDY_INTERNAL_H

#include <zos/compile/limits.h>
#include <zos/virt.h>
#include <zos/spinlock_types.h>
#include <zos/mm/page.h>
#include <stdint.h>

#define PFN_INVALID ((uint64_t)-1)

#define ZONE_DMA_LIMIT_PFN   0x1000ULL /* 16MB */
#define ZONE_DMA32_LIMIT_PFN  0x100000ULL /* 4GB */

typedef struct zone {
    uint64_t free_pages;
    spinlock_t lock;
    struct {
        page_t* head;
        uint64_t nr_free;
    } free_area[MAX_BUDDY_ORDER + 1];
} zone_t;

// #define BUDDY_STRESS_TEST

#endif