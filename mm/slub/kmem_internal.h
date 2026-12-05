/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __MM_KMEM_INTERNAL_H
#define __MM_KMEM_INTERNAL_H

#include <stdint.h>
#include <zos/spinlock_types.h>
#include <zos/compile/limits.h>
#include <stddef.h>

#define SLUB_CANARY_ALLOC 0x5E6AF4D79B1CE1F2ULL
#define SLUB_CANARY_FREE 0x24FA23F12FCE537BULL

struct page;
typedef struct kmem_cache {
    char name[32];

    uint32_t obj_size;
    uint32_t obj_stride;
    uint16_t objs_per_slab;
    uint16_t align;
    uint32_t canary_offset;
    uint32_t freeptr_offset;
    uint64_t flags;

    spinlock_t lock;
    struct page* partial;
    struct page* full;
    struct page* free;
    uint32_t free_count;

    /* Slot i is written only by CPU i (under lock), except by destroy. */
    struct page* cpu_slab[MAX_SUPPORTED_CPUS];
} kmem_cache_t;

#define SLUB_FREE_POOL_CAP 2
#define SLUB_FREELIST_END ((void*)(-1))
#define SLUB_OFFSET_END 0xFFFF

#endif