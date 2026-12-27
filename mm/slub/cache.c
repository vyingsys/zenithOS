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
    cache_pool_order = get_order(cache_stride * CACHE_POOL_MAX_AMOUNT);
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

#ifdef SLUB_STRESS_TEST
    static bool check_slab(kmem_cache_t* cache, page_t* page) {
        uint64_t pfn = page_to_pfn(page);
        uint64_t max_pfn = get_max_pfn();
        if(pfn >= max_pfn) {
            printf("\n@f[SLUB]: Page %x exceeds max PFN of %x", pfn, max_pfn);
            return false;
        }
        void* page_virt = PFN2V(pfn);
        if(!PageSlab(page)) {
            printf("\n@f[SLUB]: Page %x PFN is not owned by SLUB", pfn);
            return false;
        }
        slub_state_t state = slub_state_load(page);
        if(state.cache_id != slub_cache_id(cache)) {
            printf("\n@f[SLUB]: Cache incoherency: Page %x PFN is not owned by cache %s (%x OWNER vs %x GIVEN CACHE)",
                pfn, cache->name, state.cache_id, slub_cache_id(cache));
            return false;
        }
        void* obj = page_virt + state.freelist;
        if(state.freelist == SLUB_OFFSET_END) {
            obj = SLUB_FREELIST_END;
        }
        uint64_t n = 0;
        while(obj != SLUB_FREELIST_END) {
            uint64_t off = (uintptr_t)obj - (uintptr_t)page_virt;
            if(off >= cache->objs_per_slab * cache->obj_stride) {
                printf("\n@f[SLUB]: Off is more than slab's end");
                return false;
            }
            n++;
            if(n > cache->objs_per_slab) {
                printf("\n@f[SLUB]: More objects than reported amount");
                return false;
            }
            if(off % cache->obj_stride != 0) {
                printf("\n@f[SLUB]: Off is not a multiple of %x (%x)", cache->obj_stride, off);
                return false;
            }
            slub_check_free_obj(cache, obj);
            obj = *(void**)(obj + cache->freeptr_offset);
        }
        if(n != (uint64_t)cache->objs_per_slab - (uint64_t)state.inuse) {
            printf("\n@f[SLUB]: Free objects and reported amount of free objects are not the same");
            return false;
        }
        return true;
    }

    void slub_audit(kmem_cache_t* cache) {
        uint64_t rflags = spin_irqsave(&cache->lock);
        page_t* prev = NULL;
        uint64_t max_pfn = get_max_pfn();
        for(page_t* page = cache->full; page != NULL; page = page->slub.next) {
            uint64_t pfn = page_to_pfn(page);
            if(pfn >= max_pfn) {
                printf("\n@f[SLUB]: Page %x exceeds max PFN of %x", pfn, max_pfn);
                goto fail;
            }
            if(page->slub.prev != prev) {
                printf("\n@f[SLUB]: Page %x has different prev", pfn);
                goto fail;
            }
            if(!check_slab(cache, page)) {
                goto fail;
            }
            slub_state_t st = slub_state_load(page);
            if(st.frozen) {
                printf("\n@f[SLUB]: Incoherent page %x frozen state", pfn);
                goto fail;
            }
            if(st.inuse != cache->objs_per_slab) {
                printf("\n@f[SLUB]: Incoherent inuse count for slab type full");
                goto fail;
            }
            if(st.freelist != SLUB_OFFSET_END) {
                printf("\n@f[SLUB]: Freelist is not the end");
                goto fail;
            }
            prev = page;
        }
        prev = NULL;
        for(page_t* page = cache->partial; page != NULL; page = page->slub.next) {
            uint64_t pfn = page_to_pfn(page);
            if(pfn >= max_pfn) {
                printf("\n@f[SLUB]: Page %x exceeds max PFN of %x", pfn, max_pfn);
                goto fail;
            }
            if(page->slub.prev != prev) {
                printf("\n@f[SLUB]: Page %x has different prev", pfn);
                goto fail;
            }
            if(!check_slab(cache, page)) {
                goto fail;
            }
            slub_state_t st = slub_state_load(page);
            if(st.frozen) {
                printf("\n@f[SLUB]: Incoherent page %x frozen state", pfn);
                goto fail;
            }
            if(st.inuse == 0 || st.inuse >= cache->objs_per_slab) {
                printf("\n@f[SLUB]: Incoherent inuse count for slab type partial");
                goto fail;
            }
            prev = page;
        }
        prev = NULL;
        uint64_t nfree = 0;
        for(page_t* page = cache->free; page != NULL; page = page->slub.next) {
            uint64_t pfn = page_to_pfn(page);
            if(pfn >= max_pfn) {
                printf("\n@f[SLUB]: Page %x exceeds max PFN of %x", pfn, max_pfn);
                goto fail;
            }
            if(page->slub.prev != prev) {
                printf("\n@f[SLUB]: Page %x has different prev", pfn);
                goto fail;
            }
            if(!check_slab(cache, page)) {
                goto fail;
            }
            slub_state_t st = slub_state_load(page);
            if(st.frozen) {
                printf("\n@f[SLUB]: Incoherent page %x frozen state", pfn);
                goto fail;
            }
            if(st.inuse != 0) {
                printf("\n@f[SLUB]: Incoherent inuse count for type");
                goto fail;
            }
            nfree++;
            prev = page;
        }
        if(nfree != cache->free_count) {
            printf("\n@f[SLUB]: Amount of free objects is different from registered amount (%x vs %x)", nfree, cache->free_count);
            goto fail;
        }
        if(nfree > SLUB_FREE_POOL_CAP) {
            printf("\n@f[SLUB]: Amount of free objects exceeds cap (%x vs %x)", nfree, SLUB_FREE_POOL_CAP);
            goto fail;
        }
        for(uint32_t i = 0; i < nr_cpu_ids; i++) {
            page_t* page = cache->cpu_slab[i];
            if(page == NULL) continue;
            if(!check_slab(cache, page)) {
                printf("\n@f[SLUB]: CPU %d", (int64_t)i);
                goto fail;
            }
            slub_state_t st = slub_state_load(page);
            if(st.frozen != 1) {
                printf("\n@f[SLUB]: CPU %d owned slab is not frozen", (int64_t)i);
                goto fail;
            }
            if(page->slub.prev != NULL || page->slub.next != NULL) {
                printf("\n@f[SLUB]: Frozen slab is linked");
                goto fail;
            }
        }
        spin_irqrestore(&cache->lock, rflags);
        return;

        fail:
            spin_irqrestore(&cache->lock, rflags);
            printf("\n@f[CACHE]: Name: %s", cache->name);
            panic("slub: audit fail");
    }
#endif
