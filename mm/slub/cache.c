/* SPDX-License-Identifier: GPL-2.0-only */
#include "kmem_internal.h"
#include <zos/mm/buddy.h>
#include <zos/spinlock.h>
#include <zos/string.h>
#include <zos/sys/error.h>
#include <zos/x64/smp.h>

#define CACHE_POOL_MAX_AMOUNT 64
#define CACHE_MAP_WORDS (U16_ALIGN_UP(CACHE_POOL_MAX_AMOUNT, 32) / 32)
static uint32_t cache_stride = 0;
static uint8_t cache_pool_order = 0;

static uint8_t* cache_pool = NULL;
static spinlock_t cache_pool_lock;
static uint32_t cache_map[CACHE_MAP_WORDS];

uint16_t slub_cache_id(kmem_cache_t* cache) {
    return ((uint8_t*)cache - cache_pool) / cache_stride;
}

kmem_cache_t* slub_cache_by_id(uint16_t id) {
    return (kmem_cache_t*)(cache_pool + (id * cache_stride));
}

static int16_t first_free_cache(void) {
    for(uint32_t j = 0; j < CACHE_MAP_WORDS; j++) {
        if(cache_map[j] == 0xFFFFFFFF) {
            continue;
        }
        for(uint32_t k = 0; k < 32; k++) {
            if(!(cache_map[j] & (1ULL << k))) {
                uint32_t slot = j * 32 + k;
                if(slot >= CACHE_POOL_MAX_AMOUNT) {
                    return -1;
                }
                return (int16_t)slot;
            }
        }
    }
    return -1;
}

static void slub_free_slot(kmem_cache_t *cache) {
    uint16_t slot = slub_cache_id(cache);
    uint64_t rflags_cache = spin_irqsave(&cache_pool_lock);
    cache_map[slot / 32] &= ~(1U << (slot % 32));
    spin_irqrestore(&cache_pool_lock, rflags_cache);
}

kmem_cache_t *kmem_cache_create(const char *name, size_t size, uint16_t align, uint64_t flags) {
    if(size == 0 || size > 2048) return NULL;
    if(align == 0) {
        align = sizeof(void *);
    } else if((align & (align - 1)) != 0) return NULL;
    if(name == NULL) return NULL;
    uint32_t usable = (size > sizeof(void *)) ? size : sizeof(void *);
    usable = U32_ALIGN_UP(usable, sizeof(uint64_t));
    uint32_t raw = (usable + sizeof(uint64_t)) + ((flags & SLAB_POISON) ? sizeof(uint64_t) : 0);
    uint32_t stride = U32_ALIGN_UP(raw, align);
    uint16_t objs_per_slab = PAGE_SIZE / stride;
    if(objs_per_slab == 0) return NULL;
    uint64_t rflags = spin_irqsave(&cache_pool_lock);
    int16_t slot = first_free_cache();
    if(slot < 0) {
        spin_irqrestore(&cache_pool_lock, rflags);
        return NULL;
    }
    cache_map[slot / 32] |= (1U << (slot % 32));
    spin_irqrestore(&cache_pool_lock, rflags);
    kmem_cache_t *cache = slub_cache_by_id(slot);
    memset((void*)cache, 0, cache_stride);
    spin_init(&cache->lock);
    strncpy(cache->name, name, 31);
    cache->name[31] = '\0';
    cache->obj_size = size;
    cache->canary_offset = usable;
    cache->freeptr_offset = (flags & SLAB_POISON) ? cache->canary_offset + sizeof(uint64_t) : 0;
    cache->obj_stride = stride;
    cache->align = align;
    cache->objs_per_slab = objs_per_slab;
    cache->flags = flags;
    return cache;
}

/* The caller guarantees nobody uses the cache concurrently: this walks and
 * clears every CPU's cpu_slab[] while their fast paths run without the lock. */
bool kmem_cache_destroy(kmem_cache_t *cache) {
    if(cache == NULL)
        return false;
    uint64_t rflags = spin_irqsave(&cache->lock);
    if(cache->full != NULL || cache->partial != NULL)
        goto fail;
    for(uint32_t i = 0; i < nr_cpu_ids; i++) {
        if(cache->cpu_slab[i] != NULL && slub_state_load(cache->cpu_slab[i]).inuse != 0)
            goto fail;
    }

    for(uint32_t i = 0; i < nr_cpu_ids; i++) {
        if(cache->cpu_slab[i] != NULL) {
            slub_slab_destroy(cache, cache->cpu_slab[i]);
            cache->cpu_slab[i] = NULL;
        }
    }

    while(cache->free != NULL) {
        page_t *page = slub_list_pop(&cache->free);
        slub_slab_destroy(cache, page);
    }
    cache->free_count = 0;

    spin_irqrestore(&cache->lock, rflags);
    slub_free_slot(cache);
    return true;

    fail:
        spin_irqrestore(&cache->lock, rflags);
        return false;
}

uint16_t kmem_cache_objs_per_slab(kmem_cache_t *cache) {
    if(cache == NULL) return 0;
    return cache->objs_per_slab;
}

int slub_pool_init(void) {
    cache_stride = U32_ALIGN_UP((sizeof(kmem_cache_t) + (nr_cpu_ids * sizeof(void*))), 64);
    while((uint32_t)(PAGE_SIZE << cache_pool_order) < cache_stride * CACHE_POOL_MAX_AMOUNT) {
        cache_pool_order++;
    }
    void *pool = buddy_alloc(cache_pool_order, ZONE_NORMAL);
    if(pool == NULL) return -ENOMEM;
    cache_pool = pool;
    spin_init(&cache_pool_lock);
    return 0;
}

void slub_pool_release(void) {
    uint8_t* pool = cache_pool;
    cache_pool = NULL;
    buddy_free(pool, cache_pool_order);
}
