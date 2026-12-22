/* SPDX-License-Identifier: GPL-2.0-only */
#include "kmem_internal.h"
#include <zos/spinlock.h>
#include <zos/x64/percpu.h>
#include <zos/string.h>
#include <zos/virt.h>

static void slub_page_push(page_t *page, void *page_virt, void *ptr, uint16_t freeptr_offset,
                           bool *out_was_full, bool *out_became_empty, bool *out_was_frozen) {
    slub_state_t old, new;
    old = slub_state_load(page);
    do {
        new = old;
        void *old_head = (old.freelist == SLUB_OFFSET_END)
                             ? SLUB_FREELIST_END
                             : (void *)((uint8_t *)page_virt + old.freelist);
        *(void **)((uint8_t *)ptr + freeptr_offset) = old_head;
        new.freelist = (uint16_t)((uintptr_t)ptr - (uintptr_t)page_virt);
        new.inuse--;
        new.gen++;
    } while(!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    *out_was_full = (old.freelist == SLUB_OFFSET_END);
    *out_was_frozen = (old.frozen == 1);
    *out_became_empty = (new.inuse == 0);
}

static void slub_freeze(page_t *page) {
    slub_state_t old, new;
    old = slub_state_load(page);
    do {
        new = old;
        new.frozen = 1;
        new.gen++;
    } while(!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
}

static void *slub_page_pop(kmem_cache_t *cache, page_t *page, void *page_virt) {
    slub_state_t old, new;
    old = slub_state_load(page);
    void *obj = NULL;
    do {
        new = old;
        if(old.freelist == SLUB_OFFSET_END) {
            return NULL;
        }
        obj = (void *)((uint8_t *)page_virt + old.freelist);
        void *next = *(void **)((uint8_t *)obj + cache->freeptr_offset);
        if(next != SLUB_FREELIST_END) {
            uintptr_t off = (uintptr_t)next - (uintptr_t)page_virt;
            if(off >= cache->objs_per_slab * cache->obj_stride || off % cache->obj_stride != 0)
                panic("slub: corrupted freelist");
        }
        new.freelist = (next == SLUB_FREELIST_END)
                           ? SLUB_OFFSET_END
                           : (uint16_t)((uintptr_t)next - (uintptr_t)page_virt);
        new.inuse++;
        new.gen++;
    } while(!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return obj;
}

static bool slub_try_unfreeze_full(page_t *page) {
    slub_state_t old, new;
    old = slub_state_load(page);
    do {
        new = old;
        if(old.freelist != SLUB_OFFSET_END)
            return false;
        new.frozen = 0;
        new.gen++;
    } while(!__atomic_compare_exchange_n(&page->slub.state.raw, &old.raw, new.raw, false,
                                          __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return true;
}

static void slub_prepare_obj(kmem_cache_t *cache, void *obj) {
    slub_check_free_obj(cache, obj);
    *(uint64_t *)(obj + cache->canary_offset) = SLUB_CANARY_ALLOC;
}

static void slub_release_obj(kmem_cache_t *cache, void *obj) {
    uint64_t *canary = (uint64_t *)((uint8_t *)obj + cache->canary_offset);
    uint64_t old_canary = __atomic_exchange_n(canary, SLUB_CANARY_FREE, __ATOMIC_ACQ_REL);
    if(old_canary == SLUB_CANARY_FREE) panic("slub: double free detected");
    if(old_canary != SLUB_CANARY_ALLOC) panic("slub: bad canary on free");
    if(cache->flags & SLAB_POISON) {
        memset(obj, SLUB_POISON_BYTE, cache->obj_size);
    }
}

/* Fast path: lockless, IRQs off. INVARIANT: a slab is popped
 * only by the CPU that froze it; frozen slabs are in no list and remote
 * frees only CAS-push into them. Freeze/unfreeze and list moves happen
 * under cache->lock. */
void *kmem_cache_alloc(kmem_cache_t *cache) {
    if(cache == NULL)
        return NULL;
    uint64_t rflags_ext = irqsave();
    uint32_t cpu_id = get_percpu()->cpu_id;
    page_t *slab = cache->cpu_slab[cpu_id];

    if(slab == NULL) {
        goto slow;
    }

    {
        void *page_virt = PFN2V(page_to_pfn(slab));
        void *obj = slub_page_pop(cache, slab, page_virt);

        if(obj == NULL) {
            goto slow;
        }

        slub_prepare_obj(cache, obj);

        irqrestore(rflags_ext);
        return obj;
    }

    slow:
        {
            uint64_t rflags_slow = spin_irqsave(&cache->lock);
            void *obj = NULL;

            for(;;) {
                if(slab != NULL) {
                    void *page_virt = PFN2V(page_to_pfn(slab));
                    obj = slub_page_pop(cache, slab, page_virt);
                    if(obj != NULL) {
                        break;
                    }
                    if(!slub_try_unfreeze_full(slab)) {
                        continue;
                    }
                    cache->cpu_slab[cpu_id] = NULL;
                    slub_list_push(&cache->full, slab);
                    slab = NULL;
                    continue;
                }

                if(cache->partial != NULL) {
                    slab = slub_list_pop(&cache->partial);
                } else if(cache->free != NULL) {
                    slab = slub_list_pop(&cache->free);
                    cache->free_count--;
                } else {
                    slab = slub_slab_create(cache);
                    if(slab == NULL) {
                        spin_irqrestore(&cache->lock, rflags_slow);
                        irqrestore(rflags_ext);
                        return NULL;
                    }
                }
                slub_freeze(slab);
                cache->cpu_slab[cpu_id] = slab;
            }

            slub_prepare_obj(cache, obj);

            spin_irqrestore(&cache->lock, rflags_slow);
            irqrestore(rflags_ext);
            return obj;
        }
}

page_t *slub_ptr_to_page(void *ptr) {
    uint64_t pfn = V2PFN(ptr);
    if(pfn >= get_max_pfn()) panic("slub: free of ptr beyond max pfn");
    page_t *page = pfn_to_page(pfn);
    if(!PageSlab(page)) panic("slub: page has no slab flag");
    return page;
}

void kmem_cache_free(kmem_cache_t *cache, void *ptr) {
    if(cache == NULL || ptr == NULL) return;
    page_t *page = slub_ptr_to_page(ptr);
    if(slub_cache_by_id(slub_state_load(page).cache_id) != cache) panic("slub: free on mismatched caches");
    uintptr_t page_base = (uintptr_t)PFN2V(page_to_pfn(page));
    uintptr_t off = (uintptr_t)ptr - page_base;
    if(off % cache->obj_stride != 0 || off >= (uint64_t)cache->objs_per_slab * cache->obj_stride) {
        panic("slub: unaligned free");
    }
    slub_release_obj(cache, ptr);
    uint64_t rflags = spin_irqsave(&cache->lock);
    bool was_full = false, became_empty = false, was_frozen = false;
    slub_page_push(page, (void *)page_base, ptr, cache->freeptr_offset, &was_full, &became_empty,
                   &was_frozen);
    if(!was_frozen) {
        if(was_full) {
            slub_list_remove(&cache->full, page);
            slub_list_push(&cache->partial, page);
        }
        if(became_empty) {
            slub_list_remove(&cache->partial, page);
            if(cache->free_count < SLUB_FREE_POOL_CAP) {
                slub_list_push(&cache->free, page);
                cache->free_count++;
            } else {
                slub_slab_destroy(cache, page);
            }
        }
    }
    spin_irqrestore(&cache->lock, rflags);
}
